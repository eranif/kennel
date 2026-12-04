#pragma once

#include "core/Account.h"
#include "core/FilePageUID.h"
#include "core/Status.h"

#include <wx/event.h>
#include <wx/string.h>

#include <string>

// Where a remote file lives. Empty (no host) means "not remote". The same
// information as an Account of the kind HostType::kRemote.
struct RemoteHostDetails {
  wxString host; // Host name, or an ~/.ssh/config alias
  wxString user; // Empty -> the ssh default
};

// Event about a file or a folder: which one (the path, and the Account it is
// on), plus the usual wxCommandEvent payload (GetInt()/GetString()). Sent by
// the file views (FileTreeCtrl, see its events) and by FilePage (the save
// events at the end of this file).
class FileEvent : public wxCommandEvent {
public:
  explicit FileEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : wxCommandEvent(type, id) {}
  FileEvent(const FileEvent &) = default;

  wxEvent *Clone() const override { return new FileEvent(*this); }

  // The full path, in the notation of the file system it is on (a Linux path
  // for a remote host or for WSL).
  const wxString &GetPath() const { return m_path; }
  void SetPath(const wxString &path) { m_path = path; }

  // GetPath() as this machine knows it: a WSL path is a Linux path, Windows
  // needs the path of its share. A remote path is returned as it is.
  wxString GetLocalPath() const;

  // wxEVT_FILE_PATH_CHANGED: the path the page had (in the notation of
  // GetAccount()), when GetPath() is the new one.
  const wxString &GetOldPath() const { return m_oldPath; }
  void SetOldPath(const wxString &path) { m_oldPath = path; }

  // wxEVT_FILE_SAVED: the ID of the editor of the file that was saved (see
  // IEditor::GetEditorUID()); zero for the other events.
  FilePageUID GetEditorUID() const { return m_editorUID; }
  void SetEditorUID(FilePageUID uid) { m_editorUID = uid; }

  // Whether the path is a folder.
  bool IsDir() const { return m_isDir; }
  void SetIsDir(bool isDir) { m_isDir = isDir; }

  // wxEVT_FILETREE_ACTIVATED: the user asked for the built-in editor, whatever
  // the type of the file is.
  void SetOpenInEditor(bool openInEditor) { m_openInEditor = openInEditor; }
  // Whether activating the file hands it to the default application of this
  // machine: an image, a movie, a PDF, an archive, a font or a database (known
  // by the extension, nothing is read). Not for a remote file, a place in a
  // file (a line) or when the editor was asked for.
  bool NeedsDefaultApp() const;

  // Where the caret goes when the file is opened, both counted from 1. No line
  // (0, the default): the file is only opened.
  int GetLine() const { return m_line; }
  int GetColumn() const { return m_column; }
  // How many characters from the column are selected (a match of a search; the
  // column and the length count characters then). 0: none.
  int GetLength() const { return m_length; }
  void SetLocation(int line, int column, int length = 0) {
    m_line = line;
    m_column = column;
    m_length = length;
  }

  // The place the file is on.
  const Account &GetAccount() const { return m_account; }
  void SetAccount(const Account &account) { m_account = account; }

  bool IsRemote() const { return m_account.IsRemote(); }
  // The remote host (and user) of the file, empty for a file that is not on a
  // remote account. Kept for the code that works with RemoteHostDetails; the
  // account holds it.
  RemoteHostDetails GetRemoteHostDetails() const {
    if (!m_account.IsRemote()) {
      return {};
    }
    return {m_account.GetName(), m_account.GetUser()};
  }
  void SetRemoteHostDetails(const RemoteHostDetails &details) {
    m_account = details.host.empty()
                    ? Account::LocalHost()
                    : Account::Remote(details.host, details.user);
  }

  // Outcome of the operation the event reports (e.g. a save).
  const Status &GetStatusCode() const { return m_status; }
  void SetStatusCode(const Status &status) { m_status = status; }

  // Identifies the file across opens: "<path>" locally, "<host>:<path>"
  // remotely.
  wxString GetKey() const { return MakeKey(m_path, GetRemoteHostDetails()); }
  static wxString MakeKey(const wxString &path,
                          const RemoteHostDetails &remoteHost) {
    return remoteHost.host.empty() ? path : remoteHost.host + ":" + path;
  }

private:
  wxString m_path;
  wxString m_oldPath;
  FilePageUID m_editorUID{0};
  bool m_isDir{false};
  bool m_openInEditor{false};
  int m_line{0};
  int m_column{0};
  int m_length{0};
  Account m_account;
  Status m_status;
};

// Sent on the EventNotifier (queued) by a FilePage when SaveAsync() starts an
// upload.
wxDECLARE_EVENT(wxEVT_FILE_SAVE_STARTED, FileEvent);
// Sent on the EventNotifier (queued) by a FilePage when the upload finishes;
// GetStatusCode() holds the outcome.
wxDECLARE_EVENT(wxEVT_FILE_SAVE_DONE, FileEvent);

// Sent on the EventNotifier (processed, so before and after the files are
// closed) around the closing of all the files at once (Close All Files). The
// views that follow the page that is showing (the file explorer selects its
// file) have nothing to follow meanwhile: they skip the work until the end.
wxDECLARE_EVENT(wxEVT_CLOSE_ALL_FILES_STARTED, wxCommandEvent);
wxDECLARE_EVENT(wxEVT_CLOSE_ALL_FILES_ENDED, wxCommandEvent);

// Sent on the EventNotifier by a FilePage when the file became modified or was
// saved (or reloaded): GetInt() is 1 for modified. The event object is the
// page; the event is pending, so the page may be gone: compare the pointer
// only.
wxDECLARE_EVENT(wxEVT_FILE_MODIFIED_CHANGED, FileEvent);
// Sent on the EventNotifier by a FilePage that got a file (an untitled page
// that was saved): GetPath() is the new path, GetOldPath() the old one. The
// event object is the page; the event is pending, so the page may be gone:
// compare the pointer only.
wxDECLARE_EVENT(wxEVT_FILE_PATH_CHANGED, FileEvent);
// Sent on the EventNotifier when a file was saved (a local file, and a remote
// one when the upload worked): GetPath() and GetAccount() tell which. The views
// that show the state of the file (the git view) read it again.
wxDECLARE_EVENT(wxEVT_FILE_SAVED, FileEvent);
