#include "app/SideView.hpp"

#include "GlyphTabArt.h"
#include "ThemeManager.h"
#include "app/ActivityView.hpp"
#include "app/AuiBookLayout.hpp"
#include "app/GitPanel.hpp"
#include "app/PageNames.h"
#include "app/SettingsDlg.hpp"
#include "app/TabIcon.h"
#include "app/TabPadding.h"
#include "core/AppManager.h"
#include "core/EventNotifier.hpp"
#include "core/GitDriver.h"
#include "core/Logger.h"
#include "core/WslPath.h"

#include <algorithm>
#include <atomic>
#include <wx/aui/auibook.h>
#include <wx/settings.h>
#include <wx/simplebook.h>
#include <wx/sizer.h>
#include <wx/wupdlock.h>

SideView::SideView(wxWindow *parent) : SideViewBase(parent) {
  m_explorerBook = new wxSimplebook(GetPanelFileExplorer());
  GetPanelFileExplorer()->GetSizer()->Add(m_explorerBook,
                                          wxSizerFlags(1).Expand());
  m_gitBook = new wxSimplebook(GetPanelGit());
  GetPanelGit()->GetSizer()->Add(m_gitBook, wxSizerFlags(1).Expand());
  if (const int page = m_auiSideBook->FindPage(GetBookPageGit());
      page != wxNOT_FOUND) {
    m_auiSideBook->SetPageBitmap(
        page, TabIcon(AppManager::Get().GetBitmaps().GetByAlias("git", false)));
  }
  m_activity = new ActivityView(GetPanelActivity());
  GetPanelActivity()->GetSizer()->Add(m_activity, wxSizerFlags(1).Expand());

  auto *notifier = EventNotifier::Get();
  notifier->Bind(wxEVT_PAGE_ADDED, &SideView::OnSessionPageAdded, this);
  notifier->Bind(wxEVT_PAGE_REMOVED, &SideView::OnSessionPageRemoved, this);
  notifier->Bind(wxEVT_PAGE_RENAMED, &SideView::OnSessionRenamed, this);
  notifier->Bind(wxEVT_PAGE_SHOWN, &SideView::OnSessionPageShown, this);
  notifier->Bind(wxEVT_SESSION_PAGES_CLEARED, &SideView::OnSessionPagesCleared,
                 this);
  notifier->Bind(wxEVT_PAGE_ACTIVITY, &SideView::OnSessionPageActivity, this);
  notifier->Bind(wxEVT_PAGE_MOVED, &SideView::OnSessionPageMoved, this);
  notifier->Bind(wxEVT_FILETREE_SET_ROOT, &SideView::OnChangeFolder, this);
  notifier->Bind(wxEVT_GITVIEW_CHANGE_FOLDER, &SideView::OnChangeFolder, this);
  notifier->Bind(wxEVT_FILE_SAVED, &SideView::OnFileSaved, this);
  notifier->Bind(wxEVT_FILE_REVEAL, &SideView::OnFileReveal, this);
  notifier->Bind(wxEVT_CLOSE_ALL_FILES_STARTED,
                 &SideView::OnCloseAllFilesStarted, this);
  notifier->Bind(wxEVT_CLOSE_ALL_FILES_ENDED, &SideView::OnCloseAllFilesEnded,
                 this);
  // The remote trees answer on the notifier (see ShowContext()).
  notifier->Bind(wxEVT_FILETREE_CONNECTED, &SideView::OnTreeConnected, this);
  notifier->Bind(wxEVT_FILETREE_TYPES_RESOLVED, &SideView::OnTypesResolved,
                 this);
  notifier->Bind(wxEVT_APP_TAB_HEIGHT, &SideView::OnTabHeight, this);
  notifier->Bind(wxEVT_THEME_APPLIED, &SideView::OnThemeApplied, this);
  m_defaultBookLayout = SaveLayout();
}

SideView::~SideView() {
  auto *notifier = EventNotifier::Get();
  notifier->Unbind(wxEVT_PAGE_ADDED, &SideView::OnSessionPageAdded, this);
  notifier->Unbind(wxEVT_PAGE_REMOVED, &SideView::OnSessionPageRemoved, this);
  notifier->Unbind(wxEVT_PAGE_RENAMED, &SideView::OnSessionRenamed, this);
  notifier->Unbind(wxEVT_PAGE_SHOWN, &SideView::OnSessionPageShown, this);
  notifier->Unbind(wxEVT_SESSION_PAGES_CLEARED,
                   &SideView::OnSessionPagesCleared, this);
  notifier->Unbind(wxEVT_PAGE_ACTIVITY, &SideView::OnSessionPageActivity, this);
  notifier->Unbind(wxEVT_PAGE_MOVED, &SideView::OnSessionPageMoved, this);
  notifier->Unbind(wxEVT_FILETREE_SET_ROOT, &SideView::OnChangeFolder, this);
  notifier->Unbind(wxEVT_GITVIEW_CHANGE_FOLDER, &SideView::OnChangeFolder,
                   this);
  notifier->Unbind(wxEVT_FILE_SAVED, &SideView::OnFileSaved, this);
  notifier->Unbind(wxEVT_FILE_REVEAL, &SideView::OnFileReveal, this);
  notifier->Unbind(wxEVT_CLOSE_ALL_FILES_STARTED,
                   &SideView::OnCloseAllFilesStarted, this);
  notifier->Unbind(wxEVT_CLOSE_ALL_FILES_ENDED, &SideView::OnCloseAllFilesEnded,
                   this);
  notifier->Unbind(wxEVT_FILETREE_CONNECTED, &SideView::OnTreeConnected, this);
  notifier->Unbind(wxEVT_FILETREE_TYPES_RESOLVED, &SideView::OnTypesResolved,
                   this);
  notifier->Unbind(wxEVT_APP_TAB_HEIGHT, &SideView::OnTabHeight, this);
  notifier->Unbind(wxEVT_THEME_APPLIED, &SideView::OnThemeApplied, this);
  // The drivers of the contexts that are left end here, with the others.
  for (auto &[key, context] : m_contexts) {
    ReapDriver(context.git->ReleaseDriver());
  }
  JoinReapers();
}

void SideView::ReapDriver(std::unique_ptr<GitDriver> driver) {
  // A driver ends by waiting for the git that runs, which can take seconds (an
  // ssh host that does not answer): that is done on another thread, the UI goes
  // on. The destructor of the view waits for the threads that are left.
  if (!driver) {
    return;
  }
  // The threads that are done are joined now (a terminal that changes folder
  // ends a driver each time): the list does not grow with the session.
  std::erase_if(m_reapers, [](Reaper &reaper) {
    if (!reaper.done->load()) {
      return false;
    }
    reaper.thread.join();
    return true;
  });
  auto done = std::make_shared<std::atomic<bool>>(false);
  m_reapers.push_back(
      {std::thread([driver = std::move(driver), done]() mutable {
         driver.reset();
         *done = true;
       }),
       done});
}

void SideView::JoinReapers() {
  for (Reaper &reaper : m_reapers) {
    reaper.thread.join();
  }
  m_reapers.clear();
}

// ---------------------------------------------------------------------------
// The tabs
// ---------------------------------------------------------------------------

wxString SideView::SaveLayout() const {
  AuiBookLayout layout;
  m_auiSideBook->SaveLayout("side", layout);
  return layout.ToString();
}

void SideView::ResetLayout() { LoadLayout(m_defaultBookLayout); }

void SideView::LoadLayout(const wxString &text) {
  AuiBookLayout layout;
  if (!layout.FromString(text) ||
      !layout.FitsPages(m_auiSideBook->GetPageCount())) {
    return;
  }
  m_auiSideBook->LoadLayout("side", layout);
}

wxWindow *SideView::GetTabPage(Tab tab) const {
  switch (tab) {
  case Tab::kFileExplorer:
    return m_bookPageFileExplorer;
  case Tab::kGit:
    return m_bookPageGit;
  case Tab::kActivity:
    return m_bookPageActivity;
  }
  return nullptr;
}

void SideView::SelectTab(Tab tab) {
  if (const int index = m_auiSideBook->FindPage(GetTabPage(tab));
      index != wxNOT_FOUND) {
    m_auiSideBook->SetSelection(index);
  }
}

void SideView::ApplyPrefs() {
  const auto &prefs = AppManager::Get().GetPrefs();
  const auto theme = ThemeManager::Get().ActiveTheme().value_or(
      wxSystemSettings::GetAppearance().IsDark()
          ? wxTerminalTheme::MakeDarkTheme()
          : wxTerminalTheme::MakeLightTheme());
  // The art does not follow the theme by itself: a new one for each change. The
  // notebook takes it and owns it.
  auto *art = new GlyphTabArt(theme, GlyphTabPainter::Style::Browser);
  art->SetOutlineColour(
      SettingsDlg::GetTabOutlineColourOf(theme, prefs.tabOutlineColour));
  art->SetPaddingY(TabPaddingOf(prefs.tabHeight));
  m_auiSideBook->SetArtProvider(art);
  // Top or bottom: a vertical tab bar would take the width of the side bar.
  long style = m_auiSideBook->GetWindowStyleFlag();
  style &= ~(wxAUI_NB_TOP | wxAUI_NB_BOTTOM);
  style |=
      prefs.sideBarTabPosition == wxBOTTOM ? wxAUI_NB_BOTTOM : wxAUI_NB_TOP;
  m_auiSideBook->SetWindowStyleFlag(style);
  m_auiSideBook->Refresh();
}

void SideView::OnThemeApplied(wxCommandEvent &event) {
  event.Skip();
  ApplyPrefs();
}

void SideView::OnTabHeight(wxCommandEvent &event) {
  event.Skip(); // The notebook shows it too
  if (auto *art =
          dynamic_cast<GlyphTabArt *>(m_auiSideBook->GetArtProvider())) {
    art->SetPaddingY(TabPaddingOf(static_cast<TabHeight>(event.GetInt())));
    m_auiSideBook->Refresh();
  }
}

void SideView::ApplyToolBarStyle() {
  for (auto &[key, context] : m_contexts) {
    context.git->ApplyToolBarStyle();
  }
}

// ---------------------------------------------------------------------------
// The contexts
// ---------------------------------------------------------------------------

wxString SideView::KeyOf(const Account &account) {
  return account.GetId() + "|" + account.GetRootDir();
}

SideView::Context *SideView::FindContext(const SessionRef &ref) {
  for (auto &[key, context] : m_contexts) {
    if (std::find(context.sessions.begin(), context.sessions.end(), ref) !=
        context.sessions.end()) {
      return &context;
    }
  }
  return nullptr;
}

SideView::Context *SideView::ShownContext() {
  const wxWindow *shown = m_explorerBook->GetCurrentPage();
  for (auto &[key, context] : m_contexts) {
    if (context.tree == shown) {
      return &context;
    }
  }
  return nullptr;
}

void SideView::AddSession(const SessionRef &ref, const Account &account) {
  if (FindContext(ref) != nullptr) {
    return;
  }
  // A terminal has a context of its own; the others share the place.
  const bool isTerminal = ref.groupName == kTerminalsGroupName;
  const wxString key = isTerminal
                           ? wxString::Format("terminal#%d", ++m_nextTerminalId)
                           : KeyOf(account);
  // `isNew` is always true for a terminal (its key is new).
  auto [it, isNew] = m_contexts.try_emplace(key);
  Context &context = it->second;
  if (isNew) {
    context.account = account;
    context.isTerminal = isTerminal;
    // A remote tree is connected when it is shown for the first time: see
    // ShowContext().
    context.tree = new FileTreeCtrl(m_explorerBook, account);
    m_explorerBook->AddPage(context.tree, account.GetDisplayName(), false);
    context.git = new GitPanel(m_gitBook, account);
    m_gitBook->AddPage(context.git, account.GetDisplayName(), false);
  }
  context.sessions.push_back(ref);

  // The first context is shown, and so is the one of the session the user is
  // working in.
  if ((isNew && m_contexts.size() == 1) || m_active == ref) {
    ShowContext(context);
  }
}

void SideView::RemoveSession(const SessionRef &ref) {
  if (m_active == ref) {
    m_active.reset();
  }
  for (auto &[key, context] : m_contexts) {
    auto &sessions = context.sessions;
    const auto at = std::find(sessions.begin(), sessions.end(), ref);
    if (at == sessions.end()) {
      continue;
    }
    sessions.erase(at);
    if (sessions.empty()) {
      DeleteContext(key);
    }
    return;
  }
}

void SideView::RenameSession(const SessionRef &from, const SessionRef &to) {
  if (Context *context = FindContext(from)) {
    std::replace(context->sessions.begin(), context->sessions.end(), from, to);
  }
  if (m_active == from) {
    m_active = to;
  }
}

void SideView::DeleteContext(const wxString &key, bool reshow) {
  const auto it = m_contexts.find(key);
  if (it == m_contexts.end()) {
    return;
  }
  Context &context = it->second;
  const bool wasShown = ShownContext() == &context;
  ReapDriver(context.git->ReleaseDriver());
  // The answer of a connection that is still made is dropped (no context has
  // its request any more).
  if (const int page = m_explorerBook->FindPage(context.tree);
      page != wxNOT_FOUND) {
    m_explorerBook->DeletePage(page);
  }
  if (const int page = m_gitBook->FindPage(context.git); page != wxNOT_FOUND) {
    m_gitBook->DeletePage(page);
  }
  m_contexts.erase(it);
  if (!wasShown || !reshow) {
    return;
  }
  // The book has no page selected now. The session the user works in has the
  // say; the next wxEVT_PAGE_SHOWN is not sent when a file page takes
  // over, so the side bar must not be left blank. Without that session, any
  // context that is safe to show: one on this machine or WSL, or a remote one
  // that is connected already. A new connection is never started here.
  const auto isSafe = [](const Context &candidate) {
    return !candidate.account.IsRemote() || candidate.connectStarted;
  };
  Context *next = m_active ? FindContext(*m_active) : nullptr;
  if (next != nullptr && !isSafe(*next)) {
    next = nullptr;
  }
  if (next == nullptr) {
    for (auto &[unused, candidate] : m_contexts) {
      if (isSafe(candidate)) {
        next = &candidate;
        break;
      }
    }
  }
  if (next != nullptr) {
    ShowContext(*next);
  }
}

void SideView::Clear() {
  // Everything goes: nothing is shown in between.
  while (!m_contexts.empty()) {
    DeleteContext(m_contexts.begin()->first, /*reshow=*/false);
  }
  m_active.reset();
}

void SideView::ShowContext(Context &context) {
  {
    // Frozen for the two switches only: not for the work below.
    wxWindowUpdateLocker locker{this};
    if (const int page = m_explorerBook->FindPage(context.tree);
        page != wxNOT_FOUND && page != m_explorerBook->GetSelection()) {
      m_explorerBook->SetSelection(page);
    }
    if (const int page = m_gitBook->FindPage(context.git);
        page != wxNOT_FOUND && page != m_gitBook->GetSelection()) {
      m_gitBook->SetSelection(page);
    }
  }
  // The Git tab of the Output View shows the terminal of this panel.
  context.git->NotifyShown();
  // Shows what the panel has now, and the answer comes later.
  context.git->Activate();
  if (context.account.IsRemote() && !context.connectStarted) {
    context.connectStarted = true;
    context.connectRequestId = context.tree->ConnectAsync();
  }
}

// ---------------------------------------------------------------------------
// Events
// ---------------------------------------------------------------------------

void SideView::OnSessionPageAdded(PageViewEvent &event) {
  event.Skip();
  if (event.GetPageType() == PageType::kFile) {
    return; // A file is not a session
  }
  AddSession(event.GetSessionRef(), event.GetAccount());
}

void SideView::OnSessionPageRemoved(PageViewEvent &event) {
  event.Skip();
  if (event.GetPageType() == PageType::kFile) {
    return;
  }
  RemoveSession(event.GetSessionRef());
}

void SideView::OnSessionRenamed(PageViewEvent &event) {
  event.Skip();
  if (event.GetPageType() == PageType::kFile) {
    return; // A file is not a session
  }
  RenameSession(event.GetOldRef(), event.GetSessionRef());
}

void SideView::OnSessionPageShown(PageViewEvent &event) {
  event.Skip();
  m_active = event.GetSessionRef();
  if (Context *context = FindContext(*m_active)) {
    ShowContext(*context);
  }
}

// A terminal went to another folder: its tree and its git panel go there.
void SideView::OnSessionPageMoved(PageViewEvent &event) {
  event.Skip();
  Context *context = FindContext(event.GetSessionRef());
  if (context == nullptr || !context->isTerminal) {
    return;
  }
  const Account &account = event.GetAccount();
  if (account.GetId() != context->account.GetId() ||
      account.GetRootDir() == context->account.GetRootDir()) {
    return; // Not the same shell, or not another folder
  }
  // A shell with no known folder keeps the folder it had: the account, the
  // tree and the git panel stay as they are.
  if (account.GetRootDir().empty()) {
    return;
  }
  context->account = account;
  if (!account.IsRemote()) {
    context->tree->SetRoot(account.GetRootDir());
  }
  ReapDriver(context->git->SetRootDir(account.GetRootDir()));
  if (ShownContext() == context) {
    context->git->Activate();
  }
}

void SideView::OnChangeFolder(FileEvent &event) {
  event.Skip();
  // The context of the tree or the git panel that sent it (it may be gone by
  // now).
  for (const auto &[key, context] : m_contexts) {
    if (context.tree == event.GetEventObject() ||
        context.git == event.GetEventObject()) {
      ChangeFolder(key, event.GetPath());
      return;
    }
  }
}

void SideView::ChangeFolder(const wxString &key, const wxString &dir) {
  const auto it = m_contexts.find(key);
  if (it == m_contexts.end() || it->second.account.GetRootDir() == dir) {
    return;
  }
  Context &context = it->second;
  Account account = context.account;
  account.SetRootDir(dir);

  // The session that moves: the only one, or the one the user works in.
  const bool single = context.sessions.size() <= 1;
  std::optional<SessionRef> moving;
  if (single && !context.sessions.empty()) {
    moving = context.sessions.front();
  } else if (m_active && FindContext(*m_active) == &context) {
    moving = m_active;
  }
  if (!moving) {
    return;
  }
  const wxString newKey = wxString::Format("folder#%d", ++m_nextTerminalId);
  // The page keeps the choice (it is saved). A terminal goes where its shell
  // goes.
  if (!context.isTerminal) {
    PageViewEvent saved(wxEVT_SESSION_SIDE_DIR_CHANGED);
    saved.SetEventObject(this);
    saved.SetRef(*moving);
    saved.SetAccount(account);
    EventNotifier::Get()->ProcessEvent(saved);
  }

  // One session: the tree and the panel go to the folder. A remote tree is
  // reused only when it is connected: while it connects it must not be used.
  const bool usable = !account.IsRemote() ||
                      (context.connectStarted && context.connectRequestId == 0);
  if (single && usable) {
    context.account = account;
    context.tree->SetRoot(dir);
    ReapDriver(context.git->SetRootDir(dir));
    if (ShownContext() == &context) {
      context.git->Activate();
    }
    if (!context.isTerminal) {
      // The key tells the place of the sessions that share a context: this one
      // is not at the folder of its session any more.
      auto node = m_contexts.extract(it);
      node.key() = newKey;
      m_contexts.insert(std::move(node));
    }
    return;
  }

  // Several sessions share the place: the session that moves gets a context of
  // its own, new tree and new panel.
  Context &moved = m_contexts.try_emplace(newKey).first->second;
  moved.account = account;
  moved.isTerminal = context.isTerminal;
  moved.tree = new FileTreeCtrl(m_explorerBook, account);
  m_explorerBook->AddPage(moved.tree, account.GetDisplayName(), false);
  moved.git = new GitPanel(m_gitBook, account);
  m_gitBook->AddPage(moved.git, account.GetDisplayName(), false);
  moved.sessions.push_back(*moving);

  auto &sessions = context.sessions;
  sessions.erase(std::find(sessions.begin(), sessions.end(), *moving));
  const bool oldIsEmpty = sessions.empty();
  ShowContext(moved);
  if (oldIsEmpty) {
    // Last: it invalidates `context`. Another context shows already.
    DeleteContext(key, /*reshow=*/false);
  }
}

void SideView::OnSessionPagesCleared(wxCommandEvent &event) {
  event.Skip();
  Clear();
}

void SideView::OnSessionPageActivity(PageViewEvent &event) {
  event.Skip();
  // The program of a session did something: the files may have changed.
  if (Context *context = ShownContext()) {
    context->git->Activate();
  }
}

void SideView::OnFileSaved(FileEvent &event) {
  event.Skip();
  // Only a file of the account that shows can be in its repository.
  if (Context *context = ShownContext();
      context != nullptr &&
      event.GetAccount().GetId() == context->account.GetId()) {
    context->git->Activate();
  }
}

void SideView::OnTreeConnected(FileTreeConnectedEvent &event) {
  event.Skip(); // Other listeners of the notifier may own the request
  const int requestId = event.GetRequestId();
  const auto it = std::find_if(
      m_contexts.begin(), m_contexts.end(), [requestId](const auto &entry) {
        return entry.second.connectRequestId == requestId;
      });
  if (it == m_contexts.end()) {
    return; // Not ours, or the context is gone (and its tree with it)
  }
  Context &context = it->second;
  context.connectRequestId = 0;
  if (!context.tree->FinishConnect(event)) {
    KLOG_WARN() << "Could not connect to " << context.account.GetDisplayName()
                << ": " << event.GetStatus().message();
    context.connectStarted = false; // Tried again when it is shown again
  }
}

void SideView::OnTypesResolved(FileTypesEvent &event) {
  event.Skip();
  // The tree that asked, if it is still there.
  if (FileTreeCtrl *tree = FindTreeByUID(event.GetTreeUID())) {
    tree->ApplyFirstLines(event.GetLines());
  }
}

FileTreeCtrl *SideView::FindTreeByUID(int uid) const {
  for (size_t i = 0; i < m_explorerBook->GetPageCount(); ++i) {
    auto *tree = dynamic_cast<FileTreeCtrl *>(m_explorerBook->GetPage(i));
    if (tree != nullptr && tree->GetUID() == uid) {
      return tree;
    }
  }
  return nullptr;
}

void SideView::OnCloseAllFilesStarted(wxCommandEvent &event) {
  event.Skip();
  m_closingAllFiles = true;
}

void SideView::OnCloseAllFilesEnded(wxCommandEvent &event) {
  event.Skip();
  m_closingAllFiles = false;
}

// A file is showing: the tree of its place shows, and the file is selected in
// it (see FindContextByAccountAndPath()). When no place has the account of the
// file, the tree that shows is used if it is of this machine or of WSL (the
// path is converted between the two). The file is selected only when the file
// explorer is on the screen.
void SideView::OnFileReveal(FileEvent &event) {
  event.Skip();
  // Files are closing one after the other: no file stays to be shown, and the
  // tree has nothing to do for the ones that show on the way.
  if (m_closingAllFiles) {
    return;
  }
  Context *context =
      FindContextByAccountAndPath(event.GetAccount(), event.GetPath());
  if (context == nullptr) {
    context = ShownContext();
  }
  if (context == nullptr) {
    return;
  }
  if (context != ShownContext()) {
    ShowContext(*context);
  }
  wxString path;
  if (m_explorerBook->IsShownOnScreen() &&
      GetTreePath(*context, event.GetAccount(), event.GetPath(), &path)) {
    context->tree->SelectPath(path);
  }
}

SideView::Context *SideView::FindContextByAccountAndPath(const Account &account,
                                                         const wxString &path) {
  // The one that shows, when it is of the account; else the one whose folder
  // holds the file; else any of the account.
  Context *shown = ShownContext();
  if (shown != nullptr && shown->account.GetId() == account.GetId()) {
    return shown;
  }
  Context *first = nullptr;
  for (auto &[key, context] : m_contexts) {
    if (context.account.GetId() != account.GetId()) {
      continue;
    }
    if (context.account.IsInRootDir(path)) {
      return &context;
    }
    if (first == nullptr) {
      first = &context;
    }
  }
  return first;
}

bool SideView::GetTreePath(const Context &context, const Account &account,
                           const wxString &filePath, wxString *path) const {
  if (context.account.GetId() == account.GetId()) {
    *path = filePath;
    return true;
  }
  if (context.account.IsLocalHost() && account.IsWSL()) {
    *path = wsl::ToWindowsPath(account.GetName(), filePath);
    return true;
  }
  return context.account.IsWSL() && account.IsLocalHost() &&
         wsl::ToLinuxPath(context.account.GetName(), filePath, path);
}
