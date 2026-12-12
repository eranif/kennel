#pragma once

#include <wx/string.h>

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

// Deletes the folders of the sessions that are gone from the sessions folder
// of Kennel (AppPaths::SessionsDir(), ~/.kennel/sessions on this machine), on
// a worker thread of its own. Only the folders right under the sessions
// folder are deleted, never one that holds a folder that is still used. A
// symbolic link inside is deleted, not followed (wxFileName::Rmdir()).
//
// GUI-free. The methods are for the UI thread. The destructor stops the
// worker and waits for it: the folder that is being deleted is done first.
class SessionFolderCleaner {
public:
  SessionFolderCleaner() = default;
  ~SessionFolderCleaner();

  // Stops the worker and waits for it (the destructor does it too); the jobs
  // that wait are dropped.
  void Stop();

  // Deletes every folder of the sessions folder that holds none of `used`
  // (the folders of the sessions that are kept, in any notation of this
  // machine; the others are never in the sessions folder).
  void RemoveUnused(const std::vector<wxString> &used);
  // Deletes the folder of the sessions folder that holds `dir`, unless it
  // holds one of `used` too. Nothing when `dir` is not in the sessions folder.
  void RemoveSessionFolder(const wxString &dir,
                           const std::vector<wxString> &used);

private:
  struct Job {
    // Empty: every folder that is not used (RemoveUnused()).
    wxString dir;
    std::vector<wxString> used;
  };

  void Queue(Job job);
  void Run();
  bool TakeJob(Job *job);
  bool IsStopping();
  void RunJob(const Job &job);
  // The folders right under the sessions folder (not the hidden ones, and not
  // the symbolic links).
  std::vector<wxString> ListFolders() const;
  // The folder right under the sessions folder that holds `dir`; empty when
  // `dir` is not in the sessions folder.
  wxString FindTopFolder(const wxString &dir) const;
  bool IsUsed(const wxString &folder, const std::vector<wxString> &used) const;
  // `dir` as a full path that ends with the separator.
  wxString GetFullDirPath(const wxString &dir) const;
  // GetFullDirPath(), in lower case, for comparing.
  wxString GetComparablePath(const wxString &dir) const;
  void RemoveFolder(const wxString &folder) const;

  std::mutex m_mutex;
  std::condition_variable m_wake;
  std::deque<Job> m_jobs;
  bool m_stop{false};
  // Started by the first job.
  std::thread m_worker;
};
