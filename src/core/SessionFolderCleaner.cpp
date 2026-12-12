#include "core/SessionFolderCleaner.h"

#include "core/AppManager.h"
#include "core/Logger.h"

#include <wx/dir.h>
#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/log.h>

SessionFolderCleaner::~SessionFolderCleaner() { Stop(); }

void SessionFolderCleaner::Stop() {
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_stop = true;
  }
  m_wake.notify_all();
  if (m_worker.joinable()) {
    m_worker.join();
  }
}

void SessionFolderCleaner::RemoveUnused(const std::vector<wxString> &used) {
  Queue(Job{wxEmptyString, used});
}

void SessionFolderCleaner::RemoveSessionFolder(
    const wxString &dir, const std::vector<wxString> &used) {
  if (!dir.empty()) {
    Queue(Job{dir, used});
  }
}

void SessionFolderCleaner::Queue(Job job) {
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_jobs.push_back(std::move(job));
  }
  m_wake.notify_all();
  if (!m_worker.joinable()) {
    m_worker = std::thread(&SessionFolderCleaner::Run, this);
  }
}

void SessionFolderCleaner::Run() {
  Job job;
  while (TakeJob(&job)) {
    RunJob(job);
  }
}

bool SessionFolderCleaner::TakeJob(Job *job) {
  std::unique_lock<std::mutex> lock(m_mutex);
  m_wake.wait(lock, [this] { return m_stop || !m_jobs.empty(); });
  if (m_stop) {
    return false;
  }
  *job = std::move(m_jobs.front());
  m_jobs.pop_front();
  return true;
}

bool SessionFolderCleaner::IsStopping() {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_stop;
}

void SessionFolderCleaner::RunJob(const Job &job) {
  const std::vector<wxString> folders =
      job.dir.empty() ? ListFolders()
                      : std::vector<wxString>{FindTopFolder(job.dir)};
  for (const wxString &folder : folders) {
    if (IsStopping()) {
      return; // Kennel is closing: the rest goes at the next start
    }
    if (!folder.empty() && !IsUsed(folder, job.used)) {
      RemoveFolder(folder);
    }
  }
}

std::vector<wxString> SessionFolderCleaner::ListFolders() const {
  const wxString root = AppManager::Get().Paths().SessionsDir().GetPath();
  std::vector<wxString> folders;
  wxDir dir(root);
  wxString name;
  bool found = dir.IsOpened() &&
               dir.GetFirst(&name, wxEmptyString, wxDIR_DIRS | wxDIR_NO_FOLLOW);
  while (found) {
    folders.push_back(wxFileName(root, name).GetFullPath());
    found = dir.GetNext(&name);
  }
  return folders;
}

wxString SessionFolderCleaner::FindTopFolder(const wxString &dir) const {
  const wxString root =
      GetFullDirPath(AppManager::Get().Paths().SessionsDir().GetPath());
  const wxString path = GetFullDirPath(dir);
  if (path.length() <= root.length() ||
      !path.Lower().StartsWith(root.Lower())) {
    return wxEmptyString; // Not in the sessions folder (or the folder itself)
  }
  const wxString name =
      path.Mid(root.length()).BeforeFirst(wxFileName::GetPathSeparator());
  return root + name; // No separator at the end: see RemoveFolder()
}

bool SessionFolderCleaner::IsUsed(const wxString &folder,
                                  const std::vector<wxString> &used) const {
  const wxString prefix = GetComparablePath(folder);
  for (const wxString &dir : used) {
    if (!dir.empty() && GetComparablePath(dir).StartsWith(prefix)) {
      return true; // The folder itself, or a folder in it
    }
  }
  return false;
}

wxString SessionFolderCleaner::GetFullDirPath(const wxString &dir) const {
  wxFileName name = wxFileName::DirName(dir);
  name.Normalize(wxPATH_NORM_TILDE | wxPATH_NORM_DOTS | wxPATH_NORM_ABSOLUTE);
  return name.GetPath(wxPATH_GET_VOLUME | wxPATH_GET_SEPARATOR);
}

wxString SessionFolderCleaner::GetComparablePath(const wxString &dir) const {
  // Without case on every platform (the file system of macOS has none, and
  // wxFileName::IsCaseSensitive() says it has): a doubt keeps the folder.
  return GetFullDirPath(dir).Lower();
}

void SessionFolderCleaner::RemoveFolder(const wxString &folder) const {
  wxLogNull noLog; // The error is logged here, not shown by wx
  // A symbolic link: only the link goes, never what it points to (a path with
  // a separator at the end would be followed).
  const bool isLink = wxFileName::Exists(folder, wxFILE_EXISTS_SYMLINK |
                                                     wxFILE_EXISTS_NO_FOLLOW);
  if (isLink ? wxRemoveFile(folder)
             : wxFileName::Rmdir(folder, wxPATH_RMDIR_RECURSIVE)) {
    KLOG_INFO() << "Deleted the session folder " << folder;
  } else {
    KLOG_INFO() << "Could not delete the session folder " << folder;
  }
}
