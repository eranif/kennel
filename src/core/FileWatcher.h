#pragma once

#include "core/Account.h"
#include "core/FileEvent.hpp"
#include "core/Status.h"

#include <atomic>
#include <ctime>
#include <future>
#include <map>
#include <vector>
#include <wx/event.h>
#include <wx/string.h>
#include <wx/timer.h>

// Sent to the owner of a watched file (and to the EventNotifier, by the global
// watcher) when the size or the modification time of the file changed.
// GetPath() and GetAccount() tell which file.
wxDECLARE_EVENT(wxEVT_WATCHED_FILE_CHANGED, FileEvent);
// Sent in the same way, once, when a watched file is not there any more. It
// stays watched (a program that saves by replacing the file).
wxDECLARE_EVENT(wxEVT_WATCHED_FILE_MISSING, FileEvent);

// What a check found out about one file. Only FileWatcher uses it.
struct FileObservation {
  wxString key;
  // Of the file when the check began (see WatchedFile).
  unsigned generation{0};
  bool exists{false};
  size_t size{0};
  time_t modified{0};
};

// The answer of a check, from the worker thread to the watcher. Only
// FileWatcher uses it.
class FileWatchCheckedEvent : public wxCommandEvent {
public:
  explicit FileWatchCheckedEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : wxCommandEvent(type, id) {}
  FileWatchCheckedEvent(const FileWatchCheckedEvent &) = default;
  wxEvent *Clone() const override { return new FileWatchCheckedEvent(*this); }

  const std::vector<FileObservation> &GetObservations() const {
    return m_observations;
  }
  std::vector<FileObservation> &Observations() { return m_observations; }

private:
  std::vector<FileObservation> m_observations;
};
wxDECLARE_EVENT(wxEVT_FILE_WATCH_CHECKED, FileWatchCheckedEvent);

// Tells its owners when files change on disk: a timer, every half second, asks
// a worker thread to look at the size and the modification time of every
// watched file. The UI thread never touches the disk (a slow disk or a WSL
// share must not freeze the window); the worker's answer comes back as an
// event, and the events below are sent from the UI thread.
//
// A file that is watched has no baseline at first: the first check only reads
// it, so a change that happens before it (and the save of the owner right after
// AddFile()) is not reported. This is also why adding a file again, to make the
// watcher forget a change the owner caused itself, works.
//
// Files on this machine and on a WSL distribution can be watched. A file on a
// remote host cannot yet (SftpClient has no call that reads the attributes of
// a file): AddFile() says so.
//
// The owner of a file must call RemoveFile() before it is destroyed. One check
// runs at a time. Only the UI thread may call the methods. The destructor
// waits for the worker.
class FileWatcher : public wxEvtHandler {
public:
  // `notifyGlobally`: also send the events to the EventNotifier. Only the
  // global watcher (Get()) does this, so that a global listener gets each
  // change once.
  explicit FileWatcher(bool notifyGlobally = false);
  ~FileWatcher() override;

  FileWatcher(const FileWatcher &) = delete;
  FileWatcher &operator=(const FileWatcher &) = delete;

  // The watcher of the editors.
  static FileWatcher &Get();

  // Watches `path` (in the notation of `account`) and sends the events to
  // `owner`. A file that is watched already is watched again from the start
  // (see above). An error for an empty path, no owner, or a remote account.
  // The events about the file have `editorUID` (FileEvent::GetEditorUID()).
  Status AddFile(const wxString &path, const Account &account,
                 wxEvtHandler *owner, FilePageUID editorUID = 0);
  // Like AddFile() for this machine.
  Status AddFile(const wxString &path, wxEvtHandler *owner) {
    return AddFile(path, Account::LocalHost(), owner);
  }
  // Like AddFile(), after forgetting every file.
  Status SetFile(const wxString &path, const Account &account,
                 wxEvtHandler *owner);

  void RemoveFile(const wxString &path, const Account &account);
  void RemoveFile(const wxString &path) {
    RemoveFile(path, Account::LocalHost());
  }
  // The owner could not read the file after a change: the next check reports
  // it again. False when the file is not watched, or this was asked for
  // kMaxRetries times since the last change.
  bool ReportAgain(const wxString &path, const Account &account);
  bool Contains(const wxString &path, const Account &account) const;
  bool Contains(const wxString &path) const {
    return Contains(path, Account::LocalHost());
  }

  // Starts the timer. The files can be added before or after.
  void Start();
  // Stops the timer. A check that runs ends, and its answer is used.
  void Stop();
  // Stops, and forgets every file.
  void Clear();
  bool IsRunning() const;

private:
  // A file that is watched. `known` is false until the first check.
  struct WatchedFile {
    wxString path;
    Account account;
    wxEvtHandler *owner{nullptr};
    FilePageUID editorUID{0};
    // A new number for each AddFile(): the answer of a check that began before
    // is about the file as it was, and is dropped.
    unsigned generation{0};
    bool known{false};
    bool missing{false};
    // See ReportAgain().
    bool reportAgain{false};
    unsigned retries{0};
    size_t size{0};
    time_t modified{0};
  };
  // What the worker needs to know about a file.
  struct Snapshot {
    wxString key;
    wxString localPath;
    unsigned generation{0};
  };

  // The path as this machine knows it (a WSL path is a path of its share).
  static wxString GetLocalPath(const wxString &path, const Account &account);

  void OnTimer(wxTimerEvent &event);
  void OnChecked(FileWatchCheckedEvent &event);
  // Hands the files to the worker.
  void StartCheck();
  std::vector<Snapshot> TakeSnapshots() const;
  // The worker: reads the files and queues the answer.
  void RunCheck(std::vector<Snapshot> files);
  FileObservation ReadFile(const Snapshot &file) const;
  // Uses what the worker found out about one file.
  void ApplyObservation(const FileObservation &observation);
  void ApplyMissing(WatchedFile &file);
  void ApplyContent(WatchedFile &file, const FileObservation &observation);
  void SendEvent(const WatchedFile &file, wxEventType type);

  static constexpr unsigned kMaxRetries = 10;

  bool m_notifyGlobally{false};
  std::map<wxString, WatchedFile> m_files;
  unsigned m_lastGeneration{0};
  wxTimer m_timer;
  // A check was started and its answer did not come yet.
  bool m_checking{false};
  std::atomic<bool> m_cancel{false};
  std::future<void> m_future;
};

// Watches a file for the life of this object: added by the constructor,
// removed by the destructor.
class WatchedFileLocker {
public:
  WatchedFileLocker(const wxString &path, const Account &account,
                    wxEvtHandler *owner, FilePageUID editorUID,
                    FileWatcher *watcher = nullptr);
  ~WatchedFileLocker();

  // FileWatcher::ReportAgain() for this file.
  bool ReportAgain();

  WatchedFileLocker(const WatchedFileLocker &) = delete;
  WatchedFileLocker &operator=(const WatchedFileLocker &) = delete;

private:
  wxString m_path;
  Account m_account;
  FileWatcher *m_watcher{nullptr};
};

// Stops watching a file for the life of this object, and watches it again at
// the end: for the owner that changes the file itself (a save), so that it is
// not told about its own change. Does nothing when the file was not watched.
class WatchedFileDisabler {
public:
  WatchedFileDisabler(const wxString &path, const Account &account,
                      wxEvtHandler *owner, FilePageUID editorUID,
                      FileWatcher *watcher = nullptr);
  ~WatchedFileDisabler();

  WatchedFileDisabler(const WatchedFileDisabler &) = delete;
  WatchedFileDisabler &operator=(const WatchedFileDisabler &) = delete;

private:
  wxString m_path;
  Account m_account;
  wxEvtHandler *m_owner{nullptr};
  FilePageUID m_editorUID{0};
  FileWatcher *m_watcher{nullptr};
  bool m_wasWatched{false};
};
