#pragma once

#include "core/Account.h"
#include "core/FilePageUID.h"
#include "core/UiPrefs.h"

#include <optional>
#include <vector>
#include <wx/panel.h>

class FilePage;
class SessionPage;
class wxAuiNotebook;
class wxAuiNotebookEvent;
class wxMenu;

// Sent by a host when the user chooses a tab of its inner notebook. The event
// object is the page of the tab (a SessionPage or a FilePage). It is processed
// at once, and goes up through the parents to the main notebook.
wxDECLARE_EVENT(wxEVT_SESSIONHOST_PAGE_SHOWN, wxCommandEvent);

// What one tab of the top bar of the main notebook shows: a session, and the
// files that belong to it. It holds an inner notebook (wxAuiNotebook with
// GlyphTabArt) whose pages are the SessionPage and, later, its FilePages. The
// tabs are at the top and the user can move them: the session is found by its
// type, never by its place.
//
// The inner tab bar is shown only while the session has a file (see
// UpdateTabBar()): the SessionPage is a page of the notebook from the start, so
// nothing is moved when the first file comes.
class SessionHost : public wxPanel {
public:
  explicit SessionHost(wxWindow *parent);
  ~SessionHost() override;

  // The window that the pages of this host (the session, its files) are made
  // with.
  wxWindow *GetPageParent() const;
  // Makes `page` (made with GetPageParent()) a page of the inner notebook, and
  // the one that shows.
  void AddSessionPage(SessionPage *page);
  // The session of this host, or null when it has none (yet).
  SessionPage *GetSessionPage() const;
  // Gives the tab of the session its text again (see GetSessionTabLabel()):
  // called when the title of its terminal changes. Does nothing when the text
  // is the same, as titles change often. It acts on the session of this host,
  // not on the page that called.
  void UpdateSessionTab();
  // Whether the session of this host holds the file of `account` at `path` (in
  // the notation of the account): the same machine, and the file is inside the
  // working directory of the session.
  bool OwnsFile(const Account &account, const wxString &path) const;
  // The files of this host, in the order of the tabs.
  std::vector<FilePage *> GetFiles() const;
  // Every page of the inner notebook (the session and the files), in the order
  // of the tabs.
  std::vector<wxWindow *> GetPages() const;
  // The page that shows in the inner notebook, or null.
  wxWindow *GetCurrentPage() const;
  // Makes `page` the one that shows in the inner notebook. Reports no change.
  void SelectPage(const wxWindow *page);
  // Adds `file` (made with GetPageParent()) as a tab that is not selected, and
  // shows the tab bar.
  void AddFile(FilePage *file);
  // Like AddFile(), at the place `index` among the tabs (the end when it is
  // past them).
  void InsertFile(FilePage *file, size_t index);
  // Gives the tab of `file` its text, its icon and its tooltip again.
  void UpdateFileTab(const FilePage *file);
  // Removes the tab of `file` and destroys the page. The session shows in its
  // place when the file was showing; no change is reported.
  void RemoveFile(FilePage *file);
  // The session of this host was closed and its tab is about to be deleted:
  // the main notebook does not count the host any more.
  void MarkClosing();
  bool IsClosing() const;
  // Shows the inner tab bar while the host has a file, and hides it otherwise.
  void UpdateTabBar();
  // The focus goes to the page that shows (the terminal of the session, the
  // editor of a file), not to the notebook.
  void SetFocus() override;
  // The selected text of the page that shows (a file, or the terminal of the
  // session), or nullopt when nothing is selected.
  std::optional<wxString> GetSelectedText() const;

private:
  // The text of the tab of the session: the title that its terminal set, or
  // its agent, or "Terminal".
  wxString GetSessionTabLabel(const SessionPage &page) const;
  // The art of the notebook follows the theme, the outline colour and the tab
  // `height`. It does not follow them by itself: a new one for each change.
  void ApplyPrefs(TabHeight height);
  void OnThemeApplied(wxCommandEvent &event);
  void OnTabHeight(wxCommandEvent &event);
  // A tab is going to be closed (the X of the bar, a middle click): a file is
  // closed by the main notebook; the session tab is never closed from here, its
  // session closes from the top bar.
  void OnPageClose(wxAuiNotebookEvent &event);
  // A right click on a tab: the menu of a file. The session tab has none here:
  // its menu is the one of the top bar.
  void OnTabContextMenu(wxAuiNotebookEvent &event);
  // The menu of the tab of `file`: the close items, Copy Path (and Copy
  // Windows Path for a file of WSL).
  void ShowFileMenu(const FilePage &file);
  // Close, Close Other Files and Close All Files: the last two act on the
  // files of this session only.
  void AppendCloseItems(wxMenu &menu) const;
  // Does what a close item says, for the file of the editor `uid` (nothing for
  // another item).
  void RunCloseChoice(int chosen, FilePageUID uid) const;
  // Copy Path, and Copy Windows Path for a file of WSL.
  void AppendCopyItems(wxMenu &menu, const FilePage &file) const;
  // Does what the item `chosen` of that menu says (nothing for no item).
  void RunFileMenuChoice(int chosen, FilePageUID uid, const wxString &path,
                         const wxString &nativePath);
  // Puts `text` on the clipboard.
  void CopyToClipboard(const wxString &text);
  // The focus went into a page: nothing is done (see the constructor).
  void OnChildFocus(wxChildFocusEvent &event);
  // The user chose a tab: the main notebook is told
  // (wxEVT_SESSIONHOST_PAGE_SHOWN).
  void OnPageChanged(wxAuiNotebookEvent &event);

  wxAuiNotebook *m_book{nullptr};
  bool m_closing{false}; // A request in flight: nothing else holds it
};
