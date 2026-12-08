#include "core/LaunchScriptWriter.h"

#include "core/Logger.h"
#include "core/PromptFileRemover.h"
#include "core/SftpClient.h"

wxDEFINE_EVENT(wxEVT_LAUNCH_SCRIPT_WRITTEN, LaunchScriptEvent);

std::vector<wxString> LaunchScriptEvent::GetLinesToType() const {
  if (!m_status.ok() || m_commands.empty()) {
    return m_commands;
  }
  // Sourced, not run: its `cd` and its `export`s stay in the login shell.
  return {m_commands.front(), wxString::Format(R"(. "%s")", m_path)};
}

void LaunchScriptEvent::RemoveScript() const {
  if (m_status.ok()) {
    PromptFileRemover::Get().Remove(
        PromptFile{m_path, m_account.GetName(), m_account.GetUser()});
  }
}

LaunchScriptWriter::~LaunchScriptWriter() {
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_stop = true;
  }
  m_wake.notify_all();
  if (m_worker.joinable()) {
    m_worker.join();
  }
}

void LaunchScriptWriter::Write(const Account &account, const wxString &path,
                               const std::vector<wxString> &commands, int tag) {
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_jobs.push_back(Job{account, path, commands, tag});
  }
  m_wake.notify_all();
  if (!m_worker.joinable()) {
    m_worker = std::thread(&LaunchScriptWriter::Run, this);
  }
}

void LaunchScriptWriter::Run() {
  while (std::optional<Job> job = TakeJob()) {
    LaunchScriptEvent event(wxEVT_LAUNCH_SCRIPT_WRITTEN);
    event.SetInt(job->tag);
    event.SetCommands(job->commands);
    event.SetPath(job->path);
    event.SetAccount(job->account);
    event.SetStatus(WriteScript(*job));
    if (IsStopping()) {
      event.RemoveScript(); // The owner is going: nobody will run it
      return;
    }
    // Dropped with this object when it is gone first (~wxEvtHandler).
    wxQueueEvent(this, event.Clone());
  }
}

std::optional<LaunchScriptWriter::Job> LaunchScriptWriter::TakeJob() {
  std::unique_lock<std::mutex> lock(m_mutex);
  m_wake.wait(lock, [this] { return m_stop || !m_jobs.empty(); });
  if (m_stop) {
    return std::nullopt;
  }
  Job job = std::move(m_jobs.front());
  m_jobs.pop_front();
  return job;
}

bool LaunchScriptWriter::IsStopping() {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_stop;
}

Status LaunchScriptWriter::WriteScript(const Job &job) const {
  const std::string content = GetContent(job);
  // The file deletes itself when it runs: the log keeps what it held.
  KLOG_DEBUG() << "Launch script " << job.path << " on "
               << job.account.GetName() << ":\n"
               << wxString::FromUTF8(content);
  return SftpClient::PutFile(job.account.GetName(), job.account.GetUser(),
                             job.path, content, /*exclusive=*/true, 0600);
}

std::string LaunchScriptWriter::GetContent(const Job &job) const {
  wxString content = "# Written by Kennel to start a session. It deletes "
                     "itself: the shell reads on.\n";
  content << wxString::Format(R"(rm -f "%s")", job.path) << "\n";
  for (size_t i = 1; i < job.commands.size(); ++i) {
    content << job.commands[i] << "\n";
  }
  return content.ToStdString(wxConvUTF8);
}
