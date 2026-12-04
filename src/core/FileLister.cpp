#include "core/FileLister.h"

#include "core/Logger.h"
#include "core/Process.hpp"
#include "core/Ripgrep.h"
#include "core/ShellQuote.h"
#include "core/SshClient.h"

#include <algorithm>
#include <chrono>
#include <wx/dir.h>

wxDEFINE_EVENT(wxEVT_FILE_LIST_BATCH, FileListEvent);
wxDEFINE_EVENT(wxEVT_FILE_LIST_DONE, FileListEvent);

namespace {
constexpr size_t kBatchSize = 500;
constexpr auto kBatchInterval = std::chrono::milliseconds(100);
constexpr size_t kMaxErrorText = 4096;
#ifdef __WXMSW__
// The paths of this machine come with `` and `/` mixed.
constexpr bool kLocalHasBackslashes = true;
#else
constexpr bool kLocalHasBackslashes = false;
#endif
} // namespace

// Reads the output of `rg --files`, line by line, and sends the paths to the
// handler in batches.
class FileLister::PathCollector {
public:
  PathCollector(wxEvtHandler *handler, int generation, bool fixSlashes)
      : m_handler(handler), m_generation(generation), m_fixSlashes(fixSlashes),
        m_lastFlush(std::chrono::steady_clock::now()) {}

  // `chunk` is whatever rg wrote (may end in the middle of a line). False when
  // there are enough files and rg should stop.
  bool Feed(const std::string &chunk) {
    m_buffer += chunk;
    size_t start = 0;
    for (size_t end; (end = m_buffer.find('\n', start)) != std::string::npos;
         start = end + 1) {
      AddLine(m_buffer.substr(start, end - start));
    }
    m_buffer.erase(0, start);
    MaybeFlush();
    return !m_truncated;
  }

  // Sends what is left.
  void Finish() {
    AddLine(m_buffer);
    m_buffer.clear();
    Flush();
  }

  size_t Total() const { return m_total; }
  bool IsTruncated() const { return m_truncated; }
  // Drops what was not sent yet (a cancelled listing sends nothing more).
  void Discard() { m_batch.clear(); }

private:
  void AddLine(std::string line) {
    while (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.empty() || m_truncated) {
      return;
    }
    wxString path = wxString::FromUTF8(line.data(), line.size());
    if (path.empty()) {
      return; // Not UTF-8: skipped
    }
    if (m_fixSlashes) {
      path.Replace("\\", "/");
    }
    m_batch.push_back(std::move(path));
    m_truncated = ++m_total >= kMaxFiles;
  }

  void MaybeFlush() {
    if (m_batch.size() >= kBatchSize ||
        (!m_batch.empty() &&
         std::chrono::steady_clock::now() - m_lastFlush >= kBatchInterval)) {
      Flush();
    }
  }

  void Flush() {
    m_lastFlush = std::chrono::steady_clock::now();
    if (m_batch.empty()) {
      return;
    }
    auto *event = new FileListEvent(wxEVT_FILE_LIST_BATCH);
    event->SetInt(m_generation);
    event->Paths() = std::move(m_batch);
    m_batch.clear();
    m_handler->QueueEvent(event);
  }

  wxEvtHandler *m_handler;
  int m_generation;
  // Windows paths of this machine come with `\` and `/` mixed: one kind is
  // used, as the language servers write them.
  bool m_fixSlashes;
  std::string m_buffer;
  std::vector<wxString> m_batch;
  size_t m_total{0};
  bool m_truncated{false};
  std::chrono::steady_clock::time_point m_lastFlush;
};

std::vector<std::string> FileLister::BuildArguments() {
  // --no-config: the RIPGREP_CONFIG_PATH of the user must not change what is
  // listed. --no-messages: a folder that can not be read is not an error.
  return {"--no-config", "--no-messages", "--files"};
}

FileLister::FileLister(wxEvtHandler *handler) : m_handler(handler) {}

FileLister::~FileLister() {
  Cancel();
  if (m_future.valid()) {
    m_future.wait();
  }
}

bool FileLister::IsRunning() const { return m_future.valid() && !m_reported; }

void FileLister::Cancel() { m_cancel = true; }

Status FileLister::PrepareStart(const wxString &root) {
  if (IsRunning()) {
    return Status::Error(_("A listing is already running"));
  }
  if (m_future.valid()) {
    m_future.wait(); // The last worker is about to return
  }
  if (root.empty()) {
    return Status::Error(_("There is no folder to list"));
  }
  return Status::Ok();
}

Status FileLister::Start(const Account &account, const wxString &root) {
  if (const Status ready = PrepareStart(root); !ready.ok()) {
    return ready;
  }
  m_cancel = false;
  m_reported = false;
  const int generation = ++m_generation;
  m_future = std::async(std::launch::async, [this, account, root, generation] {
    Run(account, root, generation);
  });
  return Status::Ok();
}

void FileLister::Run(Account account, wxString root, int generation) {
  // WSL asks wsl.exe for the home folder the first time: not on the UI thread.
  const wxString exe = ripgrep::FindExecutablePath(account);
  PathCollector collector(m_handler, generation,
                          account.IsLocalHost() && kLocalHasBackslashes);
  Status result;
  if (exe.empty()) {
    result = Status::Error(_("ripgrep is not installed"));
  } else {
    result = RunRg(account, exe, root, &collector);
  }
  if (m_cancel) {
    collector.Discard();
  } else {
    collector.Finish();
  }
  SendDone(generation, result, collector);
}

Status FileLister::RunRg(const Account &account, const wxString &exe,
                         const wxString &root, PathCollector *collector) {
  if (account.IsLocalHost() && !wxDir::Exists(root)) {
    return Status::Error(_("The folder does not exist"));
  }
  return account.IsRemote() ? RunRemote(account, exe, root, collector)
                            : RunLocal(account, exe, root, collector);
}

std::string FileLister::BuildRemoteScript(const wxString &exe,
                                          const wxString &root) const {
  // The exit code of rg is lost in the pipe to head: stderr tells what went
  // wrong. The script is POSIX shell, and the shell of the user may not be one:
  // it only has to read `sh -c` and one word in single quotes.
  const std::string folder = root.ToStdString(wxConvUTF8);
  std::string script = "test -d " + ShellQuote(folder) + " || { echo " +
                       ShellQuote("The folder does not exist") +
                       " >&2; exit 2; }; " + exe.ToStdString(wxConvUTF8);
  for (const std::string &arg : BuildArguments()) {
    script += " " + ShellQuote(arg);
  }
  return script + " -- " + ShellQuote(folder) + " | head -n " +
         std::to_string(kMaxFiles);
}

Status FileLister::RunRemote(const Account &account, const wxString &exe,
                             const wxString &root, PathCollector *collector) {
  std::string errorText;
  const auto reply = SshClient::ExecuteStreaming(
      account.GetName(), account.GetUser(),
      wxString::FromUTF8("sh -c " + ShellQuote(BuildRemoteScript(exe, root))),
      [&](const std::string &out, const std::string &err) {
        if (errorText.size() < kMaxErrorText) {
          errorText += err;
        }
        return !m_cancel && collector->Feed(out);
      },
      std::chrono::minutes(5));
  return GetRemoteStatus(reply.status(), errorText, *collector);
}

Status FileLister::GetRemoteStatus(const Status &reply,
                                   const std::string &errorText,
                                   const PathCollector &collector) const {
  if (!reply.ok()) {
    return reply;
  }
  if (!m_cancel && collector.Total() == 0 && !errorText.empty()) {
    return Status::Error(wxString::FromUTF8(errorText).Trim().Trim(false));
  }
  return Status::Ok();
}

std::vector<std::string> FileLister::GetLauncher(const Account &account) const {
  if (!account.IsWSL()) {
    return {};
  }
  return {"wsl.exe", "-d", account.GetName().ToStdString(wxConvUTF8), "--exec"};
}

std::vector<std::string>
FileLister::BuildLocalArgv(const Account &account, const wxString &exe,
                           const wxString &root) const {
  std::vector<std::string> argv = GetLauncher(account);
  argv.push_back(exe.ToStdString(wxConvUTF8));
  const std::vector<std::string> args = BuildArguments();
  argv.insert(argv.end(), args.begin(), args.end());
  argv.push_back("--");
  argv.push_back(root.ToStdString(wxConvUTF8));
  // On Windows the program gets one command line: a folder with a space would
  // fall apart.
  for (std::string &arg : argv) {
    arg = Process::QuoteArgument(arg);
  }
  return argv;
}

Status FileLister::RunLocal(const Account &account, const wxString &exe,
                            const wxString &root, PathCollector *collector) {
  const int code = Process::RunProcessAndWait(
      BuildLocalArgv(account, exe, root),
      [&](const std::string &out, const std::string &) {
        return !m_cancel && collector->Feed(out);
      });
  return GetLocalStatus(code, *collector);
}

Status FileLister::GetLocalStatus(int code,
                                  const PathCollector &collector) const {
  // 0: files, 1: none, 2: an error. rg that we stopped ends with another code.
  if (m_cancel || collector.IsTruncated()) {
    return Status::Ok();
  }
  if (code < 0) {
    return Status::Error(_("ripgrep could not be started"));
  }
  if (code > 1 && collector.Total() == 0) {
    return Status::Error(
        wxString::Format(_("ripgrep failed (exit code %d)"), code));
  }
  return Status::Ok();
}

void FileLister::SendDone(int generation, const Status &result,
                          const PathCollector &collector) {
  if (!result.ok()) {
    KLOG_WARN() << "File list: " << result.message();
  }
  auto *done = new FileListEvent(wxEVT_FILE_LIST_DONE);
  done->SetInt(generation);
  done->SetResult(result);
  done->SetTruncated(collector.IsTruncated());
  done->SetCancelled(m_cancel);
  // Before the event, so that its handler can start another listing.
  m_reported = true;
  m_handler->QueueEvent(done);
}
