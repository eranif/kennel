#pragma once

#include "core/Account.h"
#include "core/Status.h"

#include <atomic>
#include <future>
#include <string>
#include <vector>
#include <wx/event.h>
#include <wx/string.h>

// The answers of FileLister. Sent to the handler given to FileLister, on its
// thread (the UI thread).
class FileListEvent : public wxCommandEvent {
public:
  explicit FileListEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : wxCommandEvent(type, id) {}
  FileListEvent(const FileListEvent &) = default;
  wxEvent *Clone() const override { return new FileListEvent(*this); }

  // wxEVT_FILE_LIST_BATCH: the files that were found since the last batch, in
  // the notation of the account (with `/`, also on Windows): the folder that
  // was listed, then the path of the file in it.
  const std::vector<wxString> &GetPaths() const { return m_paths; }
  std::vector<wxString> &Paths() { return m_paths; }

  // wxEVT_FILE_LIST_DONE: how it ended. An error status when the listing could
  // not run or ripgrep failed; the files that came before are still valid.
  const Status &GetResult() const { return m_result; }
  void SetResult(const Status &result) { m_result = result; }
  // The listing stopped at the limit of files (FileLister::kMaxFiles).
  bool IsTruncated() const { return m_truncated; }
  void SetTruncated(bool truncated) { m_truncated = truncated; }
  // The listing was stopped by Cancel().
  bool IsCancelled() const { return m_cancelled; }
  void SetCancelled(bool cancelled) { m_cancelled = cancelled; }

private:
  std::vector<wxString> m_paths;
  Status m_result;
  bool m_truncated{false};
  bool m_cancelled{false};
};

// Both events carry the number of their listing in GetInt(): the
// FileLister::GetGeneration() of the Start() that began it (see FindInFiles).
// Sent while the listing runs, any number of times, in order.
wxDECLARE_EVENT(wxEVT_FILE_LIST_BATCH, FileListEvent);
// Sent once, last, whatever the outcome.
wxDECLARE_EVENT(wxEVT_FILE_LIST_DONE, FileListEvent);

// Lists the files of a folder of an account with `rg --files` (see Ripgrep.h):
// the files that git ignores, and the hidden ones, are left out. It runs on a
// thread of its own and reports with FileListEvent. One listing at a time.
//
// It works on this machine, in a WSL distribution and over ssh, like
// FindInFiles. The handler must outlive this object. The destructor cancels and
// waits for the worker. GUI-free.
class FileLister {
public:
  // Stop after this many files.
  static constexpr size_t kMaxFiles = 100000;

  explicit FileLister(wxEvtHandler *handler);
  ~FileLister();

  FileLister(const FileLister &) = delete;
  FileLister &operator=(const FileLister &) = delete;

  // Starts the listing of `root` (in the notation of the account). An error
  // (and no event) when one is already running or there is no folder.
  // Otherwise a wxEVT_FILE_LIST_DONE always comes, also when rg is not
  // installed (that is an error in its result).
  Status Start(const Account &account, const wxString &root);

  // Asks the running listing to stop. wxEVT_FILE_LIST_DONE still comes.
  void Cancel();

  bool IsRunning() const;

  // The number of the last listing that Start() began (1 for the first). Only
  // the UI thread calls Start() and this.
  int GetGeneration() const { return m_generation; }

  // The arguments for rg, without the program and the folder.
  static std::vector<std::string> BuildArguments();

private:
  class PathCollector;

  // Waits for the worker of the last listing, and says why a new one can not
  // start.
  Status PrepareStart(const wxString &root);
  void Run(Account account, wxString root, int generation);
  // Runs rg on the machine of `account` and gives its output to `collector`.
  Status RunRg(const Account &account, const wxString &exe,
               const wxString &root, PathCollector *collector);
  Status RunRemote(const Account &account, const wxString &exe,
                   const wxString &root, PathCollector *collector);
  Status RunLocal(const Account &account, const wxString &exe,
                  const wxString &root, PathCollector *collector);
  // How the ssh part ended: the status of the connection, or the error text of
  // rg when it listed nothing.
  Status GetRemoteStatus(const Status &reply, const std::string &errorText,
                         const PathCollector &collector) const;
  // How rg ended, by its exit code.
  Status GetLocalStatus(int code, const PathCollector &collector) const;
  // What starts the program on a WSL distribution (nothing on this machine).
  std::vector<std::string> GetLauncher(const Account &account) const;
  // The shell script that lists `root` on a remote host.
  std::string BuildRemoteScript(const wxString &exe,
                                const wxString &root) const;
  // The program and its arguments for this machine and for WSL.
  std::vector<std::string> BuildLocalArgv(const Account &account,
                                          const wxString &exe,
                                          const wxString &root) const;
  void SendDone(int generation, const Status &result,
                const PathCollector &collector);

  wxEvtHandler *m_handler;
  std::atomic<bool> m_cancel{false};
  // The worker has queued wxEVT_FILE_LIST_DONE (see FindInFiles).
  std::atomic<bool> m_reported{false};
  int m_generation{0};
  std::future<void> m_future;
};
