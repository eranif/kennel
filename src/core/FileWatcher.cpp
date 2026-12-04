#include "core/FileWatcher.h"

#include "core/EventNotifier.hpp"
#include "core/Logger.h"
#include "core/WslPath.h"

#include <wx/filename.h>

#include <utility>

wxDEFINE_EVENT(wxEVT_WATCHED_FILE_CHANGED, FileEvent);
wxDEFINE_EVENT(wxEVT_WATCHED_FILE_MISSING, FileEvent);
wxDEFINE_EVENT(wxEVT_FILE_WATCH_CHECKED, FileWatchCheckedEvent);

namespace {
// How long after a check (or after Start()) the next one begins, in
// milliseconds.
constexpr int kCheckIntervalMs = 500;
} // namespace

FileWatcher::FileWatcher(bool notifyGlobally)
    : m_notifyGlobally(notifyGlobally) {
  m_timer.SetOwner(this);
  Bind(wxEVT_TIMER, &FileWatcher::OnTimer, this, m_timer.GetId());
  Bind(wxEVT_FILE_WATCH_CHECKED, &FileWatcher::OnChecked, this);
}

FileWatcher::~FileWatcher() {
  m_cancel = true;
  Stop();
  if (m_future.valid()) {
    m_future.wait();
  }
}

FileWatcher &FileWatcher::Get() {
  // The watcher of the editors also sends its events to the EventNotifier
  static FileWatcher watcher{true};
  return watcher;
}

wxString FileWatcher::GetLocalPath(const wxString &path,
                                   const Account &account) {
  return account.IsWSL() ? wsl::ToWindowsPath(account.GetName(), path) : path;
}

Status FileWatcher::AddFile(const wxString &path, const Account &account,
                            wxEvtHandler *owner, FilePageUID editorUID) {
  if (path.empty() || owner == nullptr) {
    return Status::Error(_("A file to watch needs a path and an owner"));
  }
  if (account.IsRemote()) {
    return Status::Error(StatusCode::kNotAvailable,
                         wxString::Format(_("Files on %s cannot be watched"),
                                          account.GetDisplayName()));
  }
  WatchedFile file;
  file.path = path;
  file.account = account;
  file.owner = owner;
  file.editorUID = editorUID;
  file.generation = ++m_lastGeneration;
  // Replaces the file when it was watched: it starts again without a baseline
  m_files[account.GetFileKey(path)] = file;
  KLOG_DEBUG() << "FileWatcher | watching " << path;
  return Status::Ok();
}

Status FileWatcher::SetFile(const wxString &path, const Account &account,
                            wxEvtHandler *owner) {
  m_files.clear();
  return AddFile(path, account, owner);
}

void FileWatcher::RemoveFile(const wxString &path, const Account &account) {
  if (m_files.erase(account.GetFileKey(path)) != 0) {
    KLOG_DEBUG() << "FileWatcher | not watching " << path << " any more";
  }
}

bool FileWatcher::Contains(const wxString &path, const Account &account) const {
  return m_files.count(account.GetFileKey(path)) != 0;
}

void FileWatcher::Start() {
  Stop();
  m_timer.StartOnce(kCheckIntervalMs);
}

void FileWatcher::Stop() {
  if (m_timer.IsRunning()) {
    m_timer.Stop();
  }
}

void FileWatcher::Clear() {
  Stop();
  m_files.clear();
}

bool FileWatcher::IsRunning() const { return m_timer.IsRunning(); }

void FileWatcher::OnTimer(wxTimerEvent &) {
  if (!m_files.empty() && !m_checking) {
    StartCheck();
  }
  m_timer.StartOnce(kCheckIntervalMs);
}

void FileWatcher::StartCheck() {
  if (m_future.valid()) {
    m_future.wait(); // The last worker queued its answer, and is ending
  }
  m_checking = true;
  m_future = std::async(std::launch::async, &FileWatcher::RunCheck, this,
                        TakeSnapshots());
}

std::vector<FileWatcher::Snapshot> FileWatcher::TakeSnapshots() const {
  std::vector<Snapshot> snapshots;
  snapshots.reserve(m_files.size());
  for (const auto &[key, file] : m_files) {
    snapshots.push_back(
        {key, GetLocalPath(file.path, file.account), file.generation});
  }
  return snapshots;
}

void FileWatcher::RunCheck(std::vector<Snapshot> files) {
  FileWatchCheckedEvent answer(wxEVT_FILE_WATCH_CHECKED);
  for (const Snapshot &file : files) {
    if (m_cancel) {
      return;
    }
    answer.Observations().push_back(ReadFile(file));
  }
  QueueEvent(answer.Clone());
}

FileObservation FileWatcher::ReadFile(const Snapshot &file) const {
  FileObservation observation;
  observation.key = file.key;
  observation.generation = file.generation;
  const wxFileName name(file.localPath);
  observation.exists = name.Exists();
  if (observation.exists) {
    observation.size = static_cast<size_t>(name.GetSize().GetValue());
    observation.modified = name.GetModificationTime().GetTicks();
  }
  return observation;
}

void FileWatcher::OnChecked(FileWatchCheckedEvent &event) {
  m_checking = false;
  for (const FileObservation &observation : event.GetObservations()) {
    ApplyObservation(observation);
  }
}

void FileWatcher::ApplyObservation(const FileObservation &observation) {
  const auto found = m_files.find(observation.key);
  if (found == m_files.end() ||
      found->second.generation != observation.generation) {
    return; // Not watched any more, or added again since
  }
  if (observation.exists) {
    ApplyContent(found->second, observation);
  } else {
    ApplyMissing(found->second);
  }
}

void FileWatcher::ApplyMissing(WatchedFile &file) {
  if (!std::exchange(file.missing, true)) {
    SendEvent(file, wxEVT_WATCHED_FILE_MISSING);
  }
}

bool FileWatcher::ReportAgain(const wxString &path, const Account &account) {
  const auto found = m_files.find(account.GetFileKey(path));
  if (found == m_files.end() || found->second.retries >= kMaxRetries) {
    return false;
  }
  ++found->second.retries;
  found->second.reportAgain = true;
  return true;
}

void FileWatcher::ApplyContent(WatchedFile &file,
                               const FileObservation &observation) {
  const bool differs = file.known && (file.size != observation.size ||
                                      file.modified != observation.modified);
  if (differs) {
    file.retries = 0;
  }
  const bool changed = std::exchange(file.reportAgain, false) || differs;
  file.known = true;
  file.missing = false;
  file.size = observation.size;
  file.modified = observation.modified;
  if (changed) {
    SendEvent(file, wxEVT_WATCHED_FILE_CHANGED);
  }
}

void FileWatcher::SendEvent(const WatchedFile &file, wxEventType type) {
  FileEvent event(type);
  event.SetPath(file.path);
  event.SetAccount(file.account);
  event.SetEditorUID(file.editorUID);
  if (file.owner != nullptr) {
    file.owner->AddPendingEvent(event);
  }
  if (m_notifyGlobally) {
    EventNotifier::Get()->AddPendingEvent(event);
  }
}

// ---------------------------------------------------------------------------
// WatchedFileLocker
// ---------------------------------------------------------------------------

WatchedFileLocker::WatchedFileLocker(const wxString &path,
                                     const Account &account,
                                     wxEvtHandler *owner, FilePageUID editorUID,
                                     FileWatcher *watcher)
    : m_path(path), m_account(account),
      m_watcher(watcher == nullptr ? &FileWatcher::Get() : watcher) {
  if (!m_watcher->AddFile(path, account, owner, editorUID).ok()) {
    m_watcher = nullptr; // Nothing to remove
  }
}

bool WatchedFileLocker::ReportAgain() {
  return m_watcher != nullptr && m_watcher->ReportAgain(m_path, m_account);
}

WatchedFileLocker::~WatchedFileLocker() {
  if (m_watcher != nullptr) {
    m_watcher->RemoveFile(m_path, m_account);
  }
}

// ---------------------------------------------------------------------------
// WatchedFileDisabler
// ---------------------------------------------------------------------------

WatchedFileDisabler::WatchedFileDisabler(const wxString &path,
                                         const Account &account,
                                         wxEvtHandler *owner,
                                         FilePageUID editorUID,
                                         FileWatcher *watcher)
    : m_path(path), m_account(account), m_owner(owner), m_editorUID(editorUID),
      m_watcher(watcher == nullptr ? &FileWatcher::Get() : watcher) {
  m_wasWatched = m_watcher->Contains(path, account);
  if (m_wasWatched) {
    m_watcher->RemoveFile(path, account);
  }
}

WatchedFileDisabler::~WatchedFileDisabler() {
  if (m_wasWatched) {
    m_watcher->AddFile(m_path, m_account, m_owner, m_editorUID);
  }
}
