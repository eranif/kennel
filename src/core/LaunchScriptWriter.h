#pragma once

#include "core/Account.h"
#include "core/Status.h"

#include <wx/event.h>
#include <wx/string.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

// The answer of LaunchScriptWriter::Write(): the commands that were given, the
// path of the script, and whether it was written.
class LaunchScriptEvent : public wxCommandEvent {
public:
  explicit LaunchScriptEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : wxCommandEvent(type, id) {}
  LaunchScriptEvent(const LaunchScriptEvent &) = default;
  wxEvent *Clone() const override { return new LaunchScriptEvent(*this); }

  const std::vector<wxString> &GetCommands() const { return m_commands; }
  void SetCommands(const std::vector<wxString> &commands) {
    m_commands = commands;
  }
  const wxString &GetPath() const { return m_path; }
  void SetPath(const wxString &path) { m_path = path; }
  const Account &GetAccount() const { return m_account; }
  void SetAccount(const Account &account) { m_account = account; }
  const Status &GetStatus() const { return m_status; }
  void SetStatus(const Status &status) { m_status = status; }

  // What to type into the terminal: the login and the line that runs the
  // script when it was written, all the commands when it was not.
  std::vector<wxString> GetLinesToType() const;
  // The script was written, and no shell will run it (and delete it): it is
  // deleted on a worker thread (PromptFileRemover).
  void RemoveScript() const;

private:
  std::vector<wxString> m_commands;
  wxString m_path;
  Account m_account;
  Status m_status{Status::Ok()};
};

// Sent to the LaunchScriptWriter for each Write(), on the UI thread. GetInt()
// is the `tag` of the Write().
wxDECLARE_EVENT(wxEVT_LAUNCH_SCRIPT_WRITTEN, LaunchScriptEvent);

// Writes the commands that start a session on a remote host into a script on
// that host, over SFTP, on a worker thread of its own. The first command is
// the login (ssh); the others go into the script. The terminal then gets two
// short lines instead of all of them: a terminal keeps only about 1 KB of what
// is typed before ssh reads it (macOS), and the rest is lost.
//
// The script is a new file (an existing one is an error, never replaced),
// made private (0600) when it is created: the commands (the variables of an
// agent may hold a key) are never readable by others. Its first line deletes
// it: the shell still reads it from the file that it opened.
//
// GUI-free. The methods are for the UI thread. The destructor stops the
// worker and waits for it: a write that runs ends first (one SFTP call), and
// a script that it wrote then is deleted (nobody will run it).
class LaunchScriptWriter : public wxEvtHandler {
public:
  LaunchScriptWriter() = default;
  ~LaunchScriptWriter() override;

  // Writes `commands` (all but the first) to `path` on `account` (`$HOME/`
  // expands to the home of the user there). The answer is a
  // wxEVT_LAUNCH_SCRIPT_WRITTEN to this object, with `tag` in GetInt().
  void Write(const Account &account, const wxString &path,
             const std::vector<wxString> &commands, int tag);

private:
  struct Job {
    Account account;
    wxString path;
    std::vector<wxString> commands;
    int tag{0};
  };

  void Run();
  std::optional<Job> TakeJob();
  bool IsStopping();
  Status WriteScript(const Job &job) const;
  std::string GetContent(const Job &job) const;

  std::mutex m_mutex;
  std::condition_variable m_wake;
  std::deque<Job> m_jobs;
  bool m_stop{false};
  // Started by the first Write().
  std::thread m_worker;
};
