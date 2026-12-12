#pragma once
#include "app/AsyncGuard.hpp"
#include "app/PageSwitcherDlg.hpp"
#include "app/SearchablePage.hpp"
#include "app/SessionHandoff.hpp"
#include "core/Account.h"
#include "core/AppPaths.h"
#include "core/FileEvent.hpp"
#include "core/FileLocation.h"
#include "core/IBook.h"
#include "core/Job.h"
#include "core/NavigationHistory.h"
#include "core/PageViewEvent.hpp"
#include "core/SessionFolderCleaner.h"
#include "core/SessionUID.h"
#include "core/Spinner.h"
#include "core/TmuxCommands.h"
#include "core/UiPrefs.h"
#include "core/Workspace.h"

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <vector>
#include <wx/arrstr.h>
#include <wx/bmpbndl.h>
#include <wx/clntdata.h>
#include <wx/panel.h>
#include <wx/timer.h>

class AdapterRegistry;
class ArchiveDlg;
class FilePage;
struct LspWorkspaceSymbol;
class SessionHost;
class SessionPage;
class TmuxMachines;
class WorkspaceStore;
class wxBookCtrlEvent;
struct wxTerminalTheme;

// Outcome of a background SFTP read, handed from the worker thread to the UI
// thread by value.
struct RemoteReadResult {
  bool ok{false};
  wxString error;       // Set when !ok
  Account remoteHost;   // Where it was read from...
  wxString clickedPath; // ...and the path as it appeared in the terminal
  wxString path;        // The resolved absolute path; set when ok
  std::string content;  // The file's bytes; set when ok
};

// The pages of the main window, one tab each: a SessionPage (an agent or a
// terminal) or a FilePage (an open file). The notebook is the only source of
// truth for which pages and groups exist (a group is the name the sessions in
// it share; the "Default" group always exists), and it does everything that
// has to do with them: launching and closing, opening files, the recent order,
// the workspace file, the theme.
//
// It does not know the rest of the window. It tells what happens to the
// sessions with the events of PageViewEvent.hpp on the
// EventNotifier, and it listens there to what the side views ask for
// (wxEVT_ACTIVITYVIEW_SESSION_SELECTED, wxEVT_FILETREE_...).
class MainNotebook : public wxPanel {
public:
  explicit MainNotebook(wxWindow *parent, wxWindowID winid = wxID_ANY,
                        const wxPoint &pos = wxDefaultPosition,
                        const wxSize &size = wxDefaultSize,
                        long style = wxTAB_TRAVERSAL | wxNO_BORDER,
                        const wxString &name = wxASCII_STR(wxPanelNameStr));
  ~MainNotebook() override;

  // ---- Launching ---------------------------------------------------------
  // `selectAfterLaunch` false keeps the current focus/selection untouched
  // (used for job runs, which shouldn't steal focus from whatever the user
  // is doing when the timer fires or "Run Now" is clicked).
  bool LaunchSession(const NewSessionRequest &req,
                     bool selectAfterLaunch = true);
  // Adds `dir` to the folders the Start Agent dialog offers.
  void RememberWorkingDir(const wxString &dir);

  // Shows the Start Agent dialog, then launches on OK. `agentName` preselects
  // an agent (empty -> first defined agent); `groupName` pre-sets the group
  // field (empty -> dialog default, "Default").
  void StartAgent(const wxString &agentName = wxEmptyString,
                  const wxString &groupName = wxEmptyString);

  // Shows a plain terminal.
  void StartTerminal();
  // Asks which shell a new plain terminal runs (only where the machine has
  // several). An empty string is the default shell, no value is a cancel.
  std::optional<wxString> AskLoginShell();
  // Moves the tabs to `direction` and remembers it in the preferences.
  void SetTabPosition(wxDirection direction);
  bool SupportsTabPosition(wxDirection direction) const {
    return m_book->SupportsTabPosition(direction);
  }
  bool SupportsTabHeight() const { return m_book->SupportsTabHeight(); }
  bool SupportsTabCloseButtons() const {
    return m_book->SupportsTabCloseButtons();
  }
  // Shows `height` on the tab bars (this one and the side bar's) and remembers
  // it in the preferences.
  void SetTabHeight(TabHeight height);
  // Groups the tabs by session group, or ungroups them, and saves the choice.
  void ToggleGroupTabs();

  // Launches a one-shot session running `job`'s command/prompt, under a
  // "Jobs" group. Never persisted to workspace.json. `selectAfterLaunch`
  // false (the scheduler's default) keeps focus on whatever the user is
  // doing; pass true (e.g. "Run Now") to switch to and focus the new tab.
  void RunJob(const JobDef &job, bool selectAfterLaunch = false);

  // Rebuilds the pages from the sessions and files persisted in
  // workspace.json. Unsaved edits of a file are not kept. Remote files come
  // back a moment later (they are fetched in the background, so they are not in
  // the order of the recent pages yet: the page used last is only shown if it
  // is a session or a local file).
  // A saved session that runs in tmux has its page and terminal at once, like
  // the others; its program starts when its machine is ready (TmuxMachines, one
  // question for all the sessions of a machine, started here for all the
  // machines at the same time). Each such page tells the user what is wrong
  // with its machine in a message bar, and may be closed from there.
  void RestoreSessions();

  // ---- Theme and prefs ---------------------------------------------------
  void ApplyPrefs();
  void ApplyTheme(const wxString &themeName);
  void ApplyOptimizedDrawing();
  void ApplyFont(const wxFont &f);

  // ---- Sessions ----------------------------------------------------------
  bool CanRefreshCurrent() const;
  void RefreshCurrentSelection();
  // File > Refresh All Sessions: restarts every agent session (not the plain
  // terminals, not the jobs), as Refresh does for one.
  bool CanRefreshAllSessions() const;
  void RefreshAllSessions();
  // File > Broadcast: the user picks agent sessions and a message
  // (BroadcastDlg), which is typed into each of them
  // (SessionPage::SendPrompt()). The ones that can not take it now are named.
  bool CanBroadcastPrompt() const;
  void BroadcastPrompt();
  // Shows the Ctrl+Tab page switcher (every open session and file, most
  // recently used first) and activates the page chosen when Ctrl is released.
  // If Ctrl is already up, activates the next/previous page directly.
  void SwitchPage(bool forward);
  size_t SessionCount() const;
  // Sessions and files.
  size_t PageCount() const;
  // Prompts for confirmation, then closes every session in every group.
  void CloseAllSessions();
  // Renames the session that is showing.
  void RenameItem();
  // Whether `groupName` already contains a session named `name` with the kind
  // of client of the agent `agentName`. Names only need to be unique within a
  // group for one kind of client.
  bool IsNameExist(const wxString &name, const wxString &groupName,
                   const wxString &agentName) const;
  // The group of the session that is showing; empty for a file.
  wxString GetSelectedGroupName() const;
  bool IsEmpty() const;
  // The single SessionPage currently shown, or nullptr.
  SessionPage *GetActiveSessionPage() const;
  // The single FilePage currently shown, or nullptr.
  FilePage *GetActiveFilePage() const;
  // The name of the page (session or file) shown, if any.
  std::optional<SessionRef> GetActivePageRef() const;
  // Closes the session; the notebook may be asked from a handler of the page.
  void CloseSession(const SessionRef &ref);

  // ---- Archive -------------------------------------------------------------
  // Closes an agent session and keeps it in the archive (saved in
  // workspace.json). Asks first when the agent is working; the program gets no
  // command (like /exit), the session is just closed. Terminals are not
  // archived.
  void ArchiveSession(const SessionRef &ref);
  // The archived sessions, oldest first.
  const std::vector<ArchivedSession> &GetArchived() const { return m_archived; }
  // Starts the archived session `index` again (the agent resumes) and takes it
  // out of the archive. A name that is used already gets a number. Whether it
  // started.
  bool RestoreArchived(size_t index);
  // Takes the archived session `index` out of the archive for good.
  void DeleteArchived(size_t index);
  // Shows the list of the archived sessions (File -> Archived Sessions...).
  void ShowArchiveDialog();

  // ---- Files -------------------------------------------------------------
  // Asks for a line of the file that is showing and goes there.
  // CanGotoLine() is for the menu item and the key.
  void GotoLine();
  bool CanGotoLine() const;
  // Shows the search bar of the file that is showing, ready for the
  // replacement. CanShowReplace() is for the menu item and the key.
  void ShowReplace();
  bool CanShowReplace() const;
  // Find Definition: asks the language server where the symbol at the caret of
  // the file that is showing is defined. CanFindDefinition() is for the menu
  // item: true while a file is showing.
  void FindDefinition();
  bool CanFindDefinition() const;
  // Find References: lists where the symbol at the caret of the file that is
  // showing is used. CanFindReferences() is for the menu item: true while a
  // file is showing.
  void FindReferences();
  bool CanFindReferences() const;
  // Document Outline: lists the symbols of the file that is showing, and goes
  // to the one that the user chooses. CanShowOutline() is for the menu.
  void ShowOutline();
  bool CanShowOutline() const;
  // Open Resource: lists the files and the symbols of the workspace of the
  // session that is showing (whatever page of it shows), and goes to the one
  // that the user chooses. CanShowWorkspaceSymbols() is for the menu: true
  // while a session is there.
  void ShowWorkspaceSymbols();
  bool CanShowWorkspaceSymbols() const;

  // A jump of the user (a Find Definition, a Document Outline): remembers
  // `from`, where the user was when the jump was asked for (nothing when that
  // was not a file with a name), then shows `where` in the file of `account`,
  // opening it when it is not open (see FindOrOpenFile()). Only these jumps are
  // remembered, not a click in the file explorer, a search result or Go to
  // Line.
  void JumpTo(const std::optional<NavigationPlace> &from,
              const Account &account, const FileLocation &where);
  // Goes back to where the user was before the last jump, or forward again.
  // A file that was closed meanwhile is opened again. The Can...() are for the
  // menu items and the tools: true while a file is showing (a terminal keeps
  // Alt+Left for itself) and there is a place to go to.
  void NavigateBack();
  void NavigateForward();
  // The keys of Navigate Back and Navigate Forward, as a menu item and a
  // tooltip write them: one place for both.
  static wxString GetNavigateKey(bool back);
  bool CanNavigateBack() const;
  bool CanNavigateForward() const;

  // Opens an empty editor page named "Untitled" (the file is asked for when
  // the user saves it).
  void NewFile();

  // Opens a local file in an editor page (or reselects it if it is already
  // open).
  void OpenLocalFile(const wxString &path);
  // Whether a file can be opened: it is a page of a session, so there has to be
  // one.
  bool CanOpenFile() const;
  // Opens the local file `where.path` (like OpenLocalFile()) and puts the caret
  // at `where.line` and `where.column`, both counted from 1. No line (0 or
  // less): the file is only opened.
  void OpenFileAt(const FileLocation &where);
  // The page of a file of `account` (this machine, a WSL distribution or an ssh
  // host): an open one is shown, otherwise the file is opened. `where.path` is
  // in the notation of the account; with a line (more than 0) the caret goes
  // there, as in OpenFileAt(). Returns the page, or null when there is none
  // yet: a remote file that is not open is read on a worker thread, and the
  // caret goes to `where` when it arrives. Also null when the file can not be
  // opened.
  //
  // `searchDirs` (remote only): `where.path` may be relative to one of these
  // folders of the host. Each is tried as it is for an open page before the
  // file is fetched (where they are searched too). A folder that starts with
  // `~` or `$HOME` can not be tried here, the home of the host is not known.
  FilePage *FindOrOpenFile(const Account &account, const FileLocation &where,
                           const std::vector<wxString> &searchDirs = {});

  // Reads `clickedPath` (resolved against `searchDirs`) from `remoteHost` on
  // a worker thread, then shows it via ShowRemoteFile(). While the same file is
  // already being fetched the call starts no second fetch; if that fetch is the
  // restore of the file, the file is selected when it arrives.
  // `line` and `column` (from 1; no line: 0) say where the caret goes once the
  // file is shown; `length` (characters, 0: none) is how much is selected from
  // there, and then the column counts characters (see FileLocation).
  void OpenRemoteFile(const Account &remoteHost, const wxString &clickedPath,
                      const std::vector<wxString> &searchDirs, int line = 0,
                      int column = 0, int length = 0, bool selectWord = false);

  // Shows `text`, fetched from `path` on `remoteHost`, in an editor page.
  // Saving writes it back over SFTP. An already-open page is refreshed, unless
  // it has unsaved changes.
  // `reload` is for a page that asked for the new copy: it replaces unsaved
  // edits too (the user agreed), and the page is not selected.
  // `restoring` (the file was open in the last run) does not select the page
  // either, and is dropped when its session is gone. `pending` is the entry of
  // the file in m_restoringFiles, when it has one: its owner (the session that
  // the file was saved in) gets the page when it is there. Without one the page
  // goes to the best fit.
  void ShowRemoteFile(const Account &remoteHost, const wxString &path,
                      const wxString &text, bool editable, bool reload = false,
                      bool restoring = false,
                      const std::optional<SessionFile> &pending = std::nullopt);

  // Fetches `path` again from `remoteHost` and replaces the text of its open
  // page with it, edits included. The caller has asked the user already. False
  // if the file is being fetched already (nothing is started).
  bool ReloadRemoteFile(const Account &remoteHost, const wxString &path);

  void CloseFileByKey(const wxString &key);
  // Closes the file of the editor with this ID (asks first when there are
  // unsaved changes); nothing when it is gone.
  void CloseEditorByUID(FilePageUID uid);
  // Closes the files of the session `session`, one after the other, each
  // offering to save its unsaved changes; the user can cancel. The file of the
  // editor `kept` stays (0: none is kept), and shows in place of a file that
  // was showing.
  void CloseSessionFiles(SessionUID session, FilePageUID kept);
  // Closes `page` (offering to save unsaved changes) and removes it.
  void CloseFile(FilePage *page);

  // ---- Pages -------------------------------------------------------------
  size_t GetPageCount() const;
  // The page that is showing, or null: a session or a file (a session is the
  // page of its host).
  wxWindow *GetCurrentPage() const;
  // The tabs of the top bar: each is a session with its files, in the order of
  // the tabs.
  std::vector<SessionHost *> GetSessionHosts() const;
  std::vector<SessionPage *> GetSessions() const;
  // The session that owns a file of `account` at `path` (in the notation of the
  // account): the same machine, a working directory that holds the path, the
  // deepest one when several do. Null when no session fits.
  SessionHost *FindOwnerHost(const Account &account,
                             const wxString &path) const;
  // The session that the user is in (the host of the tab that shows), or the
  // first one; null when there is none.
  SessionHost *GetActiveHost() const;
  std::vector<SessionPage *> GetSessions(const wxString &group) const;
  std::vector<FilePage *> GetFiles() const;
  SessionPage *FindSession(const SessionRef &ref) const;
  // The session page that is `sender`, or null (the page may be gone: the
  // pointer is only compared).
  SessionPage *FindSessionBySender(const wxObject *sender) const;
  FilePage *FindFile(const wxString &key) const;
  // The session or file `ref` names, or null.
  wxWindow *FindPage(const SessionRef &ref) const;
  static std::optional<SessionRef> RefOf(wxWindow *page);
  // The groups of agent sessions: "Default" first, then in the order of the
  // tabs.
  wxArrayString GetGroupNames() const;

  // Makes `page` (a SessionPage or a FilePage) the one visible page. It also
  // becomes the most recently used one, unless `updateRecent` is false. Pages
  // that are not in the notebook are ignored.
  void ShowPage(wxWindow *page, bool updateRecent = true);

  // ---- Find ----------------------------------------------------------------
  // The page of the terminal pane of the active host while the focus is in it.
  SessionPage *FindFocusedTerminalPage() const;
  // The page that is showing, when it can be searched (a session, a file), or
  // the terminal pane while the focus is in it.
  SearchablePage *GetSearchablePage() const;
  // Where Find in Files starts for the page that is showing: what the page says
  // (SearchablePage::GetSearchTarget()), and for a file the workspace that
  // holds it (the deepest folder of a session, or of its file explorer, that
  // the file is inside), so that a search is not limited to the folder of the
  // file.
  SearchTarget GetSearchTarget() const;
  // Find in the page that is showing: a file (its bar also replaces) or a
  // session. CanFind() is for the menu items.
  void ShowFind();
  void FindNext(bool forward);
  bool CanFind() const;
  // Whether F3 / Shift+F3 are Find Next / Previous now: in a file, or in a
  // session that has a search. Otherwise a program in the terminal gets F3.
  bool CanFindNext() const;

private:
  // `base` (tmux::SessionNameFor()), with "-2", "-3", ... when a session that
  // is open, archived or being ended (StopTmux()) has the name already.
  wxString UniqueTmuxName(const wxString &base) const;
  // Ends the tmux session of `session` on its machine (Close, Delete: the agent
  // stops with it), without blocking the UI. Not for an exit (it ended by
  // itself or the user detached) and not for an archive (it is kept).
  void StopTmux(const Session &session);
  // Asks the machines which tmux sessions of the archived sessions are still
  // running, on one worker thread, and tells `dlg`
  // (ArchiveDlg::SetTmuxState()).
  void CheckArchivedTmux(ArchiveDlg &dlg) const;
  // ---- The tabs ------------------------------------------------------------
  // The window to create a file page with: it is a child of the book. A session
  // is made in a SessionHost (see AddSessionPage()).
  wxWindow *GetPageParent() { return m_book->GetPageParent(); }
  // The window that is the tab of `page` in the book: the host of a session,
  // the page itself for a file.
  wxWindow *GetTabWindowFrom(wxWindow *page) const;
  // The page that the window of a tab shows (see GetTabWindowFrom()). Null for
  // a host that has no session page (it has one, but for a moment when the
  // session page is swapped).
  wxWindow *GetPageFromTabWindow(wxWindow *window) const;
  // The index of the tab of `page` in the book, or wxNOT_FOUND.
  int FindTabIndex(const wxWindow *page) const;
  // The page of the tab `index` of the book.
  wxWindow *GetPageAtTab(size_t index) const;
  // The host that holds `page` (a session, or a file that it owns); null for
  // anything else.
  SessionHost *GetHostFrom(const wxWindow *page) const;
  // FindOwnerHost(), or GetActiveHost() when no session owns the file.
  SessionHost *GetOwnerOrActiveHost(const Account &account,
                                    const wxString &path) const;
  // The host to open the file `path` of `remote` in (see the above), logged
  // when there is none.
  SessionHost *GetHostToOpen(const wxString &path, const Account &remote) const;
  // Makes and loads the page of the local file `key` in `host`; null (and said
  // to the user, unless `restoring`) when the file can not be read.
  FilePage *MakeLocalFilePage(SessionHost &host, const wxString &key,
                              bool restoring);
  wxTerminalTheme GetFileTheme() const;
  // The path of the page of a diff or a text of git (`suffix` makes the editor
  // use its language); `remote` is set for a file of a remote host.
  wxString GetReadOnlyPath(const FileEvent &event, const wxString &suffix,
                           Account *remote) const;
  // Makes the page of a diff or a text of git in the session that the user is
  // in, with `text`; null when there is none.
  FilePage *MakeReadOnlyPage(const wxString &path, const Account &remote,
                             const wxString &text);
  // Makes the page of a remote file in `host`, with the text that was fetched.
  // `atStartup`: see AddFilePage().
  FilePage *MakeRemoteFilePage(SessionHost &host, const wxString &path,
                               const Account &remoteHost, const wxString &text,
                               bool editable, bool atStartup);
  // The index of the tab of the session `ref` names (a file is no tab of the
  // book), or wxNOT_FOUND.
  int FindSessionTabIndex(const SessionRef &ref) const;
  // The page of a remote file that is open gets the text that was fetched.
  void RefreshRemotePage(FilePage *page, const wxString &text, bool editable,
                         bool reload, bool restoring);
  // The focus goes where the user types in `page`: the terminal of a session,
  // the editor of a file.
  void FocusPage(wxWindow *page);
  // The user chose a tab of the inner notebook of a host.
  void OnHostPageShown(wxCommandEvent &event);
  // Adds a tab for `page` (not selected). The label and the icon of the tab
  // are the page's.
  void AddTab(wxWindow *page);
  // The pages that Ctrl+Tab lists, the most recently used first: every session
  // and the files of the current one, or every page (see
  // UiPrefs::switcherAllSessions).
  std::vector<SessionRef> GetSwitcherPages() const;
  // Shows the popup of Ctrl+Tab with `pages`.
  void ShowSwitcher(const std::vector<SessionRef> &pages, bool forward);
  // Removes the tab of `page` and destroys it.
  void DeleteTab(wxWindow *page);
  void DeleteAllTabs();
  // Shows the tab of `page`. Only the user's clicks send events, this does not.
  void SelectTab(wxWindow *page);
  void SetTabTitle(wxWindow *page, const wxString &title);
  // What the program in the session is doing (the spinner, the check mark, the
  // hand) is the icon of the tab; an icon that is not ok shows the session's
  // own icon.
  void SetStatusIcon(SessionPage *page, const wxBitmapBundle &status);
  // The page that is showing after the one that was showing is gone: the one
  // used most recently, but not one of `closing` (null without such a page).
  // When a file closes (`closing` is that one file) it is the one used before
  // in its own session, so the user stays there. For sessions (one, or several
  // of any hosts) it is the one used before at all.
  wxWindow *GetFallbackPage(std::span<wxWindow *const> closing = {}) const;
  // The page used most recently that is not one of `closing`, and is a page of
  // `host` when there is one.
  wxWindow *FindRecentPage(std::span<wxWindow *const> closing,
                           const SessionHost *host) const;
  // What the page switcher shows for `page`: the label, the icon, the folder.
  PageSwitcherItem DescribePage(wxWindow *page) const;

  // The user clicked a tab: its page is shown.
  void OnPageChanged(wxBookCtrlEvent &event);
  // The user clicked the close button of a tab: its page is closed.
  void OnPageClose(wxNotifyEvent &event);
  // The close button of an agent session: archives it or closes it, as the
  // preferences say (asks, by default).
  void CloseOrArchiveSession(const SessionRef &ref);
  // A right click on a tab: the menu of its page.
  void OnTabContextMenu(wxCommandEvent &event);
  // A right click on the bar, where there is no tab: start an agent or a
  // terminal.
  void OnBarContextMenu(wxCommandEvent &event);
  // The focus went into a page: nothing is done (see the constructor).
  void OnChildFocus(wxChildFocusEvent &event);
  // A theme was applied: the book gets its background and the tabs of the
  // theme.
  void OnThemeApplied(wxCommandEvent &event);
  // wxEVT_APP_TAB_HEIGHT: shows the tab height.
  void OnTabHeight(wxCommandEvent &event);
  void OnTreeSashChanged(wxCommandEvent &event);
  void OnPageClicked(wxCommandEvent &event);
  // The application is closing: each file with changes is closed like the user
  // does (CloseFile() asks Save / Discard / Cancel). Cancel stops the closing.
  // The files are closed one by one, so the ones that were answered before a
  // Cancel stay closed.
  void OnAppClosing(wxCloseEvent &event);

  // ---- Events on the EventNotifier ------------------------------------------
  void SendPageEvent(wxEventType type, const SessionRef &ref,
                     const Account &account = Account::LocalHost(),
                     const SessionRef &oldRef = {},
                     PageActivity activity = PageActivity::None,
                     const wxString &workingDir = wxEmptyString,
                     PageType pageType = PageType::kSession,
                     const wxString &path = wxEmptyString,
                     const wxString &oldFilePath = wxEmptyString,
                     FilePageUID editorUID = 0);
  // wxEVT_PAGE_ADDED / wxEVT_PAGE_REMOVED / wxEVT_PAGE_RENAMED for a file page.
  // `oldPath` is for the rename: the path that the file had.
  void SendFilePageEvent(wxEventType type, const FilePage *page,
                         const wxString &oldPath = wxEmptyString);
  // The side views ask (they arrive on the EventNotifier):
  // The user chose a session in the file explorer or in the activity view.
  void OnShowSessionRequested(SessionPageEvent &event);
  // The user chose another folder for the side bar of a session: it is saved.
  void OnSideDirChanged(SessionPageEvent &event);
  // A file or a folder of the file explorer was double clicked.
  void OnFileTreeActivated(FileEvent &event);
  // Hands the file of `event` to the default application of this machine.
  void OpenWithDefaultApp(const FileEvent &event) const;
  void OnShowDiff(FileEvent &event);
  void OnShowGitText(FileEvent &event);
  // Shows the text of `event` (GetString()) in a read-only page of the file
  // GetPath() with `suffix` added.
  void ShowReadOnlyText(const FileEvent &event, const wxString &suffix);
  void OnAppPrefsSaved(wxCommandEvent &event);

  // The file that is showing and its caret; nothing for another page and for a
  // file that has no name or no file (see FilePage::GetNavigationPlace()).
  std::optional<NavigationPlace> GetCurrentPlace() const;
  // NavigateBack() and NavigateForward().
  void Navigate(bool back);
  // Every page, most recently used first: `first` (if given), then m_recent,
  // then the pages never used, in the order of the tabs.
  std::vector<SessionRef>
  GetPagesByRecency(const std::optional<SessionRef> &first) const;
  void OnPageSwitcherDone(wxCommandEvent &event);
  // The modeless Ctrl+Tab switcher (null when closed) and its rows.
  PageSwitcherDlg *m_switcher{nullptr};
  std::vector<SessionRef> m_switcherPages;
  // Makes `ref` the most recently used page.
  void TouchRecent(const SessionRef &ref);
  // Renames the entries of m_recent that are `from` (a page) to `to`.
  void RenameRecent(const SessionRef &from, const SessionRef &to);
  // Persists the workspace shortly (coalesced); for changes that only touch
  // the order of the recent list.
  void SyncWorkspaceSoon();
  // Rebuilds a full Workspace snapshot from the current UI state (pages +
  // recent list) and writes it as the complete contents of workspace.json. No
  // caller ever incrementally patches the file — every mutation ends here.
  void SyncWorkspaceToDisk();
  // The parts of the workspace that SyncWorkspaceToDisk() writes.
  void FillWorkspaceSessions(Workspace &ws) const;
  // `session` (a copy of the one of `page`) keeps the folder that the page is
  // in now, where that is worth saving.
  void KeepCurrentDir(const SessionPage &page, Session *session) const;
  void FillWorkspaceFiles(Workspace &ws) const;
  // `files` in the order of the last run; the new ones last.
  void SortFilesByLastRun(std::vector<SessionFile> *files) const;
  void FillWorkspaceTabOrder(Workspace &ws) const;
  // The saved order of the tabs, with the remote files that are still coming
  // back, and `current` (the tabs now).
  std::vector<SessionRef>
  MergeTabOrder(const std::vector<SessionRef> &current) const;
  // The pages in the order of the tabs.
  std::vector<SessionRef> GetTabOrder() const;
  // Whether `ref` is a remote file that is still coming back from the last run.
  bool IsRestoringRef(const SessionRef &ref) const;
  void FillWorkspaceRecent(Workspace &ws) const;

  // ---- Context menus (MainNotebookMenus.cpp) --------------------------------
  // `on` is the view to pop the menu up on.
  void ShowPageMenu(wxWindow *page, wxWindow *on,
                    const wxPoint &position = wxDefaultPosition);
  void ShowSessionMenu(SessionPage *page, wxWindow *on,
                       const wxPoint &position);
  void ShowBackgroundMenu(wxWindow *on,
                          const wxPoint &position = wxDefaultPosition);
  // Where the book wants the menu of `event`, in the client coordinates of the
  // window of the book; wxDefaultPosition: at the pointer.
  wxPoint GetMenuPositionFrom(const wxCommandEvent &event) const;
  // Adds the commands for the group `groupName` (Start Agent, Rename, Close
  // and Refresh Group) to `menu`, under a "Group" sub menu.
  void AppendGroupMenu(wxMenu &menu, const wxString &groupName);
  // The steps of ShowSessionMenu().
  void AppendCloseItem(wxMenu &menu, const SessionRef &ref);
  void AppendTerminalItems(wxMenu &menu, SessionPage *page);
  void AppendAgentItems(wxMenu &menu, SessionPage *page);
  void AppendDuplicateItems(wxMenu &menu, SessionPage *page);
  void AppendArchiveItem(wxMenu &menu, const SessionRef &ref);
  wxMenu *CreateMoveToGroupMenu(const Session &session);
  void AppendMoveToGroupItem(wxMenu &menu, const SessionRef &ref,
                             const wxString &groupName);
  void AppendNewGroupItem(wxMenu &menu, const SessionRef &ref,
                          const wxString &currentGroupName);
  void AppendTmuxItems(wxMenu &menu, SessionPage *page);
  // The layout of the tabs, at the end of the menu of a tab and of the bar:
  // Collapse / Expand All Groups, Group Tabs, Tab Position and Tab Height.
  void AppendTabLayoutItems(wxMenu &menu);
  void AppendTabGroupsItems(wxMenu &menu);
  // Whether the book has more than one tab position: else there is no menu.
  bool HasTabPositionChoice() const;
  wxMenu *CreateTabPositionMenu();
  wxMenu *CreateTabHeightMenu();

  // ---- Showing pages ----------------------------------------------------
  // Whether `page` is a page of this notebook.
  bool IsPage(wxWindow *page) const;
  // `page` is the tab that is showing: what follows. It does not select the
  // tab (the book did, or ShowPage() did): the file explorer, the title and the
  // status bar, the recent list.
  void PageShown(wxWindow *page, bool updateRecent);
  // Shows some page after the active one was removed; see GetFallbackPage().
  void SelectFallbackPage();

  // ---- Adding / removing pages ------------------------------------------
  // Attaches an already-constructed SessionPage to the book.
  SessionPage *AddSession(SessionPage *page);
  // Tells the other views about a page that AddSession() attached.
  void SendSessionAdded(SessionPage *page);
  // Creates and adds a terminal/agent page for an existing Session, in a new
  // host. Null when the page could not be made.
  SessionPage *AddSessionPage(const Session &session, bool resume);
  // The agent that `session` runs (none for a terminal or a job), or an error
  // when the agent is not defined.
  StatusOr<std::optional<AgentDef>>
  GetAgentDefFrom(const Session &session) const;
  // Closes the files of `host` (Save / Discard / Cancel for each). False when
  // one is still open: the user said Cancel, or it is being uploaded. The
  // session of a host is closed only after this.
  bool CloseFilesOf(SessionHost *host);
  // The keys of the files of the session `session`, but for the one of the
  // editor `kept`.
  std::vector<wxString> GetFileKeysToClose(SessionUID session,
                                           FilePageUID kept) const;
  // The deepest folder of a session of `account` (its working folder, or the
  // one of its file explorer) that holds the file at `path`; empty when none
  // does.
  wxString FindWorkspaceFolder(const Account &account,
                               const wxString &path) const;
  // Makes `best` the deeper folder of `session` that holds `path`, if one is
  // deeper than it.
  void KeepDeepestRoot(const SessionPage &session, const wxString &path,
                       wxString &best) const;
  // Open Resource: jumps to the file or the symbol that the user chose, in a
  // file of `account`.
  void JumpToSymbol(const Account &account, const LspWorkspaceSymbol &chosen);
  // The file that the commands of a file act on (Go to Line...): the one that
  // shows, unless the focus is in the terminal pane below it.
  FilePage *FindCommandFile() const;
  // FindCommandFile() when its text can be replaced, else null.
  FilePage *FindReplaceFile() const;
  // The file of the editor with this ID, or null when it is not open.
  FilePage *FindFileByUID(FilePageUID uid) const;
  // Closes the files `keys` as one step: the views that follow the page that
  // shows wait for the end of it.
  void CloseFiles(const std::vector<wxString> &keys);
  bool CloseFilesOfSessions(const std::vector<SessionPage *> &sessions);
  // Closes the file `key` names, showing it first when it has changes (the
  // question is about it). Whether it is closed.
  bool CloseFileAsking(const wxString &key);
  // What the user is asked when a session is closed (or archived).
  bool ConfirmArchiveWhileWorking(const wxString &sessionName);
  // Ends the tmux session of the session and closes it.
  void StopAndCloseSession(const SessionRef &ref);
  // Sets `action` from the preferences, or from the user when they say Ask.
  // False when the user cancels.
  bool ChooseCloseAction(const wxString &sessionName, CloseAction *action);
  bool AskCloseAction(const wxString &sessionName, CloseAction *action);
  // The question "Archive instead of closing?": the answer of the dialog;
  // `remember` says whether the user wants it not to be asked again.
  int ShowArchiveQuestion(const wxString &sessionName, bool *remember);
  // Whether the session can be archived now: its working question (if any) and
  // its files (Save / Discard / Cancel) are answered.
  bool IsReadyToArchive(const SessionRef &ref);
  // What is left to clear when every page is gone.
  void ClearAfterClosingAll();
  // Registers the fetch of a remote file: false when one is going on already
  // (the file is shown when it comes). `where` is where the caret goes.
  bool BeginRemoteFetch(const Account &remoteHost, const wxString &clickedPath,
                        const FileLocation &where);
  // Reads the file on the worker thread (nothing of the UI is used).
  RemoteReadResult
  ReadRemoteFile(const Account &remoteHost, const wxString &clickedPath,
                 const std::vector<wxString> &searchDirs) const;
  void SaveCloseAction(CloseAction action);
  bool ConfirmCloseSessions(size_t count);
  // The page used before is shown when the one that shows is going to close.
  void ShowPageBeforeClosing(const std::vector<SessionPage *> &sessions);
  // Tells the others that the session goes, and removes its tab.
  void DeleteSessionTab(SessionPage *page);
  // What DeleteAll() forgets: the files that were to be saved, or to come back.
  void ForgetPendingFiles();
  // The parts of RestoreSessions().
  void PrepareTmuxMachines(const std::vector<Session> &sessions);
  void RestorePages(const std::vector<Session> &sessions);
  // `atStartup`: the files come back with the application, and take the place
  // they had among the tabs (SessionFile::atStartup).
  void RestoreFiles(const std::vector<SessionFile> &files, bool atStartup);
  // One file of the last run: in its session (a local file at once, a remote
  // one when it arrives). Nothing when its session is gone, or when the file is
  // open or on its way already.
  void RestoreFile(const SessionFile &file);
  void RestoreLocalFile(SessionHost &host, const wxString &path,
                        bool atStartup);
  // The files of an archived session, opened in the session `owner` that was
  // restored from it.
  void RestoreFilesOfArchived(const ArchivedSession &archived,
                              const SessionRef &owner);
  void ShowLastUsedPage(const std::vector<SessionRef> &recent);
  // Whether a file can be opened; says so in the status bar when it can not.
  bool EnsureCanOpenFile() const;
  // Adds `page` (made with host->GetPageParent()) as a tab of `host`. A file
  // that is `atStartup` takes the place it had among the tabs of the host (see
  // GetRestoredTabIndex()); any other goes last.
  void AddFilePage(SessionHost *host, FilePage *page, bool atStartup = false);
  // The files of `host` as they are saved, with `owner` as their session.
  std::vector<SessionFile> GetSessionFiles(const SessionHost &host,
                                           const SessionRef &owner) const;
  // The host of the session that `ref` names; null when there is none.
  SessionHost *FindHostByRef(const SessionRef &ref) const;
  // The place of `page` among the tabs of `host` in the last run (see
  // Workspace::tabOrder): the number of pages of the host that came before it.
  // A page that was not in the last run is at the end, so it comes after those
  // that were.
  size_t GetRestoredTabIndex(SessionHost &host, wxWindow *page) const;
  // The place of `page` in the saved tab order; past the end when it is not
  // there.
  size_t GetStartupTabRank(wxWindow *page) const;
  // Removes `page` and destroys it. If it was the active page, another one is
  // shown first. A session tab is deleted later (CallAfter), once the other
  // page shows; until then its host is marked as closing, and no query
  // (GetSessions(), FindSession(), GetCurrentPage()...) returns it.
  void RemovePage(wxWindow *page);
  // Shows the page that takes over from `page`, when `page` was the one that
  // showed.
  void ShowFallbackBeforeRemoving(wxWindow *page, bool wasActive);
  // The deferred end of RemovePage() for a session: destroys the hosts that
  // are closing. Does nothing when there are none.
  void DeleteClosingHosts();
  // Tells the others that the session goes (wxEVT_PAGE_REMOVED).
  void SendSessionRemoved(SessionPage *page);

  void DeleteGroupByName(const wxString &name);
  void DeleteAll();
  // Stops the tmux sessions of `pages` and deletes their tabs.
  void StopAndDeleteTabs(const std::vector<SessionPage *> &pages);
  // The data of `pages` (kept to clean up after the pages are gone).
  std::vector<Session>
  GetSessionCopies(const std::vector<SessionPage *> &pages) const;
  // The folders that the open and the archived sessions use (their folders,
  // and where their terminals are now).
  std::vector<wxString> GetUsedFolders() const;
  // After `closed` were closed (or deleted from the archive): deletes their
  // folders in the sessions folder that no other session uses.
  void RemoveClosedSessionFolders(const std::vector<Session> &closed);
  void RenameGroup(const wxString &oldName);
  void RenameSession(SessionPage *page);
  // The agent sessions: not the plain terminals, not the jobs.
  std::vector<SessionPage *> GetAgentSessions() const;
  // Opens the Start Agent dialog pre-filled with `page`'s agent and group,
  // and an auto-generated unique name, so the user launches a fresh,
  // independent session cloned from it. With a `summary` (of "Duplicate with
  // Summary", see SessionPage::StartHandoff()), the summary is written to the
  // folder of the new session first (HandoffDelivery), and the session starts
  // with it (OnHandoffDelivered()).
  void DuplicateSession(SessionPage *page, const wxString &summary = {});
  void RefreshGroup(const wxString &groupName);
  void MoveSessionToGroup(const SessionRef &ref, const wxString &toGroupName);

  // Callers reached from a menu/native callback must go through these via
  // CallAfter rather than removing pages directly — deleting a page
  // synchronously from inside such a callback can crash the native macOS
  // outline view mid-redraw.
  // The archive dialog asks to restore / delete a session; the list is shown
  // again after.
  void OnArchiveRestore(wxCommandEvent &e);
  void OnArchiveDelete(wxCommandEvent &e);
  void OnSessionExited(wxCommandEvent &e);
  // The user closed a session that could not start: its tmux session is ended
  // and the tab closes (see wxEVT_SESSION_CLOSE_REQUESTED).
  void OnSessionCloseRequested(wxCommandEvent &e);
  // A page started / stopped working, or is done (OSC 7501).
  void OnSessionProgram(wxCommandEvent &e);
  void OnSessionCwd(wxCommandEvent &e);
  // A saved field of a session changed (its tmux name): save the workspace.
  void OnSessionChanged(wxCommandEvent &e);
  // "Duplicate with Summary": the agent of a page wrote the summary (the
  // Start Agent dialog opens), and the summary is in the folder of the new
  // session (it starts), or could not be written there.
  void OnSessionSummaryReady(wxCommandEvent &e);
  void OnHandoffDelivered(HandoffDeliveryEvent &e);
  void OnHandoffDeliveryFailed(HandoffDeliveryEvent &e);
  // The delivery that sent `e` has done its work: it goes (deferred).
  void EndHandoffDelivery(const wxEvent &e);
  // The spinner turned: the tabs of the working pages get the new frame.
  void OnSpinnerFrame();
  // Shows what `page` is doing (the spinner, the check mark or the hand) as
  // the icon of its tab.
  void ApplyPageIcon(SessionPage *page);
  // Runs the spinner timer while at least one page is working.
  void UpdateSpinnerTimer();
  void OnIdleEvent(wxIdleEvent &e);
  void OnFileSaveStarted(FileEvent &e);
  void OnFileSaveDone(FileEvent &e);
  void OnFileModifiedChanged(FileEvent &e);
  void OnFilePathChanged(FileEvent &e);
  // Puts the tabs in the order of the last run (the workspace). The pages that
  // are not in it stay after the others.
  void ApplyTabOrder();
  // Puts the tab of `page` in the tab group named like the group of the page
  // (the group of the session, "Files" for a file). The tab group is made when
  // it is not there.
  void GroupPage(wxWindow *page);
  // The id of the tab group called `groupName`, or wxNOT_FOUND.
  int FindGroupId(const wxString &groupName) const;
  // Makes the tab groups, or takes them away, as the preferences say.
  void ApplyTabGrouping();
  // Gives the tabs of the files their text again (FilePage::GetTabLabel()):
  // the preferences say whether it has the folder.
  void ApplyFileTabLabels();
  void OnRemoteFileRead(const RemoteReadResult &result);
  // A reload of a remote file did not give a text (a failed read, a binary
  // file): its page drops the state it kept for the text that did not come.
  void CancelReload(const wxString &key);
  // Takes the file out of m_restoringFiles and gives it; nothing when it was
  // not there.
  std::optional<SessionFile> TakeRestoringFile(const wxString &key);
  bool IsRestoringFile(const wxString &key) const;

  void SavePrefs();
  // Gives the toolbars the style of the theme of the application.
  void ApplyToolBarStyles();

  // Sets the panel's background style before Create() and returns whether
  // the platform supports a glass background for this panel.
  bool PrepareGlassBackground();
  // Creates the book and adds its window to the notebook's sizer.
  void CreateBook(bool glass);
  // Loads the status icons for sessions that are waiting or finished.
  void LoadMenuIcons();
  // Connects selection, close, context-menu and focus events from the book.
  void BindBookEvents();
  // Connects session, page switcher and idle events on this panel.
  void BindNotebookEvents();
  // Connects application, sidebar and file events from EventNotifier.
  void BindNotifierEvents();
  // Connects file save, modification and path changes from EventNotifier.
  void BindFileEvents();

  std::unique_ptr<IBook> m_book;

  const AdapterRegistry *m_registry{nullptr};
  WorkspaceStore *m_workspaceStore{nullptr};
  AppPaths m_paths;

  // Where the user was before each jump (see JumpTo()).
  NavigationHistory m_history;
  // Pages by name, most recently used first: the Ctrl+Tab order, persisted
  // in workspace.json. May name pages that were closed since; the users skip
  // those.
  std::vector<SessionRef> m_recent;
  bool m_syncPending{false};
  // The files of the last run that are not pages yet: the remote ones that are
  // being fetched again (they are forgotten by DeleteAll()). They stay in
  // workspace.json until the fetch is over, so a quit in between loses none.
  std::vector<SessionFile> m_restoringFiles;
  // The archive (see ArchiveSession()); loaded from workspace.json.
  std::vector<ArchivedSession> m_archived;
  // Deletes the folders of the closed sessions (~/.kennel/sessions), on a
  // worker thread.
  SessionFolderCleaner m_folderCleaner;
  // Knows the machines that sessions run in tmux on, and prepares each one once
  // (the pages ask it with events).
  std::unique_ptr<TmuxMachines> m_tmuxMachines;
  // The tmux sessions that are being ended on their machine (StopTmux()): their
  // names are not given to a new session until the kill is done.
  std::set<wxString> m_stoppingTmux;
  // For the threads of StopTmux(), see AsyncGuard.hpp.
  AliveFlag m_alive{MakeAliveFlag()};
  // Remote files that were being restored when the workspace was cleared: their
  // results are dropped.
  std::set<wxString> m_ignoreRemote;
  // Where to put the caret of the remote files that are being fetched, by key.
  std::map<wxString, FileLocation> m_gotoAfterFetch;
  // The restoring files that the user asked for while they were being fetched:
  // they are selected when they arrive.
  std::set<wxString> m_selectWhenRestored;

  // Per-job run counter (job name -> next sequence number), so consecutive
  // runs of the same job get distinct tab names ("Test Job #1", "#2", ...)
  // instead of colliding with a still-open previous run's tab.
  std::map<wxString, int> m_jobRunCounters;

  // Keys of remote files whose page should close once the save that was
  // started for them succeeds (the user chose "Save" when closing).
  std::set<wxString> m_closeAfterSave;

  // Keys (see Account::GetFileKey) of remote files currently being fetched.
  std::set<wxString> m_fetchingRemote;
  // The ones of those that are a reload (see ReloadRemoteFile()).
  std::set<wxString> m_reloadingRemote;

  wxBitmapBundle m_handIcon;
  wxBitmapBundle m_checkIcon;
  Spinner m_spinner{[this](const wxBitmapBundle &) { OnSpinnerFrame(); }};
  bool m_idleHandled{false};
  // The summaries of "Duplicate with Summary" that are being written to the
  // folders of their new sessions.
  std::vector<std::unique_ptr<HandoffDelivery>> m_handoffDeliveries;
};
