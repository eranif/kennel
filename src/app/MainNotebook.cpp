#include "app/MainNotebook.hpp"

#include "PopupStyle.hpp"
#include "app/ArchiveDlg.hpp"
#include "app/BroadcastDlg.hpp"

#include "GlyphTabPainter.h"
#include "StartAgentDialog.hpp"
#include "ThemeLoader.h"
#include "ThemeManager.h"
#include "app/ActivityView.hpp"
#include "app/AppTheme.h"
#include "app/AssetBootstrap.h"
#include "app/FilePage.hpp"
#include "app/FileTreeCtrl.hpp"
#include "app/GitPanel.hpp"
#include "app/GotoAnythingBar.hpp"
#include "app/MainFrame.h"
#include "app/PageNames.h"
#include "app/PageSwitcherDlg.hpp"
#include "app/SessionHost.hpp"
#include "app/SessionPage.hpp"
#include "app/SettingsDlg.hpp"
#include "app/TabIcon.h"
#include "app/TabPadding.h"
#include "app/TmuxMachines.hpp"
#include "app/WorkspaceSymbolDlg.hpp"
#include "core/AdapterRegistry.h"
#include "core/AppManager.h"
#include "core/ClientAdapter.h"
#include "core/EventNotifier.hpp"
#include "core/FileOrigin.h"
#include "core/Globals.hpp"
#include "core/IManager.h"
#include "core/JobLog.h"
#include "core/Logger.h"
#include "core/PromptFileRemover.h"
#include "core/SftpClient.h"
#include "core/TmuxClient.h"
#include "core/Workspace.h"
#include "core/WorkspaceStore.h"
#include "core/WslPath.h"
#include "terminal_view.h"

#include "core/Helpers.h"
#include <algorithm>
#include <optional>
#include <thread>
#include <wx/choicdlg.h>
#include <wx/dir.h>
#include <wx/fontdlg.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/richmsgdlg.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/textdlg.h>
#include <wx/utils.h>
#include <wx/wupdlock.h>
#include <wx/xrc/xmlres.h>

namespace {
wxString GetTabTitleFrom(wxWindow *page) {
  if (auto *session = dynamic_cast<SessionPage *>(page)) {
    return session->GetSession().name;
  }
  return wxString{};
}

wxBitmapBundle IconOf(wxWindow *page) {
  if (auto *session = dynamic_cast<SessionPage *>(page)) {
    return TabIcon(SessionIconFor(session->GetSession()), false,
                   session->GetTabBadge());
  }
  return wxBitmapBundle{};
}
} // namespace

namespace {
// The key of a file page (see Account::GetFileKey) for a saved file.
wxString KeyOfFile(const SessionFile &file) {
  if (file.remoteHost.empty()) {
    return file.path;
  }
  return Account::Remote(file.remoteHost, file.remoteUser)
      .GetFileKey(file.path);
}

void PushRecent(std::vector<wxString> &list, const wxString &value,
                size_t maxSize = 10) {
  if (value.empty()) {
    return;
  }
  list.erase(std::remove(list.begin(), list.end(), value), list.end());
  list.insert(list.begin(), value);
  if (list.size() > maxSize) {
    list.resize(maxSize);
  }
}
} // namespace

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

MainNotebook::MainNotebook(wxWindow *parent, wxWindowID winid,
                           const wxPoint &pos, const wxSize &size, long style,
                           const wxString &name)
    : m_registry(&AppManager::Get().Adapters()),
      m_workspaceStore(&AppManager::Get().Workspace()),
      m_paths(AppManager::Get().Paths()),
      m_archived(AppManager::Get().InitialWorkspace().archived),
      m_tmuxMachines(std::make_unique<TmuxMachines>()) {
  // A glass background shows through the tab bar (see below): the panel must
  // be transparent, and wx can only make it so before the window exists.
#ifdef __WXMAC__
  const bool glass = IsTransparentBackgroundSupported();
  if (glass) {
    SetBackgroundStyle(wxBG_STYLE_TRANSPARENT);
  }
#else
  const bool glass = false;
#endif

  Create(parent, winid, pos, size, style, name);
  SetSizer(new wxBoxSizer(wxVERTICAL));
  // Above the pages; hidden until it is asked for.
  m_gotoBar = new GotoAnythingBar(this);
  GetSizer()->Add(m_gotoBar, wxSizerFlags(0).Expand());
  m_gotoBar->Hide();

  m_book = new GlyphBook(
      this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
      wxAUI_NB_CLOSE_ON_ACTIVE_TAB | wxAUI_NB_TAB_MOVE |
          wxAUI_NB_MIDDLE_CLICK_CLOSE | wxAUI_NB_CLOSE_ON_ALL_TABS |
          wxAUI_NB_SCROLL_BUTTONS | wxAUI_NB_TAB_FIXED_WIDTH | wxAUI_NB_RIGHT |
          wxBORDER_NONE,
      wxS("GlyphBook"), /*transparentTabBar=*/glass);
  m_book->SetTabPaddingY(TabPaddingOf(AppManager::Get().GetPrefs().tabHeight));

  m_book->GetTabBar()->SetCursor(wxCURSOR_HAND);
  GetSizer()->Add(m_book, wxSizerFlags(1).Expand());
  Layout();

  if (const wxString path = ResolveIconPath("hand.svg");
      !path.empty() && wxFileName::FileExists(path)) {
    m_handIcon = wxBitmapBundle::FromSVGFile(path, wxSize(16, 16));
  }
  if (const wxString path = ResolveIconPath("check.svg");
      !path.empty() && wxFileName::FileExists(path)) {
    m_checkIcon = wxBitmapBundle::FromSVGFile(path, wxSize(16, 16));
  }

  m_book->Bind(wxEVT_BOOKCTRL_PAGE_CHANGED, &MainNotebook::OnPageChanged, this);
  Bind(wxEVT_SESSIONHOST_PAGE_SHOWN, &MainNotebook::OnHostPageShown, this);
  m_book->Bind(wxEVT_GLYPHBOOK_PAGE_CLOSE, &MainNotebook::OnPageClose, this);
  m_book->Bind(wxEVT_GLYPHBOOK_TAB_CONTEXT_MENU,
               &MainNotebook::OnTabContextMenu, this);
  m_book->Bind(wxEVT_GLYPHBOOK_BAR_CONTEXT_MENU,
               &MainNotebook::OnBarContextMenu, this);
  // Runs before the book's own handler, which selects the page the focus went
  // into; not skipped, so a focus never changes the selected page.
  m_book->Bind(wxEVT_CHILD_FOCUS, &MainNotebook::OnChildFocus, this);
  // What the file explorer asks for, and the theme, come on the EventNotifier.
  EventNotifier::Get()->Bind(wxEVT_THEME_APPLIED, &MainNotebook::OnThemeApplied,
                             this);
  EventNotifier::Get()->Bind(wxEVT_APP_CLOSING, &MainNotebook::OnAppClosing,
                             this);
  EventNotifier::Get()->Bind(wxEVT_ACTIVITYVIEW_SESSION_SELECTED,
                             &MainNotebook::OnShowSessionRequested, this);
  EventNotifier::Get()->Bind(wxEVT_SESSION_SIDE_DIR_CHANGED,
                             &MainNotebook::OnSideDirChanged, this);
  EventNotifier::Get()->Bind(wxEVT_FILETREE_ACTIVATED,
                             &MainNotebook::OnFileTreeActivated, this);
  EventNotifier::Get()->Bind(wxEVT_GITVIEW_SHOW_DIFF, &MainNotebook::OnShowDiff,
                             this);
  EventNotifier::Get()->Bind(wxEVT_GITVIEW_SHOW_TEXT,
                             &MainNotebook::OnShowGitText, this);
  EventNotifier::Get()->Bind(wxEVT_APP_PREFS_CHANGED,
                             &MainNotebook::OnAppPrefsSaved, this);
  EventNotifier::Get()->Bind(wxEVT_APP_TAB_HEIGHT, &MainNotebook::OnTabHeight,
                             this);
  EventNotifier::Get()->Bind(wxEVT_FILE_MODIFIED_CHANGED,
                             &MainNotebook::OnFileModifiedChanged, this);
  EventNotifier::Get()->Bind(wxEVT_FILE_PATH_CHANGED,
                             &MainNotebook::OnFilePathChanged, this);
  Bind(wxEVT_GOTOANYTHING_CHANGED, &MainNotebook::OnGotoChanged, this);
  Bind(wxEVT_GOTOANYTHING_CLOSED, &MainNotebook::OnGotoClosed, this);
  Bind(wxEVT_PAGE_SWITCHER_DONE, &MainNotebook::OnPageSwitcherDone, this);
  Bind(wxEVT_SESSION_EXITED, &MainNotebook::OnSessionExited, this);
  Bind(wxEVT_SESSION_CLOSE_REQUESTED, &MainNotebook::OnSessionCloseRequested,
       this);
  Bind(wxEVT_SESSION_PROGRAM, &MainNotebook::OnSessionProgram, this);
  Bind(wxEVT_SESSION_CWD, &MainNotebook::OnSessionCwd, this);
  Bind(wxEVT_SESSION_CHANGED, &MainNotebook::OnSessionChanged, this);
  Bind(wxEVT_SESSION_SUMMARY_READY, &MainNotebook::OnSessionSummaryReady, this);
  Bind(wxEVT_IDLE, &MainNotebook::OnIdleEvent, this);
  // The save events of a FilePage come on the EventNotifier: the notebook does
  // its part (activity indicator, closing after a save).
  EventNotifier::Get()->Bind(wxEVT_FILE_SAVE_STARTED,
                             &MainNotebook::OnFileSaveStarted, this);
  EventNotifier::Get()->Bind(wxEVT_FILE_SAVE_DONE,
                             &MainNotebook::OnFileSaveDone, this);

  // Behind the book: the blurred desktop shows where the tab bar has no tab.
  if (glass) {
    SetGlassBackground(this);
  }
}

MainNotebook::~MainNotebook() {
  m_alive->store(false); // For the threads that end a tmux session
  EventNotifier::Get()->Unbind(wxEVT_THEME_APPLIED,
                               &MainNotebook::OnThemeApplied, this);
  EventNotifier::Get()->Unbind(wxEVT_APP_CLOSING, &MainNotebook::OnAppClosing,
                               this);
  EventNotifier::Get()->Unbind(wxEVT_ACTIVITYVIEW_SESSION_SELECTED,
                               &MainNotebook::OnShowSessionRequested, this);
  EventNotifier::Get()->Unbind(wxEVT_SESSION_SIDE_DIR_CHANGED,
                               &MainNotebook::OnSideDirChanged, this);
  EventNotifier::Get()->Unbind(wxEVT_FILETREE_ACTIVATED,
                               &MainNotebook::OnFileTreeActivated, this);
  EventNotifier::Get()->Unbind(wxEVT_GITVIEW_SHOW_DIFF,
                               &MainNotebook::OnShowDiff, this);
  EventNotifier::Get()->Unbind(wxEVT_GITVIEW_SHOW_TEXT,
                               &MainNotebook::OnShowGitText, this);
  EventNotifier::Get()->Unbind(wxEVT_APP_PREFS_CHANGED,
                               &MainNotebook::OnAppPrefsSaved, this);
  EventNotifier::Get()->Unbind(wxEVT_APP_TAB_HEIGHT, &MainNotebook::OnTabHeight,
                               this);
  EventNotifier::Get()->Unbind(wxEVT_FILE_MODIFIED_CHANGED,
                               &MainNotebook::OnFileModifiedChanged, this);
  EventNotifier::Get()->Unbind(wxEVT_FILE_PATH_CHANGED,
                               &MainNotebook::OnFilePathChanged, this);
  Unbind(wxEVT_SESSION_EXITED, &MainNotebook::OnSessionExited, this);
  Unbind(wxEVT_SESSION_CLOSE_REQUESTED, &MainNotebook::OnSessionCloseRequested,
         this);
  Unbind(wxEVT_SESSION_PROGRAM, &MainNotebook::OnSessionProgram, this);
  Unbind(wxEVT_SESSION_CWD, &MainNotebook::OnSessionCwd, this);
  Unbind(wxEVT_SESSION_CHANGED, &MainNotebook::OnSessionChanged, this);
  Unbind(wxEVT_SESSION_SUMMARY_READY, &MainNotebook::OnSessionSummaryReady,
         this);
  Unbind(wxEVT_IDLE, &MainNotebook::OnIdleEvent, this);
  EventNotifier::Get()->Unbind(wxEVT_FILE_SAVE_STARTED,
                               &MainNotebook::OnFileSaveStarted, this);
  EventNotifier::Get()->Unbind(wxEVT_FILE_SAVE_DONE,
                               &MainNotebook::OnFileSaveDone, this);
}

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

void MainNotebook::OnPageChanged(wxBookCtrlEvent &event) {
  const int index = event.GetSelection();
  if (index == wxNOT_FOUND) {
    return;
  }

  // A click on a tab, or the focus that went into a page: the book shows it
  // already, so it is only told.
  PageShown(GetCurrentPage(), /*updateRecent=*/true);
  FocusPage(GetCurrentPage());
}

void MainNotebook::OnHostPageShown(wxCommandEvent &event) {
  // The user chose a tab of the inner notebook of a host.
  // The first page of a host is reported when it is added, before the host is a
  // tab of the book: that one is not a page of the notebook yet.
  auto *page = dynamic_cast<wxWindow *>(event.GetEventObject());
  if (page == nullptr || !IsPage(page)) {
    return;
  }
  PageShown(page, /*updateRecent=*/true);
  FocusPage(page);
}

void MainNotebook::FocusPage(wxWindow *page) {
  if (auto *session = dynamic_cast<SessionPage *>(page)) {
    session->CallAfter(&SessionPage::SetFocus);
  } else if (auto *file = dynamic_cast<FilePage *>(page)) {
    file->CallAfter(&FilePage::FocusEditor);
  }
}

void MainNotebook::OnChildFocus(wxChildFocusEvent &event) {
  wxUnusedVar(event);
}

void MainNotebook::OnTabContextMenu(GlyphBookEvent &event) {
  const int index = event.GetSelection();
  if (index == wxNOT_FOUND ||
      static_cast<size_t>(index) >= m_book->GetPageCount()) {
    return;
  }
  ShowPageMenu(GetPageAtTab(static_cast<size_t>(index)), m_book);
}

void MainNotebook::OnBarContextMenu(GlyphBookEvent &event) {
  wxUnusedVar(event);
  ShowBackgroundMenu(m_book);
}

void MainNotebook::OnPageClose(GlyphBookEvent &event) {
  // The page is removed by CloseFile() / CloseSession(), not by the book.
  event.Veto();
  const int index = event.GetSelection();
  if (index == wxNOT_FOUND) {
    return;
  }
  wxWindow *page = GetPageAtTab(static_cast<size_t>(index));
  if (auto *file = dynamic_cast<FilePage *>(page)) {
    CloseFile(file);
  } else if (auto *session = dynamic_cast<SessionPage *>(page)) {
    const wxString group = session->GetSession().groupName;
    const wxString name = session->GetSession().name;
    // Deferred: leave the handler of the tab first (a dialog may be shown).
    CallAfter(&MainNotebook::CloseOrArchiveSession, group, name);
  }
}

void MainNotebook::StopTmux(const Session &session) {
  const std::optional<tmux::Target> target =
      session.GetTmuxTarget(AppManager::Get().Adapters(),
                            AppManager::Get().GetPrefs().terminalLoginShell);
  if (!target) {
    return;
  }
  const Account account = target->account;
  // The tmux session of the session, and that of the terminal in its bottom
  // pane (a session of its own, on the server of the terminals).
  std::vector<std::pair<tmux::Server, wxString>> doomed{
      {target->server, session.tmuxName}};
  if (session.terminalPane) {
    doomed.emplace_back(tmux::Server::kTerminal, session.GetTerminalTmuxName());
  }
  // The names stay taken until the kill is done: a session made now with the
  // same names (UniqueTmuxName()) would attach to the one that is ending, or be
  // ended by this kill.
  for (const auto &[server, name] : doomed) {
    m_stoppingTmux.insert(name);
  }
  // The file of the first message of its agent (Session::promptFile): the
  // agent ends with the kill, so nobody reads it any more. Deleted after the
  // kill (the page that goes leaves it to tmux); Kennel waits for it at exit.
  const PromptFile promptFile = session.promptFile;
  if (promptFile.IsSet()) {
    PromptFileRemover::Get().BeginJob();
  }
  // Blocks (ssh, wsl.exe): a thread of its own, nothing of the UI is used.
  std::thread([this, alive = m_alive, account, doomed, promptFile] {
    for (const auto &[server, name] : doomed) {
      if (const Status st = TmuxClient::KillSession(account, server, name);
          !st.ok()) {
        KLOG_WARN() << "Could not end the tmux session " << name << ": "
                    << st.message();
      }
    }
    if (promptFile.IsSet()) {
      PromptFileRemover::Get().Remove(promptFile);
      PromptFileRemover::Get().EndJob();
    }
    CallAfterIfAlive(alive, [this, doomed] {
      for (const auto &[server, name] : doomed) {
        m_stoppingTmux.erase(name);
      }
    });
  }).detach();
}

void MainNotebook::CloseOrArchiveSession(const wxString &groupName,
                                         const wxString &sessionName) {
  auto *page = FindSession(groupName, sessionName);
  CHECK_NOT_NULL_RETURN(page);
  // The question comes first: a Cancel keeps the session and its files. The
  // files are asked about by what follows (they are asked once, Cancel stops).
  CloseAction action = CloseAction::Close;
  if (page->CanArchive() && !ChooseCloseAction(sessionName, &action)) {
    return;
  }
  if (action == CloseAction::Archive) {
    ArchiveSession(groupName, sessionName);
  } else {
    StopAndCloseSession(groupName, sessionName);
  }
}

void MainNotebook::StopAndCloseSession(const wxString &groupName,
                                       const wxString &sessionName) {
  auto *page = FindSession(groupName, sessionName);
  if (page == nullptr || !CloseFilesOf(page->GetHost())) {
    return; // Before anything is stopped: the user may say Cancel
  }
  if (auto *current = FindSession(groupName, sessionName)) {
    StopTmux(current->GetSession()); // Close = stop, Archive keeps it
  }
  CloseSession(groupName, sessionName);
}

bool MainNotebook::ChooseCloseAction(const wxString &sessionName,
                                     CloseAction *action) {
  *action = AppManager::Get().GetPrefs().sessionCloseAction;
  return *action != CloseAction::Ask || AskCloseAction(sessionName, action);
}

bool MainNotebook::AskCloseAction(const wxString &sessionName,
                                  CloseAction *action) {
  bool remember = false;
  const int answer = ShowArchiveQuestion(sessionName, &remember);
  if (answer == wxID_CANCEL) {
    return false;
  }
  *action = answer == wxID_YES ? CloseAction::Archive : CloseAction::Close;
  if (remember) {
    SaveCloseAction(*action);
  }
  return true;
}

int MainNotebook::ShowArchiveQuestion(const wxString &sessionName,
                                      bool *remember) {
  wxRichMessageDialog dlg(
      this,
      wxString::Format(_("Archive '%s' instead of closing it?"), sessionName),
      "Kennel", wxYES_NO | wxCANCEL | wxYES_DEFAULT | wxICON_QUESTION);
  dlg.SetExtendedMessage(
      _("An archived session can be restored later (File -> Archived "
        "Sessions...)."));
  dlg.SetYesNoCancelLabels(_("Archive"), _("Close"), _("Cancel"));
  dlg.ShowCheckBox(_("Do not ask again"));
  const int answer = dlg.ShowModal();
  *remember = dlg.IsCheckBoxChecked();
  return answer;
}

void MainNotebook::SaveCloseAction(CloseAction action) {
  AppManager::Get().GetPrefs().sessionCloseAction = action;
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not save the close action: " << st.message();
  }
}

void MainNotebook::SendPageEvent(
    wxEventType type, const SessionRef &ref, const Account &account,
    const SessionRef &oldRef, PageActivity activity, const wxString &workingDir,
    PageType pageType, const wxString &path, const wxString &oldFilePath,
    FilePageUID editorUID) {
  SessionPageEvent event(type, GetId());
  event.SetEventObject(this);
  event.SetRef(ref);
  event.SetOldRef(oldRef);
  event.SetAccount(account);
  event.SetActivity(activity);
  event.SetWorkingDir(workingDir);
  event.SetPageType(pageType);
  event.SetPath(path);
  event.SetOldFilePath(oldFilePath);
  event.SetEditorUID(editorUID);
  EventNotifier::Get()->ProcessEvent(event);
}

void MainNotebook::SendFilePageEvent(wxEventType type, const FilePage *page,
                                     const wxString &oldPath) {
  // A file has no session: no reference.
  SendPageEvent(type, SessionRef{}, page->GetAccount(), {}, PageActivity::None,
                page->GetDirectory(), PageType::kFile, page->GetAccountPath(),
                oldPath, page->GetEditorUID());
}

void MainNotebook::OnShowSessionRequested(SessionPageEvent &event) {
  // The user chose a session in the file explorer or the activity view: show
  // it.
  auto *page = FindPage(event.GetSessionRef());
  if (page != nullptr && page != GetCurrentPage()) {
    ShowPage(page);
  }
}

void MainNotebook::OnSideDirChanged(SessionPageEvent &event) {
  event.Skip();
  const SessionRef &ref = event.GetSessionRef();
  if (SessionPage *page = FindSession(ref.groupName, ref.name)) {
    page->GetSession().sideDir = event.GetAccount().GetRootDir();
    SyncWorkspaceSoon();
  }
}

void MainNotebook::OnFileTreeActivated(FileEvent &event) {
  if (event.IsDir()) {
    return; // The tree opens or closes the folder
  }
  if (event.NeedsDefaultApp()) {
    OpenWithDefaultApp(event);
    return;
  }
  FindOrOpenFile(event.GetAccount(), {event.GetPath(), event.GetLine(),
                                      event.GetColumn(), event.GetLength()});
}

void MainNotebook::OpenWithDefaultApp(const FileEvent &event) const {
  const wxString path = event.GetLocalPath();
  if (!::wxLaunchDefaultApplication(path)) {
    KLOG_WARN() << "Could not open " << path;
  }
}

FilePage *
MainNotebook::FindOrOpenFile(const Account &account, const FileLocation &where,
                             const std::vector<wxString> &searchDirs) {
  const bool remote = account.IsRemote();
  // The path of the page: a Windows path for a WSL file.
  const wxString path = remote || !account.IsWSL()
                            ? where.path
                            : wsl::ToWindowsPath(account.GetName(), where.path);
  const wxString key =
      remote ? account.GetFileKey(where.path) : wxFileName(path).GetFullPath();

  FilePage *page = FindFile(key);
  if (page == nullptr && remote && !where.path.StartsWith("/")) {
    // Where the host would find the file: the page of such a file is open.
    for (const wxString &dir : searchDirs) {
      if (!dir.StartsWith("/")) {
        continue; // `~` and `$HOME`: the home of the host is not known
      }
      const wxString candidate =
          dir.EndsWith("/") ? dir + where.path : dir + "/" + where.path;
      if ((page = FindFile(account.GetFileKey(candidate))) != nullptr) {
        break;
      }
    }
  }
  if (page == nullptr) {
    if (remote) {
      // Fetched on a worker thread: the page comes later, and the caret goes
      // to `where` when it does.
      // Without the start folder: the page is of the host, not of a view
      OpenRemoteFile(Account::Remote(account.GetName(), account.GetUser()),
                     where.path, searchDirs, where.line, where.column,
                     where.length, where.selectWord);
      return nullptr;
    }
    OpenLocalFile(path);
    page = FindFile(key);
  } else {
    // Open already: shown as it is, nothing is read again (Reload does that,
    // when the user asks).
    ShowPage(page);
  }
  if (page != nullptr && where.line > 0) {
    page->GotoLocation(where);
  }
  return page;
}

// A diff of the git view: a page with the text, read-only, that is not kept in
// the session. The same diff again replaces the text of its page.
void MainNotebook::OnShowDiff(FileEvent &event) {
  ShowReadOnlyText(event, event.GetInt() != 0 ? ".staged.diff" : ".diff");
}

// The log or the blame of the git view: GetInt() is 0 for the log, 1 for the
// blame.
void MainNotebook::OnShowGitText(FileEvent &event) {
  ShowReadOnlyText(event, event.GetInt() == 0 ? ".log" : ".blame");
}

void MainNotebook::ShowReadOnlyText(const FileEvent &event,
                                    const wxString &suffix) {
  if (!EnsureCanOpenFile()) {
    return;
  }
  Account remote;
  const wxString path = GetReadOnlyPath(event, suffix, &remote);
  wxWindowUpdateLocker locker{this};
  FilePage *page = FindFile(remote.GetFileKey(path));
  if (page != nullptr) {
    page->LoadText(event.GetString());
  } else {
    page = MakeReadOnlyPage(path, remote, event.GetString());
  }
  if (page != nullptr) {
    ShowPage(page);
  }
}

FilePage *MainNotebook::MakeReadOnlyPage(const wxString &path,
                                         const Account &remote,
                                         const wxString &text) {
  // A diff or a text of git belongs to the session that the user is in.
  SessionHost *host = GetActiveHost();
  if (host == nullptr) {
    return nullptr;
  }
  auto *page =
      new FilePage(host->GetPageParent(), path, GetFileTheme(), remote);
  page->LoadText(text);
  AddFilePage(host, page);
  return page;
}

wxString MainNotebook::GetReadOnlyPath(const FileEvent &event,
                                       const wxString &suffix,
                                       Account *remote) const {
  const Account &account = event.GetAccount();
  wxString path = event.GetPath();
  if (account.IsRemote()) {
    // Without the start folder: the page is of the host, not of a view
    *remote = Account::Remote(account.GetName(), account.GetUser());
  } else {
    if (account.IsWSL()) {
      path = wsl::ToWindowsPath(account.GetName(), path);
    }
    path = wxFileName(path).GetFullPath();
  }
  // The extension is what makes the editor use the diff language.
  return path + suffix;
}

// ---------------------------------------------------------------------------
// Pages
// ---------------------------------------------------------------------------

void MainNotebook::AddTab(wxWindow *page) {
  const wxString title = GetTabTitleFrom(page);
  m_book->AddPage(GetTabWindowFrom(page), title, /*select=*/false);
  if (const int index = FindTabIndex(page); index != wxNOT_FOUND) {
    m_book->SetPageBitmap(index, IconOf(page));
    // A fixed width tab can cut the title; the tooltip shows all of it.
    m_book->SetPageToolTip(index, title);
  }
  if (SessionHost *host = SessionHost::FindHostFrom(page)) {
    host->SetSessionIcon(IconOf(page));
  }
  GroupPage(page);
}

void MainNotebook::GroupPage(wxWindow *page) {
  if (!AppManager::Get().GetPrefs().groupTabs) {
    return;
  }
  const auto ref = RefOf(page);
  const int index = FindTabIndex(page);
  if (!ref || index == wxNOT_FOUND) {
    return;
  }
  const int group = FindGroupId(ref->groupName);
  if (group != wxNOT_FOUND) {
    m_book->AddPageToGroup(static_cast<size_t>(index), group);
    return;
  }
  m_book->AddPageToNewGroup(static_cast<size_t>(index), ref->groupName,
                            GetFreeGroupColour());
}

int MainNotebook::FindGroupId(const wxString &groupName) const {
  for (const int group : m_book->GetGroups()) {
    if (m_book->GetGroupName(group) == groupName) {
      return group;
    }
  }
  return wxNOT_FOUND;
}

wxColour MainNotebook::GetFreeGroupColour() const {
  std::vector<wxColour> used; // One entry for each group of the book
  for (const int group : m_book->GetGroups()) {
    used.push_back(m_book->GetGroupColour(group));
  }
  const auto &colours = GlyphBook::GetGroupColours();
  return std::min_element(
             colours.begin(), colours.end(),
             [&used](const GlyphBook::GroupColour &a,
                     const GlyphBook::GroupColour &b) {
               return std::count(used.begin(), used.end(), a.colour) <
                      std::count(used.begin(), used.end(), b.colour);
             })
      ->colour;
}

void MainNotebook::ApplyTabGrouping() {
  const bool wanted = AppManager::Get().GetPrefs().groupTabs;
  const std::vector<int> groups = m_book->GetGroups();
  if (wanted == !groups.empty()) {
    return; // As it is (and the groups keep their state)
  }
  if (wanted) {
    for (size_t i = 0; i < m_book->GetPageCount(); ++i) {
      GroupPage(GetPageAtTab(i));
    }
  } else {
    for (const int group : groups) {
      m_book->Ungroup(group);
    }
  }
}

void MainNotebook::DeleteTab(wxWindow *page) {
  if (auto *file = dynamic_cast<FilePage *>(page)) {
    if (SessionHost *host = file->GetHost()) {
      host->RemoveFile(file);
    }
    return;
  }
  if (const int index = FindTabIndex(page); index != wxNOT_FOUND) {
    m_book->DeletePage(index); // destroys the window of the tab, and the page
  }
}

void MainNotebook::DeleteAllTabs() { m_book->DeleteAllPages(); }

// The sessions and the files: a file is a page of its host, not a tab of the
// book.
size_t MainNotebook::GetPageCount() const {
  return GetSessions().size() + GetFiles().size();
}

wxWindow *MainNotebook::GetCurrentPage() const {
  // The page that shows in the host that shows: the session or one of its
  // files.
  if (auto *host = dynamic_cast<SessionHost *>(m_book->GetCurrentPage())) {
    return host->IsClosing() ? nullptr : host->GetCurrentPage();
  }
  return m_book->GetCurrentPage();
}

SessionHost *MainNotebook::GetHostFrom(const wxWindow *page) const {
  if (const auto *session = dynamic_cast<const SessionPage *>(page)) {
    return session->GetHost();
  }
  if (const auto *file = dynamic_cast<const FilePage *>(page)) {
    return file->GetHost();
  }
  return nullptr;
}

wxWindow *MainNotebook::GetTabWindowFrom(wxWindow *page) const {
  // A session and its files are in a host, which is the page of the book.
  SessionHost *host = GetHostFrom(page);
  return host != nullptr ? host : page;
}

wxWindow *MainNotebook::GetPageFromTabWindow(wxWindow *window) const {
  if (const auto *host = dynamic_cast<SessionHost *>(window)) {
    return host->GetSessionPage();
  }
  return window;
}

int MainNotebook::FindTabIndex(const wxWindow *page) const {
  const SessionHost *host = GetHostFrom(page);
  return m_book->FindPage(host != nullptr ? host : page);
}

SessionHost *MainNotebook::GetActiveHost() const {
  const std::vector<SessionHost *> hosts = GetSessionHosts();
  const auto current =
      std::find(hosts.begin(), hosts.end(), m_book->GetCurrentPage());
  if (current != hosts.end()) {
    return *current;
  }
  return hosts.empty() ? nullptr : hosts.front();
}

SessionHost *MainNotebook::FindOwnerHost(const Account &account,
                                         const wxString &path) const {
  SessionHost *best = nullptr;
  size_t bestLength = 0;
  for (SessionHost *host : GetSessionHosts()) {
    if (!host->OwnsFile(account, path)) {
      continue;
    }
    const size_t length =
        host->GetSessionPage()->GetAccount().GetRootDir().size();
    if (best == nullptr || length > bestLength) {
      best = host;
      bestLength = length;
    }
  }
  return best;
}

SessionHost *MainNotebook::GetOwnerOrActiveHost(const Account &account,
                                                const wxString &path) const {
  SessionHost *owner = FindOwnerHost(account, path);
  return owner != nullptr ? owner : GetActiveHost();
}

wxWindow *MainNotebook::GetPageAtTab(size_t index) const {
  return GetPageFromTabWindow(m_book->GetPage(index));
}

std::vector<SessionHost *> MainNotebook::GetSessionHosts() const {
  std::vector<SessionHost *> hosts;
  for (size_t i = 0; i < m_book->GetPageCount(); ++i) {
    auto *host = dynamic_cast<SessionHost *>(m_book->GetPage(i));
    if (host != nullptr && !host->IsClosing()) { // A closing one is gone
      hosts.push_back(host);
    }
  }
  return hosts;
}

void MainNotebook::ToggleGroupTabs() {
  auto &prefs = AppManager::Get().GetPrefs();
  prefs.groupTabs = !prefs.groupTabs;
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not save the tab groups option: " << st.message();
  }
  // The pages follow the preferences.
  EventNotifier::Get()->AddPendingEvent(
      wxCommandEvent(wxEVT_APP_PREFS_CHANGED));
}

void MainNotebook::SelectTab(wxWindow *page) {
  if (const int index = FindTabIndex(page); index != wxNOT_FOUND) {
    m_book->ChangeSelection(index); // sends no event
  }
  if (SessionHost *host = GetHostFrom(page)) {
    host->SelectPage(page); // The tab of the page, in its host
  }
}

void MainNotebook::SetTabTitle(wxWindow *page, const wxString &title) {
  if (const int index = FindTabIndex(page); index != wxNOT_FOUND) {
    m_book->SetPageText(index, title);
    m_book->SetPageToolTip(index, title);
  }
}

void MainNotebook::SetStatusIcon(SessionPage *page,
                                 const wxBitmapBundle &status) {
  const wxBitmapBundle icon = status.IsOk()
                                  ? TabIcon(status, false, page->GetTabBadge())
                                  : IconOf(page);
  if (const int index = FindTabIndex(page); index != wxNOT_FOUND) {
    m_book->SetPageBitmap(index, icon);
  }
  if (SessionHost *host = SessionHost::FindHostFrom(page)) {
    host->SetSessionIcon(icon);
  }
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------

std::vector<SessionPage *> MainNotebook::GetSessions() const {
  std::vector<SessionPage *> sessions;
  for (SessionHost *host : GetSessionHosts()) {
    if (SessionPage *session = host->GetSessionPage()) { // A host may have none
      sessions.push_back(session);
    }
  }
  return sessions;
}

std::vector<SessionPage *>
MainNotebook::GetSessions(const wxString &group) const {
  std::vector<SessionPage *> sessions;
  for (auto *session : GetSessions()) {
    if (session->GetSession().groupName == group) {
      sessions.push_back(session);
    }
  }
  return sessions;
}

std::vector<FilePage *> MainNotebook::GetFiles() const {
  std::vector<FilePage *> files;
  for (SessionHost *host : GetSessionHosts()) {
    const std::vector<FilePage *> hosted = host->GetFiles();
    files.insert(files.end(), hosted.begin(), hosted.end());
  }
  return files;
}

SessionPage *MainNotebook::FindSession(const wxString &group,
                                       const wxString &name) const {
  for (auto *session : GetSessions(group)) {
    if (session->GetSession().name == name) {
      return session;
    }
  }
  return nullptr;
}

SessionPage *MainNotebook::FindSessionByName(const wxString &name) const {
  for (auto *session : GetSessions()) {
    if (session->GetSession().name == name) {
      return session;
    }
  }
  return nullptr;
}

FilePage *MainNotebook::FindFile(const wxString &key) const {
  for (auto *file : GetFiles()) {
    if (file->GetKey() == key) {
      return file;
    }
  }
  return nullptr;
}

wxWindow *MainNotebook::FindPage(const SessionRef &ref) const {
  if (ref.groupName == kFilesGroupName) {
    return FindFile(ref.name);
  }
  return FindSession(ref.groupName, ref.name);
}

std::optional<SessionRef> MainNotebook::RefOf(wxWindow *page) {
  if (auto *session = dynamic_cast<SessionPage *>(page)) {
    return SessionRef{session->GetSession().groupName,
                      session->GetSession().name};
  }
  if (auto *file = dynamic_cast<FilePage *>(page)) {
    return SessionRef{kFilesGroupName, file->GetKey()};
  }
  return std::nullopt;
}

wxArrayString MainNotebook::GetGroupNames() const {
  wxArrayString names;
  names.Add(kDefaultGroupName);
  for (auto *session : GetSessions()) {
    const wxString &group = session->GetSession().groupName;
    if (IsSessionGroupName(group) && names.Index(group) == wxNOT_FOUND) {
      names.Add(group);
    }
  }
  return names;
}

wxWindow *
MainNotebook::GetFallbackPage(std::span<wxWindow *const> closing) const {
  // One file that closes gives way to the page used before in its own session;
  // anything else (sessions, or no other page in that session) to the page
  // used before at all.
  const SessionHost *host =
      closing.size() == 1 && dynamic_cast<const FilePage *>(closing.front())
          ? GetHostFrom(closing.front())
          : nullptr;
  if (wxWindow *sibling = FindRecentPage(closing, host)) {
    return sibling;
  }
  return FindRecentPage(closing, nullptr);
}

wxWindow *MainNotebook::FindRecentPage(std::span<wxWindow *const> closing,
                                       const SessionHost *host) const {
  for (const SessionRef &ref : GetPagesByRecency(std::nullopt)) {
    wxWindow *page = FindPage(ref);
    if (page == nullptr) {
      continue; // A stale entry
    }
    const bool inHost = host == nullptr || GetHostFrom(page) == host;
    if (inHost &&
        std::find(closing.begin(), closing.end(), page) == closing.end()) {
      return page;
    }
  }
  return nullptr;
}

PageSwitcherItem MainNotebook::DescribePage(wxWindow *page) const {
  PageSwitcherItem item;
  if (auto *session = dynamic_cast<SessionPage *>(page)) {
    if (const int index = FindTabIndex(page); index != wxNOT_FOUND) {
      item.label = m_book->GetPageText(index);
      item.icon = m_book->GetPageBitmap(index);
    }
    item.dir = session->GetCurrentDir();
    item.group = session->GetSession().groupName;
  } else if (auto *file = dynamic_cast<FilePage *>(page)) {
    item.label = file->GetTabLabel();
    item.icon = file->GetTabIcon();
    item.dir = file->GetFolder();
    // The tab of the top bar that holds the file: its session.
    if (const int index = FindTabIndex(page); index != wxNOT_FOUND) {
      item.group = m_book->GetPageText(index);
    }
  }
  return item;
}

std::vector<SessionRef>
MainNotebook::GetPagesByRecency(const std::optional<SessionRef> &first) const {
  std::vector<SessionRef> remaining = GetTabOrder();
  std::vector<SessionRef> ordered;
  auto take = [&](const SessionRef &ref) {
    auto it = std::find(remaining.begin(), remaining.end(), ref);
    if (it != remaining.end()) {
      ordered.push_back(std::move(*it));
      remaining.erase(it);
    }
  };

  if (first) {
    take(*first);
  }
  for (const auto &ref : m_recent) {
    take(ref);
  }
  ordered.insert(ordered.end(), std::make_move_iterator(remaining.begin()),
                 std::make_move_iterator(remaining.end()));
  return ordered;
}

void MainNotebook::TouchRecent(const SessionRef &ref) {
  if (!m_recent.empty() && m_recent.front() == ref) {
    return;
  }
  // Drop the closed pages while at it, so the list cannot grow forever.
  std::erase_if(m_recent, [&](const SessionRef &r) {
    return r == ref || FindPage(r) == nullptr;
  });
  m_recent.insert(m_recent.begin(), ref);
  SyncWorkspaceSoon();
}

void MainNotebook::RenameRecent(const SessionRef &from, const SessionRef &to) {
  SendPageEvent(wxEVT_PAGE_RENAMED, to, Account::LocalHost(), from);
  std::replace(m_recent.begin(), m_recent.end(), from, to);
  // The group of the page may be another one now.
  GroupPage(FindPage(to));
}

void MainNotebook::SyncWorkspaceSoon() {
  if (m_syncPending) {
    return;
  }
  m_syncPending = true;
  CallAfter([this] {
    m_syncPending = false;
    SyncWorkspaceToDisk();
  });
}

void MainNotebook::SyncWorkspaceToDisk() {
  Workspace ws;
  ws.version = 1;
  FillWorkspaceSessions(ws);
  FillWorkspaceFiles(ws);
  FillWorkspaceTabOrder(ws);
  FillWorkspaceRecent(ws);
  ws.archived = m_archived;

  if (Status st = m_workspaceStore->Save(ws); !st.ok()) {
    KLOG_WARN() << "Could not persist workspace.json: " << st.message();
  }
}

void MainNotebook::FillWorkspaceSessions(Workspace &ws) const {
  for (auto *page : GetSessions()) {
    Session session = page->GetSession();
    KeepCurrentDir(*page, &session);
    ws.sessions.push_back(std::move(session));
  }
}

void MainNotebook::KeepCurrentDir(const SessionPage &page,
                                  Session *session) const {
  if (!session->plainTerminal || !session->remoteHost.empty()) {
    return;
  }
  // Where the user is now, if it is a folder of this machine (a shell in
  // WSL, for one, reports a path that is not). Not for a terminal on a
  // remote host: until it has logged in, the folder the local shell
  // reports is a local one, and the folder of the session is the one on
  // the host. So the saved folder stays the one the terminal was made in:
  // it only matters when the tmux session is gone at the restore (a live
  // one keeps its own folder), and the terminal then starts there again.
  const wxString dir = page.GetCurrentDir();
  if (!dir.empty() && wxDirExists(dir)) {
    session->workingDir = dir;
  }
}

void MainNotebook::FillWorkspaceFiles(Workspace &ws) const {
  for (SessionHost *host : GetSessionHosts()) {
    const auto owner = RefOf(host->GetSessionPage());
    if (!owner) {
      continue;
    }
    const auto files = GetSessionFiles(*host, *owner);
    ws.files.insert(ws.files.end(), files.begin(), files.end());
  }
  // The remote files that are still coming back from the last run.
  ws.files.insert(ws.files.end(), m_restoringFiles.begin(),
                  m_restoringFiles.end());
  SortFilesByLastRun(&ws.files);
}

std::vector<SessionFile>
MainNotebook::GetSessionFiles(const SessionHost &host,
                              const SessionRef &owner) const {
  std::vector<SessionFile> files;
  for (const FilePage *file : host.GetFiles()) {
    if (file->IsTransient() || file->IsUntitled()) {
      continue; // Not a file (yet)
    }
    const Account &remote = file->GetRemoteAccount();
    files.push_back(SessionFile{file->GetPath(), remote.GetName(),
                                remote.GetUser(), owner});
  }
  return files;
}

void MainNotebook::SortFilesByLastRun(std::vector<SessionFile> *files) const {
  // In the order of the last run (new files last): the remote files come back
  // in the order the fetches finish.
  std::map<wxString, size_t> rank; // The key of a file -> its saved place
  for (const SessionFile &file : AppManager::Get().InitialWorkspace().files) {
    rank.emplace(KeyOfFile(file), rank.size());
  }
  const auto rankOf = [&rank](const SessionFile &file) {
    const auto it = rank.find(KeyOfFile(file));
    return it == rank.end() ? rank.size() : it->second;
  };
  std::stable_sort(files->begin(), files->end(),
                   [&rankOf](const SessionFile &a, const SessionFile &b) {
                     return rankOf(a) < rankOf(b);
                   });
}

std::vector<SessionRef> MainNotebook::GetTabOrder() const {
  // A session, then its files, as they are in its host.
  std::vector<SessionRef> order;
  for (SessionHost *host : GetSessionHosts()) {
    for (wxWindow *page : host->GetPages()) {
      if (const auto ref = RefOf(page)) {
        order.push_back(*ref);
      }
    }
  }
  return order;
}

bool MainNotebook::IsRestoringRef(const SessionRef &ref) const {
  return std::any_of(m_restoringFiles.begin(), m_restoringFiles.end(),
                     [&](const SessionFile &file) {
                       return ref.groupName == kFilesGroupName &&
                              ref.name == KeyOfFile(file);
                     });
}

void MainNotebook::FillWorkspaceTabOrder(Workspace &ws) const {
  const std::vector<SessionRef> current = GetTabOrder();
  ws.tabOrder = m_restoringFiles.empty() ? current : MergeTabOrder(current);
}

std::vector<SessionRef>
MainNotebook::MergeTabOrder(const std::vector<SessionRef> &current) const {
  // A remote file that is still coming back keeps the place it had.
  std::vector<SessionRef> order;
  const auto isCurrent = [&current](const SessionRef &ref) {
    return std::find(current.begin(), current.end(), ref) != current.end();
  };
  for (const SessionRef &ref : AppManager::Get().InitialWorkspace().tabOrder) {
    if (IsRestoringRef(ref) || isCurrent(ref)) {
      order.push_back(ref);
    }
  }
  for (const SessionRef &ref : current) {
    if (std::find(order.begin(), order.end(), ref) == order.end()) {
      order.push_back(ref);
    }
  }
  return order;
}

void MainNotebook::FillWorkspaceRecent(Workspace &ws) const {
  for (const SessionRef &ref : GetPagesByRecency(std::nullopt)) {
    auto *page = FindPage(ref);
    auto *session = dynamic_cast<SessionPage *>(page);
    if (session && session->GetSession().IsPersistent()) {
      ws.recentSessions.push_back(ref);
    } else if (auto *file = dynamic_cast<FilePage *>(page);
               file != nullptr && !file->IsUntitled()) {
      ws.recentSessions.push_back(ref);
    }
  }
}

// ---------------------------------------------------------------------------
// Showing pages
// ---------------------------------------------------------------------------

void MainNotebook::ShowPage(wxWindow *page, bool updateRecent) {
  // A page that is not (yet or any more) in the notebook is not ours to show.
  if (!IsPage(page)) {
    return;
  }
  SelectTab(page); // sends no event
  PageShown(page, updateRecent);
  FocusPage(page);
}

bool MainNotebook::IsPage(wxWindow *page) const {
  const auto ref = RefOf(page);
  return ref && FindPage(*ref) == page;
}

void MainNotebook::PageShown(wxWindow *page, bool updateRecent) {
  // The tab is showing: that is what this is told, it does not select it.
  const auto ref = RefOf(page);
  if (!ref || !IsPage(page)) {
    return;
  }

  if (auto *session = dynamic_cast<SessionPage *>(page)) {
    // The user sees the page now: the check mark goes away.
    if (session->GetProgramActivity() == SessionPage::ProgramActivity::Done) {
      session->AcknowledgeDone();
      ApplyPageIcon(session);
    }
    SendPageEvent(wxEVT_SESSION_PAGE_SHOWN, *ref);
    session->ApplyTitle();
    session->PublishStatus();
  } else if (auto *file = dynamic_cast<FilePage *>(page)) {
    // The views that follow the page ask the manager what shows (the session
    // and the file).
    SendFilePageEvent(wxEVT_SESSION_PAGE_SHOWN, file);

    wxTheApp->GetTopWindow()->SetLabel(file->GetPath());
    GetMainFrame()->ClearSessionStatus();
    file->PublishStatus();
  }

  if (updateRecent) {
    TouchRecent(*ref);
  }
}

void MainNotebook::SelectFallbackPage() { ShowPage(GetFallbackPage()); }

void MainNotebook::SwitchPage(bool forward) {
  if (m_switcher) {
    m_switcher->Advance(forward);
    return;
  }
  const std::vector<SessionRef> ordered = GetSwitcherPages();
  if (ordered.size() <= 1) {
    return;
  }
  // With Ctrl already released (e.g. picked from the menu) there is nothing to
  // hold on to, so skip the popup.
  if (wxGetMouseState().RawControlDown()) {
    ShowSwitcher(ordered, forward);
    return;
  }
  ShowPage(FindPage(ordered[forward ? 1 : ordered.size() - 1]));
}

std::vector<SessionRef> MainNotebook::GetSwitcherPages() const {
  std::vector<SessionRef> pages = GetPagesByRecency(GetActivePageRef());
  if (AppManager::Get().GetPrefs().switcherAllSessions) {
    return pages;
  }
  // The files of the current session, and every session.
  const SessionHost *current = GetActiveHost();
  std::erase_if(pages, [this, current](const SessionRef &ref) {
    const auto *file = dynamic_cast<const FilePage *>(FindPage(ref));
    return file != nullptr && file->GetHost() != current;
  });
  return pages;
}

void MainNotebook::ShowSwitcher(const std::vector<SessionRef> &pages,
                                bool forward) {
  std::vector<PageSwitcherItem> items;
  for (const SessionRef &ref : pages) {
    items.push_back(DescribePage(FindPage(ref)));
  }
  // Modeless on purpose: a modal loop left the app lagging after closing.
  m_switcherPages = pages;
  m_switcher =
      new PageSwitcherDlg(wxGetTopLevelParent(this), this, items, forward);
}

void MainNotebook::OnPageSwitcherDone(wxCommandEvent &event) {
  const int chosen = event.GetInt();
  auto pages = std::move(m_switcherPages);
  m_switcherPages.clear();
  // The popup destroys itself.
  m_switcher = nullptr;
  if (chosen < 0 || chosen >= static_cast<int>(pages.size())) {
    return;
  }
  ShowPage(FindPage(pages[chosen]));
}

// ---------------------------------------------------------------------------
// Adding / removing pages
// ---------------------------------------------------------------------------

SessionPage *MainNotebook::AddSession(SessionPage *page) {
  const Session &session = page->GetSession();
  if (FindSession(session.groupName, session.name) != nullptr) {
    KLOG_WARN() << "A session named '" << session.name
                << "' already exists in group '" << session.groupName << "'";
    return nullptr;
  }
  AddTab(page);
  const SessionRef ref{session.groupName, session.name};
  // A terminal too: the side bar shows the files of the folder it is in.
  // The folder the user chose for the side bar (and the last run saved) wins
  // over the folder of the session. A folder of this machine that is gone does
  // not.
  Account account = page->GetAccount();
  if (!session.plainTerminal && !session.sideDir.empty() &&
      (!account.IsLocalHost() || ::wxDirExists(session.sideDir))) {
    account.SetRootDir(session.sideDir);
  }
  SendPageEvent(wxEVT_PAGE_ADDED, ref, account, {}, PageActivity::None,
                page->GetAccount().GetRootDir(), page->GetPageType());
  return page;
}

StatusOr<std::optional<AgentDef>>
MainNotebook::GetAgentDefFrom(const Session &session) const {
  if (!IsSessionGroupName(session.groupName) || session.agentName.empty()) {
    return std::optional<AgentDef>{}; // A terminal, a job: no agent
  }
  const AgentDef *found =
      AppManager::Get().Adapters().FindAgent(session.agentName);
  if (found == nullptr) {
    return Status::Error(
        wxString::Format("No such agent: %s", session.agentName));
  }
  return std::optional<AgentDef>{*found};
}

SessionPage *MainNotebook::AddSessionPage(const Session &session, bool resume) {
  const auto agent = GetAgentDefFrom(session);
  if (!agent.ok()) {
    KLOG_ERROR() << agent.status().message();
    return nullptr;
  }
  // The tab of the top bar is the host; the page is a page of its notebook.
  auto *host = new SessionHost(GetPageParent());
  auto *page = new SessionPage(host->GetPageParent(), *agent, session, resume);
  if (page->Status() == SessionStatus::Starting) { // It did not start
    wxDELETE(host);
    return nullptr;
  }
  host->AddSessionPage(page);
  if (AddSession(page) == nullptr) {
    wxDELETE(host);
    return nullptr;
  }
  return page;
}

void MainNotebook::AddFilePage(SessionHost *host, FilePage *page,
                               bool atStartup) {
  if (atStartup) {
    host->InsertFile(page, GetRestoredTabIndex(*host, page));
  } else {
    host->AddFile(page);
  }
  SendFilePageEvent(wxEVT_PAGE_ADDED, page);
  SyncWorkspaceSoon();
}

void MainNotebook::RemovePage(wxWindow *page) {
  const bool wasActive = (GetCurrentPage() == page);

  if (auto *session = dynamic_cast<SessionPage *>(page)) {
    SendSessionRemoved(session);
  } else if (auto *file = dynamic_cast<FilePage *>(page)) {
    SendFilePageEvent(wxEVT_PAGE_REMOVED, file);
  }
  ShowFallbackBeforeRemoving(page, wasActive);
  const auto *session = dynamic_cast<SessionPage *>(page);
  if (SessionHost *host = session ? session->GetHost() : nullptr) {
    // The other page is showing already: the tab goes away later, without a
    // flicker. The host is out of every query from now on.
    host->MarkClosing();
    CallAfter(&MainNotebook::DeleteClosingHosts);
    return;
  }
  DeleteTab(page); // destroys the page window
}

void MainNotebook::ShowFallbackBeforeRemoving(wxWindow *page, bool wasActive) {
  // The page used before this one is shown first. Left to the book, it would
  // select the next tab, and that tab would count as the one used last.
  wxWindow *fallback = wasActive ? GetFallbackPage({&page, 1}) : nullptr;
  if (fallback != nullptr) {
    ShowPage(fallback);
  } else if (wasActive) {
    // The status bar showed this page and no other page takes over.
    GetMainFrame()->ClearSessionStatus();
  }
}

void MainNotebook::DeleteClosingHosts() {
  // Found in the book, not carried by the job: Close All may have destroyed
  // them meanwhile, and then there is nothing to do.
  for (size_t i = m_book->GetPageCount(); i > 0; --i) {
    const auto *host = dynamic_cast<SessionHost *>(m_book->GetPage(i - 1));
    if (host != nullptr && host->IsClosing()) {
      m_book->DeletePage(i - 1); // destroys the host, and its session page
    }
  }
}

void MainNotebook::SendSessionRemoved(SessionPage *page) {
  const Account account = page->GetAccount();
  SendPageEvent(
      wxEVT_PAGE_REMOVED,
      SessionRef{page->GetSession().groupName, page->GetSession().name},
      account, {}, PageActivity::None, account.GetRootDir(),
      page->GetPageType());
}

// ---------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------

void MainNotebook::OnFileSaveStarted(FileEvent &e) {
  auto *page = FindFile(e.GetKey());
  const wxString name = page ? page->GetDisplayName() : e.GetPath();
  GetMainFrame()->SetActivityText(wxString::Format(_("Saving %s"), name));
  GetMainFrame()->StartActivityIndicator();
}

void MainNotebook::OnFileModifiedChanged(FileEvent &e) {
  e.Skip();
  // The event is pending: the page may be gone. Compare the pointer only.
  for (auto *file : GetFiles()) {
    if (file == e.GetEventObject()) {
      if (SessionHost *host = file->GetHost()) {
        host->UpdateFileTab(file);
      }
      return;
    }
  }
}

void MainNotebook::OnFileSaveDone(FileEvent &e) {
  GetMainFrame()->StopActivityIndicator();
  GetMainFrame()->ClearActivityText();

  const wxString key = e.GetKey();
  if (m_closeAfterSave.erase(key) > 0 && e.GetStatusCode().ok()) {
    // Deferred: the page may still be in FileSaved() (its error dialog runs the
    // event loop), and it is about to be destroyed.
    CallAfter(&MainNotebook::CloseFileByKey, key);
  }
}

void MainNotebook::OpenRemoteFile(const Account &remoteHost,
                                  const wxString &clickedPath,
                                  const std::vector<wxString> &searchDirs,
                                  int line, int column, int length,
                                  bool selectWord) {
  const FileLocation where{clickedPath, line, column, length, selectWord};
  if (!EnsureCanOpenFile() || // No session: no fetch, a file is in a session
      !BeginRemoteFetch(remoteHost, clickedPath, where)) {
    return;
  }
  KLOG_DEBUG() << "Opening remote file: " << clickedPath;
  // The worker gets copies of the data it needs and never touches the UI. It
  // hands its result back by value through CallAfter(), which runs
  // OnRemoteFileRead() on the UI thread.
  std::thread([this, remoteHost, clickedPath, searchDirs]() {
    CallAfter(&MainNotebook::OnRemoteFileRead,
              ReadRemoteFile(remoteHost, clickedPath, searchDirs));
  }).detach();
}

bool MainNotebook::BeginRemoteFetch(const Account &remoteHost,
                                    const wxString &clickedPath,
                                    const FileLocation &where) {
  const wxString key = remoteHost.GetFileKey(clickedPath);
  if (where.line > 0) {
    m_gotoAfterFetch[key] = where;
  }
  if (m_fetchingRemote.insert(key).second) {
    return true;
  }
  // A previous click, or the restore of the file, is still downloading: the
  // file is shown when it arrives, as the user asked for it now. It stays in
  // m_restoringFiles until the result is in.
  if (IsRestoringFile(key)) {
    m_selectWhenRestored.insert(key);
  }
  m_ignoreRemote.erase(key);
  return false;
}

RemoteReadResult
MainNotebook::ReadRemoteFile(const Account &remoteHost,
                             const wxString &clickedPath,
                             const std::vector<wxString> &searchDirs) const {
  // On the worker thread: nothing of the UI is used.
  auto read = SftpClient::ReadFile(remoteHost.GetName(), remoteHost.GetUser(),
                                   clickedPath, searchDirs);
  RemoteReadResult result;
  result.remoteHost = remoteHost;
  result.clickedPath = clickedPath;
  result.ok = read.ok();
  if (read.ok()) {
    result.path = read.value().path;
    result.content = std::move(read.value().content);
  } else {
    result.error = read.status().message();
  }
  return result;
}

bool MainNotebook::ReloadRemoteFile(const Account &remoteHost,
                                    const wxString &path) {
  const wxString key = remoteHost.GetFileKey(path);
  if (m_fetchingRemote.count(key) != 0) {
    return false; // Already being fetched.
  }
  m_reloadingRemote.insert(key);
  OpenRemoteFile(remoteHost, path, {});
  return true;
}

void MainNotebook::CancelReload(const wxString &key) {
  if (FilePage *page = FindFile(key)) {
    page->CancelReload();
  }
}

bool MainNotebook::IsRestoringFile(const wxString &key) const {
  return std::any_of(
      m_restoringFiles.begin(), m_restoringFiles.end(),
      [&key](const SessionFile &file) { return KeyOfFile(file) == key; });
}

std::optional<SessionFile>
MainNotebook::TakeRestoringFile(const wxString &key) {
  const auto it = std::find_if(
      m_restoringFiles.begin(), m_restoringFiles.end(),
      [&key](const SessionFile &file) { return KeyOfFile(file) == key; });
  if (it == m_restoringFiles.end()) {
    return std::nullopt;
  }
  const SessionFile taken = *it;
  m_restoringFiles.erase(it);
  return taken;
}

void MainNotebook::OnRemoteFileRead(const RemoteReadResult &result) {
  const wxString fetchKey = result.remoteHost.GetFileKey(result.clickedPath);
  m_fetchingRemote.erase(fetchKey);
  std::optional<FileLocation> target;
  if (auto node = m_gotoAfterFetch.extract(fetchKey)) {
    target = std::move(node.mapped());
  }
  const bool reload = m_reloadingRemote.erase(fetchKey) != 0;
  if (m_ignoreRemote.erase(fetchKey) != 0) {
    return; // The workspace was cleared since
  }
  // A restore that the user asked for in the meantime is a plain open.
  const bool wanted = m_selectWhenRestored.erase(fetchKey) != 0;
  const auto taken = TakeRestoringFile(fetchKey);
  const bool restoring = taken.has_value() && !wanted;

  if (!result.ok) {
    KLOG_WARN() << "Remote open failed for '" << result.clickedPath
                << "': " << result.error;
    if (taken) {
      SyncWorkspaceSoon(); // The file is not back: drop it from the workspace
    }
    if (reload) {
      CancelReload(fetchKey);
    }
    if (!restoring) {
      ::wxMessageBox(result.error, "Kennel", wxICON_WARNING | wxOK, this);
    }
    return;
  }

  const wxString &path = result.path;
  if (result.content.find('\0') != std::string::npos) {
    if (taken) {
      SyncWorkspaceSoon();
    }
    if (reload) {
      CancelReload(fetchKey);
    }
    if (restoring) {
      KLOG_WARN() << path << " is a binary file; not restored";
    } else {
      ::wxMessageBox(wxString::Format(_("%s is a binary file."), path),
                     "Kennel", wxICON_INFORMATION | wxOK, this);
    }
    return;
  }

  // Only a file that decodes as UTF-8 is editable: re-encoding anything else
  // on save would corrupt it, so show that read-only.
  bool editable = true;
  wxString text = wxString::FromUTF8(result.content);
  if (text.empty() && !result.content.empty()) {
    text = wxString::From8BitData(result.content.data(), result.content.size());
    editable = false;
  }
  ShowRemoteFile(result.remoteHost, path, text, editable, reload, restoring,
                 taken);
  if (target) {
    if (auto *page = FindFile(result.remoteHost.GetFileKey(path))) {
      page->GotoLocation(*target);
    }
  }
}

void MainNotebook::OpenLocalFile(const wxString &path) {
  const wxString key = wxFileName(path).GetFullPath();
  if (auto *existing = FindFile(key)) {
    ShowPage(existing);
    return;
  }
  SessionHost *host = EnsureCanOpenFile() ? GetHostToOpen(key, {}) : nullptr;
  FilePage *page = host ? MakeLocalFilePage(*host, key, false) : nullptr;
  if (page == nullptr) {
    return;
  }
  AddFilePage(host, page);
  ShowPage(page);
}

FilePage *MainNotebook::MakeLocalFilePage(SessionHost &host,
                                          const wxString &key, bool restoring) {
  wxWindowUpdateLocker locker{this};
  auto *page = new FilePage(host.GetPageParent(), key, GetFileTheme());
  if (page->LoadLocal()) {
    return page;
  }
  page->Destroy();
  if (restoring) {
    KLOG_WARN() << "Could not restore " << key;
  } else {
    wxMessageBox(wxString::Format(_("Could not open %s"), key), "Kennel",
                 wxOK | wxICON_ERROR, this);
  }
  return nullptr;
}

SessionHost *MainNotebook::GetHostToOpen(const wxString &path,
                                         const Account &remote) const {
  // The session that fits the file best, or else the one that the user is in.
  const FileOrigin origin(path, remote);
  SessionHost *host =
      GetOwnerOrActiveHost(origin.GetAccount(), origin.GetAccountPath());
  if (host == nullptr) {
    KLOG_WARN() << "No session to open " << path << " in";
  }
  return host;
}

wxTerminalTheme MainNotebook::GetFileTheme() const {
  return ThemeManager::Get().ActiveTheme().value_or(wxTerminalTheme{});
}

bool MainNotebook::CanOpenFile() const { return !GetSessionHosts().empty(); }

bool MainNotebook::EnsureCanOpenFile() const {
  if (CanOpenFile()) {
    return true;
  }
  GetMainFrame()->SetActivityText(
      _("Start a session first: a file is a page of a session"));
  return false;
}

void MainNotebook::NewFile() {
  // "Untitled", "Untitled 2"...: the name is the key of the page.
  wxString name = _("Untitled");
  for (int number = 2; FindFile(name) != nullptr; ++number) {
    name = wxString::Format(_("Untitled %d"), number);
  }
  // An empty file belongs to the session that the user is in.
  SessionHost *host = GetActiveHost();
  if (host == nullptr) {
    EnsureCanOpenFile();
    return;
  }
  wxWindowUpdateLocker locker{this};
  auto *page = new FilePage(host->GetPageParent(), name, GetFileTheme());
  page->LoadUntitled();
  AddFilePage(host, page);
  ShowPage(page);
}

void MainNotebook::OnFilePathChanged(FileEvent &e) {
  e.Skip();
  // The event is pending: the page may be gone. Compare the pointer only.
  for (auto *file : GetFiles()) {
    if (file == e.GetEventObject()) {
      if (SessionHost *host = file->GetHost()) {
        host->UpdateFileTab(file);
      }
      // The others that keep the pages (the language servers) learn the new
      // path, and the old one.
      SendFilePageEvent(wxEVT_PAGE_RENAMED, file, e.GetOldPath());
      SyncWorkspaceSoon();
      return;
    }
  }
}

void MainNotebook::ApplyTabOrder() {
  // Without the groups, so that a tab can be moved anywhere. They are made
  // again at the end, from the first tab to the last.
  for (const int group : m_book->GetGroups()) {
    m_book->Ungroup(group);
  }
  size_t place = 0;
  for (const SessionRef &ref : AppManager::Get().InitialWorkspace().tabOrder) {
    if (const int index = FindSessionTabIndex(ref); index != wxNOT_FOUND) {
      m_book->GetTabBar()->Move(static_cast<size_t>(index), place++);
    }
  }
  for (size_t i = 0; i < m_book->GetPageCount(); ++i) {
    GroupPage(GetPageAtTab(i));
  }
}

int MainNotebook::FindSessionTabIndex(const SessionRef &ref) const {
  // The files are in their hosts: the order of the top bar is the sessions'.
  const wxWindow *page = FindPage(ref);
  return dynamic_cast<const SessionPage *>(page) != nullptr ? FindTabIndex(page)
                                                            : wxNOT_FOUND;
}

void MainNotebook::OpenFileAt(const FileLocation &where) {
  OpenLocalFile(where.path);
  if (where.line <= 0) {
    return;
  }
  if (auto *page = FindFile(wxFileName(where.path).GetFullPath())) {
    page->GotoLocation(where);
  }
}

void MainNotebook::ShowRemoteFile(const Account &remoteHost,
                                  const wxString &path, const wxString &text,
                                  bool editable, bool reload, bool restoring,
                                  const std::optional<SessionFile> &pending) {
  wxWindowUpdateLocker locker{this};
  if (auto *open = FindFile(remoteHost.GetFileKey(path))) {
    RefreshRemotePage(open, text, editable, reload, restoring);
    return;
  }
  // A file that comes back goes to its session, also when the user asked for
  // it in the meantime. Another one goes to the best fit.
  SessionHost *host = pending ? FindHostByRef(pending->owner) : nullptr;
  if (host == nullptr && !restoring) {
    host = GetHostToOpen(path, remoteHost);
  }
  if (host == nullptr) { // The session went while the file was fetched
    return;
  }
  const bool atStartup = restoring && pending->atStartup;
  FilePage *page =
      MakeRemoteFilePage(*host, path, remoteHost, text, editable, atStartup);
  if (!restoring) {
    ShowPage(page);
  }
}

FilePage *MainNotebook::MakeRemoteFilePage(SessionHost &host,
                                           const wxString &path,
                                           const Account &remoteHost,
                                           const wxString &text, bool editable,
                                           bool atStartup) {
  auto *page =
      new FilePage(host.GetPageParent(), path, GetFileTheme(), remoteHost);
  page->LoadRemote(text, editable);
  AddFilePage(&host, page, atStartup);
  return page;
}

void MainNotebook::RefreshRemotePage(FilePage *page, const wxString &text,
                                     bool editable, bool reload,
                                     bool restoring) {
  // The remote copy may have changed, but only a reload (the user agreed)
  // replaces unsaved edits.
  if (reload || !page->IsModified()) {
    page->LoadRemote(text, editable);
  }
  if (!reload && !restoring) {
    ShowPage(page);
  }
}

void MainNotebook::CloseFile(FilePage *page) {
  CHECK_NOT_NULL_RETURN(page);
  if (page->IsSaving()) {
    return; // Let the upload finish first; closing now would lose the result.
  }
  if (page->IsModified() && page->CanSave()) {
    // Save is the default answer.
    wxMessageDialog dialog(
        this,
        wxString::Format(_("Save changes to %s?"), page->GetDisplayName()),
        "Kennel", wxYES_NO | wxCANCEL | wxYES_DEFAULT | wxICON_QUESTION);
    dialog.SetYesNoCancelLabels(_("Save"), _("Discard"), _("Cancel"));
    const int answer = dialog.ShowModal();
    if (answer == wxID_CANCEL) {
      return;
    }
    if (answer == wxID_YES) {
      if (page->IsRemote()) {
        // Uploads in the background; OnFileSaveDone closes it once it has
        // gone through.
        if (page->SaveAsync()) {
          m_closeAfterSave.insert(page->GetKey());
        }
        return;
      }
      if (!page->Save()) {
        return;
      }
    }
  }

  m_closeAfterSave.erase(page->GetKey());
  RemovePage(page);
  SyncWorkspaceSoon();
}

void MainNotebook::CloseEditorByUID(FilePageUID uid) {
  for (FilePage *page : GetFiles()) {
    if (page->GetEditorUID() == uid) {
      CloseFile(page);
      return;
    }
  }
}

void MainNotebook::CloseFileByKey(const wxString &key) {
  if (auto *page = FindFile(key)) {
    CloseFile(page);
  }
}

void MainNotebook::OnAppClosing(wxCloseEvent &event) {
  event.Skip(); // The other listeners have their own questions
  // Only the files with changes. The others stay open, and so in the session
  // that is saved for the next run.
  std::vector<wxString> keys;
  for (auto *page : GetFiles()) {
    if (page->IsModified()) {
      keys.push_back(page->GetKey());
    }
  }
  if (!event.CanVeto()) {
    // The system ends the session: nobody can be asked.
    if (!keys.empty()) {
      KLOG_WARN() << keys.size()
                  << " file(s) with changes are closed without a question";
    }
    return;
  }
  for (const wxString &key : keys) {
    FilePage *page = FindFile(key);
    if (page == nullptr) {
      continue;
    }
    ShowPage(page); // The user sees the file that the question is about
    CloseFile(page);
    // Still open: Cancel, an upload that is not done, or a save that failed.
    if (FindFile(key) != nullptr) {
      event.Veto();
      if (page->IsSaving()) {
        wxMessageBox(wxString::Format(_("%s is being saved. Close the "
                                        "application again when it is done."),
                                      page->GetDisplayName()),
                     "Kennel", wxOK | wxICON_INFORMATION, this);
      }
      return;
    }
  }
  // The pages are gone, but the sync that RemovePage() asks for would come
  // after the window is destroyed: write the workspace now.
  SyncWorkspaceToDisk();
}

void MainNotebook::CloseSessionFiles(SessionUID session, FilePageUID kept) {
  const bool fileWasShowing = GetActiveFilePage() != nullptr;
  CloseFiles(GetFileKeysToClose(session, kept));
  if (FilePage *page = FindFileByUID(kept); page && fileWasShowing) {
    ShowPage(page);
  }
}

std::vector<wxString> MainNotebook::GetFileKeysToClose(SessionUID session,
                                                       FilePageUID kept) const {
  std::vector<wxString> keys;
  for (const FilePage *file : GetFiles()) {
    const ISession *owner = file->GetSession();
    if (owner != nullptr && owner->GetSessionUID() == session &&
        file->GetEditorUID() != kept) {
      keys.push_back(file->GetKey());
    }
  }
  return keys;
}

FilePage *MainNotebook::FindFileByUID(FilePageUID uid) const {
  for (FilePage *page : GetFiles()) {
    if (page->GetEditorUID() == uid) {
      return page;
    }
  }
  return nullptr;
}

void MainNotebook::CloseFiles(const std::vector<wxString> &keys) {
  // Each file that closes shows another page: the views that follow the page
  // that is showing are told to wait for the end.
  wxCommandEvent started(wxEVT_CLOSE_ALL_FILES_STARTED, GetId());
  started.SetEventObject(this);
  EventNotifier::Get()->ProcessEvent(started);
  for (const wxString &key : keys) {
    CloseFileByKey(key);
  }
  wxCommandEvent ended(wxEVT_CLOSE_ALL_FILES_ENDED, GetId());
  ended.SetEventObject(this);
  EventNotifier::Get()->ProcessEvent(ended);
  // A file that did not close (the user kept a modified one) can be the page
  // that is showing: the views waited meanwhile, so they follow it now.
  if (const auto *file = dynamic_cast<const FilePage *>(GetCurrentPage())) {
    SendFilePageEvent(wxEVT_SESSION_PAGE_SHOWN, file);
  }
}

// ---------------------------------------------------------------------------
// Launching sessions
// ---------------------------------------------------------------------------

void MainNotebook::SetTabPosition(wxDirection direction) {
  auto &prefs = AppManager::Get().GetPrefs();
  if (prefs.tabPosition == direction) {
    return;
  }
  prefs.tabPosition = direction;
  m_book->SetTabPosition(direction);
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not save the tab position: " << st.message();
  }
}

void MainNotebook::SetTabHeight(TabHeight height) {
  auto &prefs = AppManager::Get().GetPrefs();
  if (prefs.tabHeight == height) {
    return;
  }
  prefs.tabHeight = height;
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not save the tab height: " << st.message();
  }
  // The tab bars show it (this one too: it listens like the side bar).
  wxCommandEvent event(wxEVT_APP_TAB_HEIGHT);
  event.SetInt(static_cast<int>(height));
  EventNotifier::Get()->ProcessEvent(event);
}

std::optional<wxString> MainNotebook::AskLoginShell() {
  // The default shell, unless the machine has several: then the user picks one
  // (the shell chosen last time, or else the default one, is selected). An
  // empty string is the default shell; no value is a cancelled choice.
  auto &prefs = AppManager::Get().GetPrefs();
  const auto &shells = ::FindShells().shells;
  if (shells.size() <= 1) {
    return wxString{};
  }

  wxArrayString names;
  wxString selectedName;
  // The one chosen last time, as long as it is still there; otherwise the
  // default shell.
  const bool lastIsThere =
      std::any_of(shells.begin(), shells.end(), [&prefs](const auto &shell) {
        return shell.second == prefs.lastTerminalShell;
      });
  const wxString &preferred =
      lastIsThere ? prefs.lastTerminalShell : prefs.terminalLoginShell;
  for (const auto &[name, command] : shells) {
    if (command == preferred) {
      selectedName = name;
    }
    names.push_back(name);
  }

  const wxString chosen =
      ::wxGetSingleChoice(_("Choose a Login Shell:"), "Kennel", names,
                          names.Index(selectedName), this);
  if (chosen.empty()) {
    return std::nullopt;
  }

  wxString command;
  for (const auto &shell : shells) {
    if (shell.first == chosen) {
      command = shell.second;
      break;
    }
  }
  // Offered first next time.
  if (prefs.lastTerminalShell != command) {
    prefs.lastTerminalShell = command;
    if (::Status st = AppManager::Get().SavePrefs(); !st.ok()) {
      KLOG_WARN() << "Could not save the terminal shell: " << st.message();
    }
  }
  return command;
}

void MainNotebook::StartTerminal() {
  // The shell first: nothing is made if the user cancels.
  const std::optional<wxString> shell = AskLoginShell();
  if (!shell) {
    return;
  }
  // Restored terminals keep their names: skip the ones that are taken.
  static int terminalId{0};
  wxString name;
  do {
    name = wxString::Format(_("Terminal %d"), ++terminalId);
  } while (IsNameExist(name, kTerminalsGroupName));
  const auto &prefs = AppManager::Get().GetPrefs();
  NewSessionRequest request{
      .name = name,
      .agentName = _("Terminals"), // Fake name
      .workingDir = prefs.terminalHomeDir,
      .groupName = kTerminalsGroupName,
      .plainTerminal = true,
      .loginShell = *shell,
  };
  LaunchSession(request);
}

void MainNotebook::RunJob(const JobDef &job, bool selectAfterLaunch) {
  int &sequence = m_jobRunCounters[job.name];
  wxString candidate;
  do {
    candidate = wxString::Format("%s #%d", job.name, ++sequence);
  } while (IsNameExist(candidate, _("Jobs")));

  NewSessionRequest request{
      .name = candidate,
      .groupName = _("Jobs"),
      .jobName = job.name,
  };

  const wxString trigger = selectAfterLaunch ? "manual" : "scheduled";
  const wxString typeStr = JobTypeToString(job.type);
  const wxString typeLabel =
      job.type == JobType::kPrompt ? "Prompt" : "Command";

  if (job.type == JobType::kPrompt) {
    const AgentDef *agent =
        AppManager::Get().Adapters().FindAgent(job.agentName);
    if (agent == nullptr) {
      KLOG_WARN() << "Job '" << job.name << "': agent '" << job.agentName
                  << "' no longer exists; skipping run";
      AppendJobLogEntry(JobLogEntry{
          .event = "failed",
          .job = job.name,
          .type = typeStr,
          .trigger = trigger,
          .reason = wxString::Format("agent '%s' not found", job.agentName),
          .message =
              wxString::Format("Job '%s' failed to start: agent '%s' not found",
                               job.name, job.agentName),
      });
      return;
    }
    request.agentName = job.agentName;
    request.jobCommands =
        BuildJobCommandLine(*agent, wxEmptyString, job.prompt);
  } else {
    request.jobCommands = {job.command};
  }

  if (!job.keepTerminalOpen) {
    request.jobCommands.push_back("exit");
  }

  AppendJobLogEntry(JobLogEntry{
      .event = "start",
      .job = job.name,
      .type = typeStr,
      .trigger = trigger,
      .session = candidate,
      .message = wxString::Format("Job '%s' started (%s, %s)", job.name,
                                  typeLabel, trigger),
  });

  LaunchSession(request, selectAfterLaunch);
}

void MainNotebook::StartAgent(const wxString &agentName,
                              const wxString &groupName) {
  StartAgentDialog dlg(this);
  if (!agentName.empty()) {
    dlg.SetSelectedClientName(agentName);
  }

  wxString selectedGroupName{groupName};
  if (selectedGroupName.empty()) {
    selectedGroupName = GetSelectedGroupName();
  }

  if (!selectedGroupName.empty()) {
    dlg.SetSelectedGroup(selectedGroupName);
  }

  if (dlg.ShowModal() != wxID_OK) {
    return;
  }
  if (LaunchSession(dlg.GetRequest())) {
    RememberWorkingDir(dlg.GetCustomWorkingDir());
  }
}

// Keeps a folder the user chose for the Start Agent dialog (the last 10).
void MainNotebook::RememberWorkingDir(const wxString &dir) {
  if (dir.empty()) {
    return;
  }
  PushRecent(AppManager::Get().GetPrefs().recentWorkingDirs, dir);
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not persist recent working dirs: " << st.message();
  }
}

wxString MainNotebook::UniqueTmuxName(const wxString &base) const {
  // Two sessions can end up with the same name (the groups "a b" and "a-b"): a
  // second one would attach to the tmux session of the first. The sessions that
  // are archived keep their tmux session too.
  // The name of the terminal in the bottom pane of a session
  // (Session::GetTerminalTmuxName()) is taken too: it is "<name>-terminal".
  auto isTaken = [this](const wxString &name) {
    if (m_stoppingTmux.count(name) != 0) {
      return true; // Being ended: see StopTmux()
    }
    const auto holds = [&name](const Session &session) {
      return session.tmuxName == name || session.GetTerminalTmuxName() == name;
    };
    for (const SessionPage *page : GetSessions()) {
      if (holds(page->GetSession())) {
        return true;
      }
    }
    for (const ArchivedSession &archived : m_archived) {
      if (holds(archived.session)) {
        return true;
      }
    }
    return false;
  };
  // A name is also in use when its own terminal name would be taken.
  const auto inUse = [&isTaken](const wxString &name) {
    return isTaken(name) || isTaken(name + "-terminal");
  };
  wxString name = base;
  for (int n = 2; inUse(name); ++n) {
    name = wxString::Format("%s-%d", base, n);
  }
  return name;
}

bool MainNotebook::LaunchSession(const NewSessionRequest &req,
                                 bool selectAfterLaunch) {
  if (req.name.empty()) {
    wxMessageBox("Session name must not be empty", "Launch failed",
                 wxOK | wxICON_ERROR, this);
    return false;
  }
  if (IsNameExist(req.name, req.groupName)) {
    wxMessageBox(
        wxString::Format("A session named '%s' already exists in group '%s'",
                         req.name, req.groupName),
        "Launch failed", wxOK | wxICON_ERROR, this);
    return false;
  }

  Session session;
  session.name = req.name;
  session.agentName = req.agentName;
  session.workingDir = req.workingDir;
  session.groupName = req.groupName;
  session.plainTerminal = req.plainTerminal;
  session.loginShell = req.loginShell;
  session.remoteHost = req.remoteHost;
  session.remoteUser = req.remoteUser;
  session.jobCommands = req.jobCommands;
  session.jobName = req.jobName;
  session.terminalPane = req.terminalPane;
  session.terminalPaneShown = req.terminalPaneShown;
  session.initialPrompt = req.initialPrompt;
  session.promptFile = req.promptFile;
  // A restored session attaches to the tmux session it had (it is kept, and the
  // name is reserved by the entry that is being restored). A new session runs
  // in tmux unless the user turned it off: the name is made once and kept. A
  // job run is one-shot and Kennel owns its whole life: no tmux. (The machine
  // that has no tmux is handled by the page, which can ask it.)
  if (!req.tmuxName.empty()) {
    session.tmuxName = req.tmuxName;
  } else if (req.jobCommands.empty() &&
             req.runInTmux.value_or(AppManager::Get().GetPrefs().tmuxEnabled)) {
    session.tmuxName =
        UniqueTmuxName(tmux::SessionNameFor(session.groupName, session.name));
  }

  auto *page = AddSessionPage(session, req.resume);
  if (page == nullptr) {
    KLOG_INFO() << "Session creation failed";
    return false;
  }

  if (selectAfterLaunch) {
    ShowPage(page);
  }

  SyncWorkspaceToDisk();

  return true;
}

void MainNotebook::RestoreSessions() {
  wxWindowUpdateLocker locker{this};
  const auto &initial = AppManager::Get().InitialWorkspace();
  if (initial.sessions.empty() && initial.files.empty()) {
    return;
  }
  PrepareTmuxMachines(initial.sessions);
  RestorePages(initial.sessions);
  RestoreFiles(initial.files, /*atStartup=*/true);
  ApplyTabOrder();
  ShowLastUsedPage(initial.recentSessions);
  // Anything that failed to restore into the UI (e.g. its agent no longer
  // exists) must not be written back: the UI is the only source of truth (but
  // for the remote files that are still coming back, see m_restoringFiles).
  SyncWorkspaceToDisk();
}

void MainNotebook::PrepareTmuxMachines(const std::vector<Session> &sessions) {
  // The machines that hold sessions in tmux, once each: they are prepared now,
  // on worker threads, all at the same time, before the first page is made (a
  // page asks for its machine too, and TmuxMachines asks each machine once, so
  // this only starts the probes earlier). A page starts its program
  // (StartProgram()) when its machine is ready; the others start at once.
  std::set<wxString> machines;
  for (const Session &s : sessions) {
    if (const auto target =
            s.GetTmuxTarget(AppManager::Get().Adapters(),
                            AppManager::Get().GetPrefs().terminalLoginShell);
        target && machines.insert(target->account.GetId()).second) {
      m_tmuxMachines->Prepare(target->account);
    }
  }
}

void MainNotebook::RestorePages(const std::vector<Session> &sessions) {
  int restored = 0;
  for (const Session &s : sessions) {
    if (auto *page = AddSessionPage(s, true)) {
      page->GetTerminal()->EnsureStarted();
      ++restored;
    }
  }
  KLOG_INFO() << "Restored " << restored << " session(s)";
}

void MainNotebook::RestoreFiles(const std::vector<SessionFile> &files,
                                bool atStartup) {
  // A file is a page of its session: when the session did not come back (its
  // agent is gone, say) the file is not restored (see RestoreFile()).
  // In the background: the page used last is shown after.
  for (SessionFile file : files) {
    file.atStartup = atStartup;
    RestoreFile(file);
  }
}

void MainNotebook::RestoreFile(const SessionFile &file) {
  const wxString key = KeyOfFile(file);
  if (FindFile(key) != nullptr || IsRestoringFile(key)) {
    return; // It is open, or on its way, in another session
  }
  SessionHost *host = FindHostByRef(file.owner);
  if (host == nullptr) {
    KLOG_WARN() << "The session of " << file.path << " is gone: not restored";
    return;
  }
  if (file.remoteHost.empty()) {
    RestoreLocalFile(*host, file.path, file.atStartup);
  } else {
    m_restoringFiles.push_back(file);
    OpenRemoteFile(Account::Remote(file.remoteHost, file.remoteUser), file.path,
                   {});
  }
}

void MainNotebook::RestoreLocalFile(SessionHost &host, const wxString &path,
                                    bool atStartup) {
  const wxString key = wxFileName(path).GetFullPath();
  if (FilePage *page = MakeLocalFilePage(host, key, /*restoring=*/true)) {
    AddFilePage(&host, page, atStartup);
  }
}

void MainNotebook::RestoreFilesOfArchived(const ArchivedSession &archived,
                                          const SessionRef &owner) {
  std::vector<SessionFile> files = archived.files;
  for (SessionFile &file : files) {
    file.owner = owner;
  }
  RestoreFiles(files, /*atStartup=*/false);
}

SessionHost *MainNotebook::FindHostByRef(const SessionRef &ref) const {
  const SessionPage *session = FindSession(ref.groupName, ref.name);
  return session != nullptr ? session->GetHost() : nullptr;
}

size_t MainNotebook::GetStartupTabRank(wxWindow *page) const {
  const auto &order = AppManager::Get().InitialWorkspace().tabOrder;
  const auto ref = RefOf(page);
  const auto it =
      ref ? std::find(order.begin(), order.end(), *ref) : order.end();
  return static_cast<size_t>(it - order.begin());
}

size_t MainNotebook::GetRestoredTabIndex(SessionHost &host,
                                         wxWindow *page) const {
  // The place that the page had in the last run, among the pages of its host.
  const size_t mine = GetStartupTabRank(page);
  const std::vector<wxWindow *> pages = host.GetPages();
  return static_cast<size_t>(
      std::count_if(pages.begin(), pages.end(), [&](wxWindow *other) {
        return GetStartupTabRank(other) <= mine;
      }));
}

void MainNotebook::ShowLastUsedPage(const std::vector<SessionRef> &recent) {
  // Brings back the recent order and shows the page used last.
  m_recent.clear();
  wxWindow *lastUsed = nullptr;
  for (const SessionRef &r : recent) {
    if (auto *page = FindPage(r)) {
      m_recent.push_back(r);
      lastUsed = lastUsed != nullptr ? lastUsed : page;
    }
  }
  if (lastUsed != nullptr) {
    ShowPage(lastUsed);
  } else {
    SelectFallbackPage();
  }
}

// ---------------------------------------------------------------------------
// Theme, font, prefs
// ---------------------------------------------------------------------------

void MainNotebook::ApplyFont(const wxFont &f) {
  auto &themeMgr = ThemeManager::Get();
  auto active = themeMgr.SetFont(f);
  if (!active) {
    return;
  }
  for (auto *page : GetSessions()) {
    page->ApplyTheme(*active);
    for (auto *terminal : page->GetTerminals()) {
      terminal->SendSizeEvent();
    }
  }
  for (auto *filePage : GetFiles()) {
    filePage->ApplyTheme(*active);
  }
  m_book->SendSizeEvent();
  KLOG_INFO() << "Applied terminal font '" << f.GetFaceName() << "' to "
              << static_cast<int>(SessionCount()) << " terminal(s)";
  SavePrefs();
}

void MainNotebook::ApplyOptimizedDrawing() {
  bool optimized = AppManager::Get().GetPrefs().terminalOptimizedDrawing;
  for (auto *page : GetSessions()) {
    for (auto *terminal : page->GetTerminals()) {
      terminal->EnableSafeDrawing(!optimized);
      terminal->Refresh();
    }
  }
}

void MainNotebook::ApplyPrefs() {
  const auto &prefs = AppManager::Get().GetPrefs();
  ApplyTabGrouping();
  ApplyTheme(prefs.terminalTheme);
  wxFont font;
  font.SetNativeFontInfo(prefs.terminalFontDesc);
  ApplyFont(font);
  ApplyOptimizedDrawing();
  ApplyFileTabLabels();

  // The theme of the application may have changed.
  ApplyToolBarStyles();

  for (auto *page : GetSessions()) {
    for (auto *terminal : page->GetTerminals()) {
      terminal->SetBufferSize(prefs.scrollbackLines);
    }
  }
}

void MainNotebook::ApplyFileTabLabels() {
  for (auto *file : GetFiles()) {
    if (SessionHost *host = file->GetHost()) {
      host->UpdateFileTab(file);
    }
  }
}

void MainNotebook::ApplyToolBarStyles() {
  for (auto *page : GetSessions()) {
    page->ApplyToolBarStyle();
  }
  for (auto *page : GetFiles()) {
    page->ApplyToolBarStyle();
  }
  // The file explorer follows.
  wxCommandEvent style(wxEVT_PAGES_TOOLBAR_STYLE, GetId());
  style.SetEventObject(this);
  ProcessWindowEvent(style);
}

void MainNotebook::OnThemeApplied(wxCommandEvent &event) {
  wxUnusedVar(event);
  auto theme = ThemeManager::Get().ActiveTheme().value_or(
      wxSystemSettings::GetAppearance().IsDark()
          ? wxTerminalTheme::MakeDarkTheme()
          : wxTerminalTheme::MakeLightTheme());
  const auto &prefs = AppManager::Get().GetPrefs();
  // The book makes the tab art from the theme: its bar is the button face, and
  // the book makes it again when the system colours change.
  m_book->SetBackgroundColour(theme.bg);
  m_book->SetTheme(
      theme, SettingsDlg::GetTabOutlineColourOf(theme, prefs.tabOutlineColour));

  auto flags = m_book->GetWindowStyleFlag();
  if (prefs.tabHasCloseButton) {
    flags |= wxAUI_NB_CLOSE_ON_ALL_TABS;
  } else {
    flags &= ~(wxAUI_NB_CLOSE_ON_ALL_TABS | wxAUI_NB_CLOSE_ON_ACTIVE_TAB);
  }
  m_book->SetWindowStyleFlag(flags);
  m_book->SetTabPosition(prefs.tabPosition);
  m_book->SetTabPaddingY(TabPaddingOf(prefs.tabHeight));
  m_book->Refresh();
}

void MainNotebook::OnTabHeight(wxCommandEvent &event) {
  event.Skip(); // The side bar shows it too
  m_book->SetTabPaddingY(TabPaddingOf(static_cast<TabHeight>(event.GetInt())));
  m_book->Refresh();
}

void MainNotebook::ApplyTheme(const wxString &themeName) {
  auto &themeMgr = ThemeManager::Get();
  auto active = themeMgr.SetTheme(themeName);
  if (!active) {
    return;
  }
  for (auto *page : GetSessions()) {
    page->ApplyTheme(*active);
    for (auto *terminal : page->GetTerminals()) {
      terminal->SendSizeEvent();
    }
  }
  for (auto *filePage : GetFiles()) {
    filePage->ApplyTheme(*active);
  }
  m_book->SendSizeEvent();
  SavePrefs();

  // The application looks like the terminal theme: light or dark with it.
  if (AppManager::Get().GetPrefs().appTheme == kAppThemeFollowTerminal) {
    ApplyAppTheme(kAppThemeFollowTerminal);
    ApplyToolBarStyles();
  }
}

void MainNotebook::SavePrefs() {
  auto &themeMgr = ThemeManager::Get();
  auto &prefs = AppManager::Get().GetPrefs();
  prefs.terminalTheme = themeMgr.CurrentThemeName();
  if (const auto theme = themeMgr.ActiveTheme(); theme && theme->font.IsOk()) {
    prefs.terminalFontDesc = theme->font.GetNativeFontInfoDesc();
  }

  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not persist UI prefs: " << st.message();
  }
}

// ---------------------------------------------------------------------------
// Queries
// ---------------------------------------------------------------------------
bool MainNotebook::IsEmpty() const { return GetPageCount() == 0; }

wxString MainNotebook::GetSelectedGroupName() const {
  // The group of the session that is showing (a file has none).
  auto *session = GetActiveSessionPage();
  return session ? session->GetSession().groupName : wxString{};
}

SessionPage *MainNotebook::GetActiveSessionPage() const {
  return dynamic_cast<SessionPage *>(GetCurrentPage());
}

FilePage *MainNotebook::GetActiveFilePage() const {
  return dynamic_cast<FilePage *>(GetCurrentPage());
}

std::optional<SessionRef> MainNotebook::GetActivePageRef() const {
  return RefOf(GetCurrentPage());
}

bool MainNotebook::IsNameExist(const wxString &name,
                               const wxString &groupName) const {
  return FindSession(groupName, name) != nullptr;
}

size_t MainNotebook::SessionCount() const { return GetSessions().size(); }

size_t MainNotebook::PageCount() const { return GetPageCount(); }

bool MainNotebook::CanRefreshCurrent() const {
  auto *page = GetActiveSessionPage();
  return page != nullptr && IsSessionGroupName(page->GetSession().groupName);
}

void MainNotebook::GotoLine() {
  FilePage *file = FindCommandFile();
  if (file == nullptr) {
    return;
  }
  if (!m_gotoBar->IsShown()) {
    // Not when it is open already (Ctrl+G in the box): the caret has followed
    // the text by now, and Escape must go back to where the user was.
    m_gotoFileKey = file->GetKey();
    m_gotoView = file->GetViewState();
    m_gotoBar->Show();
    Layout();
  }
  m_gotoBar->SetInitialText(":");
}

bool MainNotebook::CanGotoLine() const { return FindCommandFile() != nullptr; }

void MainNotebook::FindDefinition() {
  if (FilePage *file = FindCommandFile()) {
    file->FindDefinition();
  }
}

void MainNotebook::FindReferences() {
  if (FilePage *file = FindCommandFile()) {
    file->FindReferences();
  }
}

bool MainNotebook::CanFindReferences() const {
  return FindCommandFile() != nullptr;
}

bool MainNotebook::CanFindDefinition() const {
  return FindCommandFile() != nullptr;
}

void MainNotebook::ShowOutline() {
  if (FilePage *file = FindCommandFile()) {
    file->ShowOutline();
  }
}

bool MainNotebook::CanShowOutline() const {
  return FindCommandFile() != nullptr;
}

void MainNotebook::ShowWorkspaceSymbols() {
  IManager *manager = GetKennelManager();
  const ISession *session = manager ? manager->GetActiveSession() : nullptr;
  if (session == nullptr) {
    return;
  }
  // A copy: the dialog runs events, and the session may be closed meanwhile.
  const Account account = session->GetAccount();
  // Read before the dialog exists: it takes the focus.
  const wxString selected = manager->GetSelectedText().value_or(wxString{});
  WorkspaceSymbolDlg dlg(GetMainFrame(), session->GetSessionUID(), selected);
  if (dlg.ShowModal() == wxID_OK && dlg.GetChosen() != nullptr) {
    JumpToSymbol(account, *dlg.GetChosen());
  }
}

void MainNotebook::JumpToSymbol(const Account &account,
                                const LspWorkspaceSymbol &chosen) {
  // A jump: the user can come back to where they were (a file; a session page
  // has no place). The name of a symbol is selected; a file opens at its top.
  JumpTo(GetCurrentPlace(), account,
         {chosen.path, chosen.symbol.line, chosen.symbol.column, 0,
          !chosen.isFile});
}

bool MainNotebook::CanShowWorkspaceSymbols() const {
  return GetActiveHost() != nullptr;
}

std::optional<NavigationPlace> MainNotebook::GetCurrentPlace() const {
  const auto *file = dynamic_cast<FilePage *>(GetCurrentPage());
  return file ? file->GetNavigationPlace() : std::nullopt;
}

void MainNotebook::JumpTo(const std::optional<NavigationPlace> &from,
                          const Account &account, const FileLocation &where) {
  if (from) {
    m_history.Push(*from);
  }
  FindOrOpenFile(account, where);
}

wxString MainNotebook::GetNavigateKey(bool back) {
#ifdef __WXOSX__
  return back ? "Ctrl+[" : "Ctrl+]";
#else
  return back ? "Alt+Left" : "Alt+Right";
#endif
}

void MainNotebook::Navigate(bool back) {
  const auto here = GetCurrentPlace();
  if (!here) {
    return;
  }
  const auto target =
      back ? m_history.GoBack(*here) : m_history.GoForward(*here);
  if (!target) {
    return;
  }
  // A remote file is fetched later; a local one that does not open is said.
  if (!FindOrOpenFile(target->account, target->location) &&
      !target->account.IsRemote()) {
    GetMainFrame()->SetActivityText(
        wxString::Format(_("Cannot open %s"), target->location.path));
  }
}

void MainNotebook::NavigateBack() { Navigate(/*back=*/true); }

void MainNotebook::NavigateForward() { Navigate(/*back=*/false); }

bool MainNotebook::CanNavigateBack() const {
  return GetCurrentPlace() && m_history.CanGoBack();
}

bool MainNotebook::CanNavigateForward() const {
  return GetCurrentPlace() && m_history.CanGoForward();
}

void MainNotebook::OnGotoChanged(wxCommandEvent &event) {
  // ":12" or ":12:5": the caret follows as the user types.
  const wxString text = event.GetString();
  auto *file = dynamic_cast<FilePage *>(GetCurrentPage());
  int line = 0;
  int column = 0;
  if (file != nullptr && text.StartsWith(":") &&
      ParseLineColumn(text.Mid(1), &line, &column)) {
    file->GotoLine(line, std::max(column, 1));
  }
}

void MainNotebook::OnGotoClosed(wxCommandEvent &event) {
  // The bar has hidden itself already: take its place back, whatever the page.
  Layout();
  auto *file = dynamic_cast<FilePage *>(GetCurrentPage());
  if (file == nullptr) {
    return;
  }
  switch (event.GetInt()) {
  case GotoAnythingBar::kCancelled:
    if (file->GetKey() == m_gotoFileKey) {
      file->SetViewState(m_gotoView); // As it was before the box opened
    }
    file->FocusEditor();
    break;
  case GotoAnythingBar::kAccepted:
    OnGotoChanged(event); // The last text, if it was not shown yet
    file->FocusEditor();
    break;
  default:
    break; // The user clicked somewhere: leave the caret and the focus
  }
}

// ---------------------------------------------------------------------------
// Session / group actions
// ---------------------------------------------------------------------------

void MainNotebook::RefreshCurrentSelection() {
  auto *page = GetActiveSessionPage();
  if (page != nullptr && IsSessionGroupName(page->GetSession().groupName)) {
    page->Restart();
  }
}

std::vector<SessionPage *> MainNotebook::GetAgentSessions() const {
  std::vector<SessionPage *> agents;
  for (auto *page : GetSessions()) {
    if (!page->IsPlainTerminal() && !page->GetSession().IsJobRun()) {
      agents.push_back(page);
    }
  }
  return agents;
}

bool MainNotebook::CanRefreshAllSessions() const {
  return !GetAgentSessions().empty();
}

void MainNotebook::RefreshAllSessions() {
  for (auto *page : GetAgentSessions()) {
    page->CallAfter(&SessionPage::Restart);
  }
}

bool MainNotebook::CanBroadcastPrompt() const {
  return !GetAgentSessions().empty();
}

void MainNotebook::BroadcastPrompt() {
  std::vector<BroadcastDlg::Target> targets;
  for (auto *page : GetAgentSessions()) {
    const Session &session = page->GetSession();
    targets.push_back({SessionRef{session.groupName, session.name},
                       session.groupName + " / " + session.name + "  (" +
                           session.agentName + ")"});
  }
  if (targets.empty()) {
    return;
  }
  BroadcastDlg dlg(this, targets);
  if (dlg.ShowModal() != wxID_OK) {
    return;
  }
  const wxString message = dlg.GetMessage();
  wxArrayString skipped;
  for (const SessionRef &ref : dlg.GetSelectedSessions()) {
    // The session may have gone while the dialog was open.
    auto *page = dynamic_cast<SessionPage *>(FindPage(ref));
    if (page == nullptr || !page->SendPrompt(message)) {
      skipped.Add(ref.groupName + " / " + ref.name);
    }
  }
  if (!skipped.empty()) {
    wxMessageBox(
        wxString::Format(_("The message was not sent to these sessions: their "
                           "agent does not run, or waits for an answer:\n\n%s"),
                         wxJoin(skipped, '\n')),
        _("Broadcast"), wxOK | wxICON_WARNING, this);
  }
}

void MainNotebook::RefreshGroup(const wxString &groupName) {
  if (!IsSessionGroupName(groupName)) {
    return;
  }
  for (auto *page : GetSessions(groupName)) {
    page->CallAfter(&SessionPage::Restart);
  }
}

void MainNotebook::CloseAllSessions() {
  if (SessionCount() == 0) {
    return;
  }
  wxString msg;
  msg << _("This operation will close ALL sessions.\nContinue?");
  if (wxMessageBox(msg, "Kennel",
                   wxICON_WARNING | wxYES_NO | wxCANCEL | wxCANCEL_DEFAULT) !=
      wxYES) {
    return;
  }
  CallAfter(&MainNotebook::DeleteAll);
}

void MainNotebook::DeleteAll() {
  if (!CloseFilesOfSessions(GetSessions())) {
    return; // The user said Cancel on a file
  }
  ForgetPendingFiles();
  for (const SessionPage *page : GetSessions()) {
    StopTmux(page->GetSession()); // Closing all sessions stops them
  }
  DeleteAllTabs();

  wxCommandEvent cleared(wxEVT_SESSION_PAGES_CLEARED, GetId());
  cleared.SetEventObject(this);
  EventNotifier::Get()->ProcessEvent(cleared); // All pages are gone

  ClearAfterClosingAll();
  SyncWorkspaceToDisk();
}

void MainNotebook::ClearAfterClosingAll() {
  m_recent.clear();
  GetMainFrame()->ClearSessionStatus();
  // A page destroyed mid-save never delivers wxEVT_FILE_SAVE_DONE.
  GetMainFrame()->StopActivityIndicator();
  GetMainFrame()->ClearActivityText();
}

void MainNotebook::ForgetPendingFiles() {
  m_closeAfterSave.clear();
  for (const SessionFile &file : m_restoringFiles) {
    m_ignoreRemote.insert(KeyOfFile(file));
  }
  m_restoringFiles.clear();
  m_selectWhenRestored.clear();
}

void MainNotebook::DeleteGroupByName(const wxString &name) {
  const auto sessions = GetSessions(name);
  if (!sessions.empty() && !ConfirmCloseSessions(sessions.size())) {
    return;
  }
  if (!CloseFilesOfSessions(sessions)) {
    return; // The user said Cancel on a file
  }
  ShowPageBeforeClosing(sessions);
  for (auto *page : sessions) {
    StopTmux(page->GetSession()); // Closing a group stops its sessions
    DeleteSessionTab(page);
  }
  SyncWorkspaceToDisk();
  if (GetPageCount() == 0) {
    wxTheApp->GetTopWindow()->SetLabel(_("Kennel"));
  }
}

bool MainNotebook::ConfirmCloseSessions(size_t count) {
  wxString msg;
  msg << _("This will close ") << count << _(" session(s).\nContinue?");
  return wxMessageBox(msg, "Kennel",
                      wxICON_WARNING | wxYES_NO | wxCANCEL |
                          wxCANCEL_DEFAULT) == wxYES;
}

void MainNotebook::ShowPageBeforeClosing(
    const std::vector<SessionPage *> &sessions) {
  // When the page that is showing goes away, the page used before it is shown
  // first (see RemovePage()).
  const std::vector<wxWindow *> closing(sessions.begin(), sessions.end());
  const bool activeDeleted = std::find(closing.begin(), closing.end(),
                                       GetCurrentPage()) != closing.end();
  wxWindow *fallback = activeDeleted ? GetFallbackPage(closing) : nullptr;
  if (fallback != nullptr) {
    ShowPage(fallback);
  } else if (activeDeleted) {
    GetMainFrame()->ClearSessionStatus();
  }
}

void MainNotebook::DeleteSessionTab(SessionPage *page) {
  SendSessionRemoved(page);
  DeleteTab(page);
}

void MainNotebook::RenameGroup(const wxString &oldName) {
  // The "Default" group must always exist and cannot be renamed.
  if (oldName == kDefaultGroupName) {
    return;
  }

  wxString newName =
      ::wxGetTextFromUser(_("Choose new group name:"), "Kennel", oldName, this);
  if (newName.empty() || newName == oldName) {
    return;
  }

  if (IsReservedGroupName(newName)) {
    wxMessageBox(wxString::Format(_("'%s' is a reserved name"), newName),
                 "Kennel", wxOK | wxICON_ERROR, this);
    return;
  }

  if (GetGroupNames().Index(newName) != wxNOT_FOUND) {
    wxMessageBox(
        wxString::Format(_("A group named '%s' already exists"), newName),
        "Kennel", wxOK | wxICON_ERROR, this);
    return;
  }

  for (auto *page : GetSessions(oldName)) {
    RenameRecent(SessionRef{oldName, page->GetSession().name},
                 SessionRef{newName, page->GetSession().name});
    page->GetSession().groupName = newName;
  }
  // The header of the group on the tab bar shows the new name.
  for (const int group : m_book->GetGroups()) {
    if (m_book->GetGroupName(group) == oldName) {
      m_book->SetGroupName(group, newName);
    }
  }
  SyncWorkspaceToDisk();
}

void MainNotebook::DuplicateSession(SessionPage *page,
                                    const wxString &summary) {
  CHECK_NOT_NULL_RETURN(page);
  const auto &session = page->GetSession();

  wxString candidate;
  int suffix = 1;
  do {
    candidate = wxString::Format("%s%d", session.name, suffix++);
  } while (IsNameExist(candidate, session.groupName));

  StartAgentDialog dlg(this);
  dlg.SetSelectedClientName(session.agentName);
  dlg.SetSelectedGroup(session.groupName);
  dlg.SetSessionName(candidate);
  if (!summary.empty()) {
    dlg.SetTitle(_("Duplicate with Summary"));
  }

  if (dlg.ShowModal() != wxID_OK) {
    return;
  }
  if (summary.empty()) {
    if (LaunchSession(dlg.GetRequest())) {
      RememberWorkingDir(dlg.GetCustomWorkingDir());
    }
    return;
  }
  // The summary goes to the folder of the new session first, on its machine:
  // the session starts when it is there (OnHandoffDelivered()).
  const NewSessionRequest request = dlg.GetRequest();
  const AgentDef *agent =
      AppManager::Get().Adapters().FindAgent(request.agentName);
  if (agent == nullptr) {
    wxMessageBox(
        wxString::Format(_("The agent '%s' is not known"), request.agentName),
        "Kennel", wxOK | wxICON_ERROR, this);
    return;
  }
  RememberWorkingDir(dlg.GetCustomWorkingDir());
  auto delivery = std::make_unique<HandoffDelivery>(
      HandoffPlace(*agent, request.workingDir), summary, request);
  delivery->Bind(wxEVT_HANDOFF_DELIVERED, &MainNotebook::OnHandoffDelivered,
                 this);
  delivery->Bind(wxEVT_HANDOFF_DELIVERY_FAILED,
                 &MainNotebook::OnHandoffDeliveryFailed, this);
  HandoffDelivery *started = delivery.get();
  m_handoffDeliveries.push_back(std::move(delivery));
  started->Begin();
}

void MainNotebook::OnSessionSummaryReady(wxCommandEvent &e) {
  // The event is pending: the page may be gone. Compare the pointer only.
  for (auto *page : GetSessions()) {
    if (page == e.GetEventObject()) {
      DuplicateSession(page, e.GetString());
      return;
    }
  }
  KLOG_INFO() << "The session of the summary is gone: no new session";
}

void MainNotebook::OnHandoffDelivered(HandoffDeliveryEvent &e) {
  // The page of the session takes the summary (it deletes it when it goes).
  // When the session did not start (its name was taken while the summary was
  // written, or the page could not be made), the delivery deletes it when it
  // goes (EndHandoffDelivery()).
  if (LaunchSession(e.GetRequest())) {
    for (const auto &delivery : m_handoffDeliveries) {
      if (delivery.get() == e.GetEventObject()) {
        delivery->ReleaseFile();
        break;
      }
    }
  }
  EndHandoffDelivery(e);
}

void MainNotebook::OnHandoffDeliveryFailed(HandoffDeliveryEvent &e) {
  wxMessageBox(wxString::Format(_("The new session '%s' was not started: %s"),
                                e.GetRequest().name, e.GetString()),
               "Kennel", wxOK | wxICON_ERROR, this);
  EndHandoffDelivery(e);
}

void MainNotebook::EndHandoffDelivery(const wxEvent &e) {
  // Deferred: the delivery is the one that sends the event that is handled.
  const wxObject *done = e.GetEventObject();
  CallAfter([this, done] {
    std::erase_if(m_handoffDeliveries,
                  [done](const std::unique_ptr<HandoffDelivery> &delivery) {
                    return delivery.get() == done;
                  });
  });
}

void MainNotebook::RenameSession(SessionPage *page) {
  CHECK_NOT_NULL_RETURN(page);
  const wxString oldName = page->GetSession().name;
  wxString newName =
      ::wxGetTextFromUser(_("New name:"), "Kennel", oldName, this);
  if (newName.empty() || newName == oldName) {
    return;
  }

  if (IsNameExist(newName, page->GetSession().groupName)) {
    wxMessageBox(_("A session with this name already exists in this group"),
                 "Kennel", wxICON_WARNING | wxOK | wxCENTER, this);
    return;
  }

  RenameRecent(SessionRef{page->GetSession().groupName, oldName},
               SessionRef{page->GetSession().groupName, newName});
  page->GetSession().name = newName;
  page->SetDefaultSessionName(newName);
  SetTabTitle(page, newName);
  SyncWorkspaceToDisk();
}

void MainNotebook::RenameItem() {
  if (auto *session = GetActiveSessionPage()) {
    RenameSession(session);
  }
}

void MainNotebook::CloseSessionByName(const wxString &sessionName) {
  if (auto *page = FindSessionByName(sessionName)) {
    CloseSession(page->GetSession().groupName, sessionName);
  }
}

void MainNotebook::CloseSession(const wxString &groupName,
                                const wxString &sessionName) {
  auto *page = FindSession(groupName, sessionName);
  CHECK_NOT_NULL_RETURN(page);
  if (!CloseFilesOf(page->GetHost())) {
    return; // The user said Cancel, or a file is still being saved
  }
  page = FindSession(groupName, sessionName); // The dialogs ran events
  CHECK_NOT_NULL_RETURN(page);
  RemovePage(page); // The session is out of the workspace at once
  SyncWorkspaceToDisk();
}

bool MainNotebook::CloseFilesOf(SessionHost *host) {
  if (host == nullptr) {
    return true;
  }
  std::vector<wxString> keys;
  for (const FilePage *file : host->GetFiles()) {
    keys.push_back(file->GetKey());
  }
  return std::all_of(keys.begin(), keys.end(), [this](const wxString &key) {
    return CloseFileAsking(key);
  });
}

bool MainNotebook::CloseFileAsking(const wxString &key) {
  if (FilePage *file = FindFile(key)) { // A dialog ran events: it may be gone
    if (file->IsModified()) {
      ShowPage(file); // The question is about a file that the user can see
    }
    CloseFile(file); // Save / Discard / Cancel
  }
  return FindFile(key) == nullptr; // Not: Cancel, or an upload that goes on
}

bool MainNotebook::CloseFilesOfSessions(
    const std::vector<SessionPage *> &sessions) {
  return std::all_of(sessions.begin(), sessions.end(),
                     [this](SessionPage *session) {
                       return CloseFilesOf(session->GetHost());
                     });
}

void MainNotebook::ArchiveSession(const wxString &groupName,
                                  const wxString &sessionName) {
  auto *page = FindSession(groupName, sessionName);
  CHECK_NOT_NULL_RETURN(page);
  // Its files are closed (IsReadyToArchive()): they open again at the restore.
  auto files = page->CanArchive() ? GetSessionFiles(*page->GetHost(), {})
                                  : std::vector<SessionFile>{};
  if (!page->CanArchive() || !IsReadyToArchive(groupName, sessionName)) {
    return; // Only agent sessions are archived
  }
  page = FindSession(groupName, sessionName); // The dialogs ran events
  CHECK_NOT_NULL_RETURN(page);
  m_archived.push_back(ArchivedSession{
      page->GetSession(), wxDateTime::Now().Format("%Y-%m-%d %H:%M:%S"),
      std::move(files)});
  RemovePage(page); // The session is out of the workspace at once
  SyncWorkspaceToDisk();
}

bool MainNotebook::IsReadyToArchive(const wxString &groupName,
                                    const wxString &sessionName) {
  const SessionPage *page = FindSession(groupName, sessionName);
  if (page != nullptr &&
      page->GetProgramActivity() == SessionPage::ProgramActivity::Working &&
      !ConfirmArchiveWhileWorking(sessionName)) {
    return false;
  }
  page = FindSession(groupName, sessionName); // The dialog ran events
  // Archive keeps the session, not its files.
  return page != nullptr && CloseFilesOf(page->GetHost());
}

bool MainNotebook::ConfirmArchiveWhileWorking(const wxString &sessionName) {
  const int answer = wxMessageBox(
      wxString::Format(_("'%s' is working. Archive it anyway?"), sessionName),
      "Kennel", wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this);
  return answer == wxYES;
}

bool MainNotebook::RestoreArchived(size_t index) {
  if (index >= m_archived.size()) {
    return false;
  }
  const Session &archived = m_archived[index].session;

  NewSessionRequest req;
  req.name = archived.name;
  req.agentName = archived.agentName;
  req.workingDir = archived.workingDir;
  req.groupName = archived.groupName;
  req.tmuxName =
      archived.tmuxName; // Attaches to the tmux session that was kept
  // The terminal pane it had comes back too (its tmux session was kept with the
  // session, and ends with it: StopTmux()).
  req.terminalPane = archived.terminalPane;
  req.terminalPaneShown = archived.terminalPaneShown;
  req.resume = true;
  for (int suffix = 1; IsNameExist(req.name, req.groupName); ++suffix) {
    req.name = wxString::Format("%s%d", archived.name, suffix);
  }

  if (!LaunchSession(req)) {
    return false;
  }
  RestoreFilesOfArchived(m_archived[index],
                         SessionRef{req.groupName, req.name});
  m_archived.erase(m_archived.begin() + index);
  SyncWorkspaceToDisk();
  return true;
}

void MainNotebook::DeleteArchived(size_t index) {
  if (index >= m_archived.size()) {
    return;
  }
  // The tmux session of an archived session is still running: deleting the
  // session stops it.
  StopTmux(m_archived[index].session);
  m_archived.erase(m_archived.begin() + index);
  SyncWorkspaceToDisk();
}

void MainNotebook::ShowArchiveDialog() {
  ArchiveDlg dlg(this);
  dlg.Bind(wxEVT_ARCHIVE_RESTORE, &MainNotebook::OnArchiveRestore, this);
  dlg.Bind(wxEVT_ARCHIVE_DELETE, &MainNotebook::OnArchiveDelete, this);
  dlg.SetItems(m_archived);
  CheckArchivedTmux(dlg);
  dlg.CenterOnParent();
  dlg.ShowModal();
}

void MainNotebook::CheckArchivedTmux(ArchiveDlg &dlg) const {
  struct Question {
    wxString name;
    tmux::Target target;
  };
  std::vector<Question> questions;
  for (const ArchivedSession &archived : m_archived) {
    const Session &session = archived.session;
    if (!session.IsTmuxSession()) {
      continue;
    }
    if (const auto target = session.GetTmuxTarget(
            AppManager::Get().Adapters(),
            AppManager::Get().GetPrefs().terminalLoginShell)) {
      questions.push_back({session.tmuxName, *target});
    } else {
      dlg.SetTmuxState(session.tmuxName, ArchiveDlg::TmuxState::kUnknown);
    }
  }
  if (questions.empty()) {
    return;
  }

  // Blocks (ssh, wsl.exe): a thread of its own. It asks each machine once for
  // each server, then answers for each session; the dialog may be gone by then.
  std::thread([alive = dlg.GetAliveFlag(), target = &dlg,
               questions = std::move(questions)] {
    // The sessions of a machine and server; nothing when it could not be asked.
    std::map<wxString, std::optional<std::set<wxString>>> lists;
    for (const Question &question : questions) {
      const wxString key =
          question.target.account.GetId() +
          (question.target.server == tmux::Server::kAgent ? "|agent" : "|term");
      auto it = lists.find(key);
      if (it == lists.end()) {
        std::optional<std::set<wxString>> names;
        const auto sessions = TmuxClient::ListSessions(question.target.account,
                                                       question.target.server);
        if (sessions.ok()) {
          names.emplace();
          for (const tmux::SessionInfo &info : sessions.value()) {
            names->insert(info.name);
          }
        } else {
          KLOG_WARN() << "Could not list the tmux sessions of "
                      << question.target.account.GetDisplayName() << ": "
                      << sessions.status().message();
        }
        it = lists.emplace(key, std::move(names)).first;
      }
      ArchiveDlg::TmuxState state = ArchiveDlg::TmuxState::kUnknown;
      if (it->second) {
        state = it->second->count(question.name) != 0
                    ? ArchiveDlg::TmuxState::kRunning
                    : ArchiveDlg::TmuxState::kGone;
      }
      CallAfterIfAlive(alive, [target, name = question.name, state] {
        target->SetTmuxState(name, state);
      });
    }
  }).detach();
}

void MainNotebook::OnArchiveRestore(wxCommandEvent &e) {
  auto *dlg = dynamic_cast<ArchiveDlg *>(e.GetEventObject());
  CHECK_NOT_NULL_RETURN(dlg);
  const std::vector<size_t> indices = dlg->GetSelectedIndices();
  // From the last: a restored session leaves the list and moves the ones after
  // it.
  wxString failed;
  for (auto it = indices.rbegin(); it != indices.rend(); ++it) {
    const wxString name = m_archived[*it].session.name;
    if (!RestoreArchived(*it)) {
      failed << "\n" << name;
    }
  }
  if (!failed.empty()) {
    // What could not be restored is still in the archive: the dialog stays open
    // and shows it.
    dlg->SetItems(m_archived);
    wxMessageBox(_("These sessions could not be restored:") + failed, "Kennel",
                 wxOK | wxICON_ERROR, dlg);
    return;
  }
  if (indices.size() > 1) {
    // More than one session was restored: the dialog is done.
    dlg->EndModal(wxID_OK);
    return;
  }
  // The dialog stays open, to restore more sessions.
  dlg->SetItems(m_archived);
}

void MainNotebook::OnArchiveDelete(wxCommandEvent &e) {
  auto *dlg = dynamic_cast<ArchiveDlg *>(e.GetEventObject());
  CHECK_NOT_NULL_RETURN(dlg);
  const std::vector<size_t> indices = dlg->GetSelectedIndices();
  for (auto it = indices.rbegin(); it != indices.rend(); ++it) {
    DeleteArchived(*it);
  }
  dlg->SetItems(m_archived);
}

void MainNotebook::MoveSessionToGroup(const wxString &sessionName,
                                      const wxString &fromGroupName,
                                      const wxString &toGroupName) {
  KLOG_DEBUG() << "Moving session: " << sessionName
               << " from: " << fromGroupName << "->" << toGroupName;

  auto *page = FindSession(fromGroupName, sessionName);
  CHECK_NOT_NULL_RETURN(page);

  if (IsNameExist(sessionName, toGroupName)) {
    wxMessageBox(
        wxString::Format(_("Cannot move session '%s' to group '%s': a session "
                           "with that name already exists there."),
                         sessionName, toGroupName),
        "Kennel", wxOK | wxICON_ERROR, this);
    return;
  }

  const bool wasActive = (GetActiveSessionPage() == page);
  RenameRecent(SessionRef{fromGroupName, sessionName},
               SessionRef{toGroupName, sessionName});
  page->GetSession().groupName = toGroupName;
  ApplyPageIcon(page);
  // The tab goes under the header of its new group (an empty group goes away).
  GroupPage(page);

  SyncWorkspaceToDisk();

  if (wasActive) {
    ShowPage(page);
  }
}

void MainNotebook::OnSessionChanged(wxCommandEvent &e) {
  e.Skip();
  SyncWorkspaceSoon();
}

void MainNotebook::OnSessionCwd(wxCommandEvent &e) {
  e.Skip();
  // A restored terminal starts in the folder it was left in. Agents are
  // restored in their launch folder: nothing to save for them.
  // The event is pending: the page may be gone. Compare the pointer only.
  for (auto *page : GetSessions()) {
    if (page == e.GetEventObject()) {
      if (page->GetSession().plainTerminal) {
        SyncWorkspaceSoon();
        // The side bar follows the terminal to its folder.
        const Session &session = page->GetSession();
        SendPageEvent(wxEVT_PAGE_MOVED,
                      SessionRef{session.groupName, session.name},
                      page->GetAccount());
      }
      break;
    }
  }
}

void MainNotebook::OnSessionProgram(wxCommandEvent &e) {
  e.Skip();
  // First: the spinner has its frames when a tab gets one.
  UpdateSpinnerTimer();
  // The event is pending: the page may be gone. Compare the pointer only.
  for (auto *page : GetSessions()) {
    if (page == e.GetEventObject()) {
      // Before the check mark of the page that is showing goes away: a done of
      // the page that is showing is reported on purpose, and the activity view
      // removes it when the application is idle (ActivityView::OnIdle()).
      const Session &session = page->GetSession();
      SendPageEvent(wxEVT_SESSION_PAGE_ACTIVITY,
                    SessionRef{session.groupName, session.name},
                    page->GetAccount(), {}, page->GetProgramActivity());
      // Nobody needs a check mark on the page that is showing.
      if (page == GetActiveSessionPage()) {
        page->AcknowledgeDone();
      }
      ApplyPageIcon(page);
      break;
    }
  }
}

void MainNotebook::OnSpinnerFrame() {
  // The spinner of a working page and the pulse of a blocked one.
  bool animated = false;
  for (auto *page : GetSessions()) {
    const auto activity = page->GetProgramActivity();
    if (activity == SessionPage::ProgramActivity::Working ||
        activity == SessionPage::ProgramActivity::Blocked) {
      animated = true;
      ApplyPageIcon(page);
    }
  }
  if (!animated) {
    m_spinner.Stop();
  }
}

void MainNotebook::UpdateSpinnerTimer() {
  for (auto *page : GetSessions()) {
    const auto activity = page->GetProgramActivity();
    if (activity == SessionPage::ProgramActivity::Working ||
        activity == SessionPage::ProgramActivity::Blocked) {
      m_spinner.Start(); // It stops itself when nothing is animated any more.
      return;
    }
  }
}

void MainNotebook::ApplyPageIcon(SessionPage *page) {
  // Not ok when the program does nothing.
  wxBitmapBundle status;
  switch (page->GetProgramActivity()) {
  case SessionPage::ProgramActivity::Working:
    status = m_spinner.GetBitmap();
    break;
  case SessionPage::ProgramActivity::Done:
    status = m_checkIcon;
    break;
  case SessionPage::ProgramActivity::Blocked:
    // The program needs the user: an orange pulse (the raised hand until the
    // timer has its frames).
    status = m_spinner.GetPulseBitmap().IsOk() ? m_spinner.GetPulseBitmap()
                                               : m_handIcon;
    break;
  case SessionPage::ProgramActivity::None:
    break;
  }
  SetStatusIcon(page, status);
}

void MainNotebook::OnSessionExited(wxCommandEvent &e) {
  const wxString &sessionName = e.GetString();
  if (auto *page = FindSessionByName(sessionName)) {
    const Session &session = page->GetSession();
    if (session.IsJobRun() && !session.jobName.empty()) {
      AppendJobLogEntry(JobLogEntry{
          .event = "end",
          .job = session.jobName,
          .session = sessionName,
          .message =
              wxString::Format("Job '%s' terminal closed", session.jobName),
      });
    }
  }

  // Deferred: removing the session (and its now-empty group, if any)
  // synchronously from inside this handler would destroy the page that is
  // sending the event.
  CallAfter(&MainNotebook::CloseSessionByName, e.GetString());
}

void MainNotebook::OnSessionCloseRequested(wxCommandEvent &e) {
  // Only the user's "Close session" gets here, not an exit: a tmux session is
  // ended only when the user says so. Deferred: the page sent the event, and
  // the files of its session are asked about first.
  CallAfter(&MainNotebook::CloseRequestedSession, e.GetString());
}

void MainNotebook::CloseRequestedSession(const wxString &sessionName) {
  if (auto *page = FindSessionByName(sessionName)) {
    StopAndCloseSession(page->GetSession().groupName, sessionName);
  }
}

void MainNotebook::OnIdleEvent(wxIdleEvent &e) {
  if (!m_idleHandled && GetActiveSessionPage()) {
    m_idleHandled = true;
    GetActiveSessionPage()->SetFocus();
  }
}

// ---------------------------------------------------------------------------
// Find
// ---------------------------------------------------------------------------

namespace {
// `path` with the separators of Unix, and without a slash at its end ("/"
// stays).
wxString Unixish(wxString path) {
  path.Replace("\\", "/");
  while (path.length() > 1 && path.EndsWith("/")) {
    path.RemoveLast();
  }
  return path;
}

// Whether `root` is a folder that stands for a workspace: not empty, and not
// the top of a file system (everything is inside that). `isLocal`: it is a
// folder of this machine.
bool IsWorkspaceRoot(const wxString &root, bool isLocal) {
  const wxString normalized = Unixish(root);
  // Not the home folder of this machine either: a session that was started
  // there is not a workspace, and a search of all the home is slow.
  if (isLocal && normalized == Unixish(wxFileName::GetHomeDir())) {
    return false;
  }
  return normalized.length() > 1 &&
         !(normalized.length() == 2 && normalized[1] == ':') &&
         !(normalized.length() == 3 && normalized.EndsWith(":/"));
}

// Whether `path` is `dir` or is inside it. The case does not matter on this
// machine on Windows.
bool IsInsideFolder(const wxString &dir, const wxString &path,
                    bool ignoreCase) {
  wxString root = Unixish(dir);
  wxString file = Unixish(path);
  if (ignoreCase) {
    root.MakeLower();
    file.MakeLower();
  }
  return file == root || file.StartsWith(root + "/");
}
} // namespace

SearchablePage *MainNotebook::GetSearchablePage() const {
  if (SessionPage *pane = FindFocusedTerminalPage()) {
    return pane;
  }
  return dynamic_cast<SearchablePage *>(GetCurrentPage());
}

SessionPage *MainNotebook::FindFocusedTerminalPage() const {
  const SessionHost *host = GetActiveHost();
  return host != nullptr ? host->FindFocusedTerminalPage() : nullptr;
}

FilePage *MainNotebook::FindCommandFile() const {
  return FindFocusedTerminalPage() == nullptr
             ? dynamic_cast<FilePage *>(GetCurrentPage())
             : nullptr;
}

SearchTarget MainNotebook::GetSearchTarget() const {
  // Of the page that shows, also while the focus is in the terminal pane.
  const auto *page = dynamic_cast<const SearchablePage *>(GetCurrentPage());
  if (page == nullptr) {
    return {Account::LocalHost(), wxString()};
  }
  SearchTarget target = page->GetSearchTarget();
  if (const auto *file = dynamic_cast<const FilePage *>(GetCurrentPage())) {
    // A file is most likely part of a workspace. None: the folder of the file.
    const wxString folder =
        FindWorkspaceFolder(target.account, file->GetAccountPath());
    if (!folder.empty()) {
      target.folder = folder;
    }
  }
  return target;
}

wxString MainNotebook::FindWorkspaceFolder(const Account &account,
                                           const wxString &path) const {
  wxString best;
  for (const SessionPage *session : GetSessions()) {
    if (session->GetAccount().GetId() == account.GetId()) {
      KeepDeepestRoot(*session, path, best);
    }
  }
  return best;
}

void MainNotebook::KeepDeepestRoot(const SessionPage &session,
                                   const wxString &path, wxString &best) const {
  const Account account = session.GetAccount();
#ifdef __WXMSW__
  const bool ignoreCase = account.IsLocalHost();
#else
  const bool ignoreCase = false;
#endif
  for (const wxString &root :
       {account.GetRootDir(), session.GetSession().sideDir}) {
    if (IsWorkspaceRoot(root, account.IsLocalHost()) &&
        IsInsideFolder(root, path, ignoreCase) &&
        Unixish(root).length() > Unixish(best).length()) {
      best = root;
    }
  }
}

void MainNotebook::ShowFind() {
  if (SearchablePage *page = GetSearchablePage()) {
    page->ShowFind();
  }
}

void MainNotebook::FindNext(bool forward) {
  if (SearchablePage *page = GetSearchablePage()) {
    page->FindNext(forward);
  }
}

bool MainNotebook::CanFind() const {
  const SearchablePage *page = GetSearchablePage();
  return page != nullptr && page->CanFind();
}

bool MainNotebook::CanFindNext() const {
  const SearchablePage *page = GetSearchablePage();
  return page != nullptr && page->CanFindNext();
}

void MainNotebook::OnAppPrefsSaved(wxCommandEvent &event) {
  event.Skip();
  wxWindowUpdateLocker locker{this};
  ApplyPrefs();
}
