#include "app/SessionHost.hpp"

#include "GlyphTabArt.h"
#include "ThemeManager.h"
#include "app/FilePage.hpp"
#include "app/MainFrame.h"
#include "app/MainNotebook.hpp"
#include "app/MainView.hpp"
#include "app/SessionPage.hpp"
#include "app/SettingsDlg.hpp"
#include "app/TabPadding.h"
#include "core/AppManager.h"
#include "core/EventNotifier.hpp"
#include "core/Globals.hpp"
#include "core/IManager.h"

#include <algorithm>
#include <wx/aui/auibook.h>
#include <wx/clipbrd.h>
#include <wx/dcbuffer.h>
#include <wx/menu.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/wupdlock.h>

wxDEFINE_EVENT(wxEVT_SESSIONHOST_PAGE_SHOWN, wxCommandEvent);

namespace {
const int kIdCopyPath = wxWindow::NewControlId();
const int kIdCopyNativePath = wxWindow::NewControlId();
const int kIdCloseOtherFiles = wxWindow::NewControlId();
const int kIdRevealInExplorer = wxWindow::NewControlId();
#ifdef __WXMAC__
constexpr int kStyle = wxTAB_TRAVERSAL | wxBORDER_NONE;
#else
constexpr int kStyle = wxTAB_TRAVERSAL | wxBORDER_THEME;
#endif
} // namespace

SessionHost::SessionHost(wxWindow *parent)
    : SessionHostBase(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                      kStyle) {
  CreateBook();
  PrepareTerminalSplitter();
  ApplyPrefs(AppManager::Get().GetPrefs().tabHeight);
  UpdateTabBar();
  BindBookEvents();
  EventNotifier::Get()->Bind(wxEVT_THEME_APPLIED, &SessionHost::OnThemeApplied,
                             this);
  EventNotifier::Get()->Bind(wxEVT_APP_TAB_HEIGHT, &SessionHost::OnTabHeight,
                             this);
}

void SessionHost::CreateBook() {
  // The tabs stay at the top; they can be moved, but not dragged out of the
  // notebook (no wxAUI_NB_TAB_SPLIT). No X on a tab: a middle click closes one,
  // and the bar has one X for the tab that is selected.
  m_book = new wxAuiNotebook(
      GetPagesPanel(), wxID_ANY, wxDefaultPosition, wxDefaultSize,
      wxAUI_NB_TOP | wxAUI_NB_TAB_MOVE | wxAUI_NB_MIDDLE_CLICK_CLOSE |
          wxAUI_NB_WINDOWLIST_BUTTON | wxAUI_NB_SCROLL_BUTTONS);
  GetPagesPanel()->GetSizer()->Add(m_book, wxSizerFlags(1).Expand());
}

void SessionHost::BindBookEvents() {
  m_book->Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSE, &SessionHost::OnPageClose, this);
  m_book->Bind(wxEVT_AUINOTEBOOK_TAB_RIGHT_UP, &SessionHost::OnTabContextMenu,
               this);
  m_book->Bind(wxEVT_AUINOTEBOOK_PAGE_CHANGED, &SessionHost::OnPageChanged,
               this);
  // Runs before the notebook's own handler (OnChildFocusNotebook()), which
  // selects the page that the focus went into; not skipped, so a focus never
  // changes the selected page.
  m_book->Bind(wxEVT_CHILD_FOCUS, &SessionHost::OnChildFocus, this);
}

void SessionHost::PrepareTerminalSplitter() {
  // Closed until it is used.
  GetSplitterTerminal()->Unsplit(GetTerminalPanel());
#ifndef __WXMAC__
  GetSplitterTerminal()->Bind(wxEVT_PAINT, &SessionHost::OnSplitterPaint, this);
  GetSplitterTerminal()->Bind(wxEVT_SPLITTER_SASH_POS_CHANGED,
                              &SessionHost::OnSashChanged, this);
#endif
}

void SessionHost::OnSplitterPaint(wxPaintEvent &) {
  wxAutoBufferedPaintDC dc{GetSplitterTerminal()};
  const auto colour = wxSystemSettings::GetColour(wxSYS_COLOUR_BTNSHADOW);
  dc.SetPen(colour);
  dc.SetBrush(colour);
  dc.DrawRectangle(GetSplitterTerminal()->GetClientRect());
}

void SessionHost::OnSashChanged(wxSplitterEvent &event) {
  event.Skip();
  GetSplitterTerminal()->Refresh();
}

SessionHost *SessionHost::FindHostFrom(const wxWindow *page) {
  for (wxWindow *window = page->GetParent(); window != nullptr;
       window = window->GetParent()) {
    if (auto *host = dynamic_cast<SessionHost *>(window)) {
      return host;
    }
  }
  return nullptr;
}

SessionHost::~SessionHost() {
  EventNotifier::Get()->Unbind(wxEVT_THEME_APPLIED,
                               &SessionHost::OnThemeApplied, this);
  EventNotifier::Get()->Unbind(wxEVT_APP_TAB_HEIGHT, &SessionHost::OnTabHeight,
                               this);
}

wxString SessionHost::GetSessionTabLabel(const SessionPage &page) const {
  // What the program of the terminal says. It sets the text: a new line or
  // another control character would draw badly in a tab.
  wxString title = page.GetTerminalTitle();
  for (wxString::iterator it = title.begin(); it != title.end(); ++it) {
    if (*it < 0x20 || *it == 0x7f) {
      *it = ' ';
    }
  }
  if (!title.Trim(true).Trim(false).empty()) {
    return title;
  }
  const Session &session = page.GetSession();
  if (session.plainTerminal || session.agentName.empty()) {
    return _("Terminal");
  }
  return session.agentName;
}

wxWindow *SessionHost::GetPageParent() const { return m_book; }

void SessionHost::MarkClosing() { m_closing = true; }

bool SessionHost::IsClosing() const { return m_closing; }

void SessionHost::AddSessionPage(SessionPage *page) {
  const wxString label = GetSessionTabLabel(*page);
  m_book->AddPage(page, label, /*select=*/false);
  m_book->SetPageToolTip(m_book->FindPage(page), label);
  UpdateTabBar();
  if (page->GetSession().terminalPane) {
    // After the page is in the main notebook.
    CallAfter(&SessionHost::RestoreTerminalPane);
  }
}

void SessionHost::UpdateSessionTab() {
  const SessionPage *page = GetSessionPage();
  const int index = page != nullptr ? m_book->FindPage(page) : wxNOT_FOUND;
  if (index == wxNOT_FOUND) {
    return;
  }
  const wxString label = GetSessionTabLabel(*page);
  if (m_book->GetPageText(static_cast<size_t>(index)) != label) {
    m_book->SetPageText(static_cast<size_t>(index), label);
    // A fixed width tab can cut the title; the tooltip shows all of it.
    m_book->SetPageToolTip(static_cast<size_t>(index), label);
  }
}

void SessionHost::SetSessionIcon(const wxBitmapBundle &icon) {
  const SessionPage *page = GetSessionPage();
  const int index = page != nullptr ? m_book->FindPage(page) : wxNOT_FOUND;
  if (index != wxNOT_FOUND) {
    m_book->SetPageBitmap(static_cast<size_t>(index), icon);
  }
}

SessionPage *SessionHost::GetSessionPage() const {
  for (size_t i = 0; i < m_book->GetPageCount(); ++i) {
    if (auto *session = dynamic_cast<SessionPage *>(m_book->GetPage(i))) {
      return session;
    }
  }
  return nullptr;
}

bool SessionHost::OwnsFile(const Account &account, const wxString &path) const {
  const SessionPage *session = GetSessionPage();
  if (session == nullptr) {
    return false;
  }
  const Account owner = session->GetAccount();
  return owner.GetId() == account.GetId() && owner.IsInRootDir(path);
}

std::vector<FilePage *> SessionHost::GetFiles() const {
  std::vector<FilePage *> files;
  for (size_t i = 0; i < m_book->GetPageCount(); ++i) {
    if (auto *file = dynamic_cast<FilePage *>(m_book->GetPage(i))) {
      files.push_back(file);
    }
  }
  return files;
}

std::vector<wxWindow *> SessionHost::GetPages() const {
  std::vector<wxWindow *> pages;
  for (size_t i = 0; i < m_book->GetPageCount(); ++i) {
    pages.push_back(m_book->GetPage(i));
  }
  return pages;
}

wxWindow *SessionHost::GetCurrentPage() const {
  return m_book->GetCurrentPage();
}

void SessionHost::SelectPage(const wxWindow *page) {
  const int index = m_book->FindPage(page);
  if (index != wxNOT_FOUND && index != m_book->GetSelection()) {
    m_book->ChangeSelection(index); // sends no event
  }
}

void SessionHost::AddFile(FilePage *file) {
  InsertFile(file, m_book->GetPageCount());
}

void SessionHost::InsertFile(FilePage *file, size_t index) {
  wxWindowUpdateLocker locker{m_book};

  index = std::min(index, m_book->GetPageCount());
  m_book->InsertPage(index, file, file->GetTabLabel(), /*select=*/false);
  UpdateFileTab(file);
  UpdateTabBar();
}

void SessionHost::UpdateFileTab(const FilePage *file) {
  const int index = m_book->FindPage(file);
  if (index == wxNOT_FOUND) {
    return;
  }
  m_book->SetPageText(index, file->GetTabLabel());
  m_book->SetPageBitmap(index, file->GetTabIcon());
  // A fixed width tab can cut the title; the tooltip shows all of it.
  m_book->SetPageToolTip(index, file->GetPath());
}

void SessionHost::RemoveFile(FilePage *file) {
  const int index = m_book->FindPage(file);
  if (index == wxNOT_FOUND) {
    return;
  }
  // A tab that goes while it shows would make the book show another one, and
  // report it.
  if (index == m_book->GetSelection()) {
    SelectPage(GetSessionPage());
  }
  m_book->DeletePage(m_book->FindPage(file)); // destroys the page
  UpdateTabBar();
}

void SessionHost::OnTabContextMenu(wxAuiNotebookEvent &event) {
  const int index = event.GetSelection();
  if (index == wxNOT_FOUND ||
      static_cast<size_t>(index) >= m_book->GetPageCount()) {
    return;
  }
  const auto *file = dynamic_cast<const FilePage *>(
      m_book->GetPage(static_cast<size_t>(index)));
  if (file != nullptr) {
    ShowFileMenu(*file);
  }
}

void SessionHost::ShowFileMenu(const FilePage &file) {
  // The ID and the paths, not the page: the menu runs events, and the page may
  // be gone.
  const FilePageUID uid = file.GetEditorUID();
  const wxString path = file.GetAccountPath();
  const wxString nativePath = file.GetPath();
  wxMenu menu;
  AppendCloseItems(menu);
  menu.AppendSeparator();
  AppendCopyItems(menu, file);
  const Account account = file.GetAccount();
  const int chosen = m_book->GetPopupMenuSelectionFromUser(menu);
  if (chosen == kIdRevealInExplorer) {
    RevealInExplorer(account, path);
    return;
  }
  RunFileMenuChoice(chosen, uid, path, nativePath);
}

void SessionHost::AppendCloseItems(wxMenu &menu) const {
  menu.Append(wxID_CLOSE, _("Close"));
  menu.AppendSeparator();
  menu.Append(kIdCloseOtherFiles, _("Close Other Files"))
      ->Enable(GetFiles().size() > 1);
  menu.Append(wxID_CLOSE_ALL, _("Close All Files"));
}

void SessionHost::AppendCopyItems(wxMenu &menu, const FilePage &file) const {
  const bool hasPath = !file.IsUntitled();
  menu.Append(kIdRevealInExplorer, _("Reveal In File Explorer"))
      ->Enable(hasPath);
  menu.Append(kIdCopyPath, _("Copy Path"))->Enable(hasPath);
  // The path of a file of WSL is a Linux path; the share of the distribution
  // is the path that a Windows program uses.
  if (file.GetAccount().IsWSL()) {
    menu.Append(kIdCopyNativePath, _("Copy Windows Path"))->Enable(hasPath);
  }
}

void SessionHost::RunFileMenuChoice(int chosen, FilePageUID uid,
                                    const wxString &path,
                                    const wxString &nativePath) {
  if (chosen == kIdCopyPath) {
    CopyToClipboard(path);
  } else if (chosen == kIdCopyNativePath) {
    CopyToClipboard(nativePath);
  } else {
    RunCloseChoice(chosen, uid);
  }
}

void SessionHost::RunCloseChoice(int chosen, FilePageUID uid) const {
  IManager *manager = GetKennelManager();
  const SessionPage *session = GetSessionPage();
  if (manager == nullptr || session == nullptr) {
    return;
  }
  if (chosen == wxID_CLOSE) {
    manager->ScheduleEditorClose(uid);
  } else if (chosen == wxID_CLOSE_ALL) {
    manager->ScheduleCloseSessionEditors(session->GetSessionUID(), 0);
  } else if (chosen == kIdCloseOtherFiles) {
    manager->ScheduleCloseSessionEditors(session->GetSessionUID(), uid);
  }
}

void SessionHost::RevealInExplorer(const Account &account,
                                   const wxString &path) {
  FileEvent event(wxEVT_FILE_REVEAL_REQUESTED);
  event.SetPath(path);
  event.SetAccount(account);
  EventNotifier::Get()->AddPendingEvent(event);
}

void SessionHost::CopyToClipboard(const wxString &text) {
  if (wxTheClipboard->Open()) {
    wxTheClipboard->SetData(new wxTextDataObject(text));
    wxTheClipboard->Close();
  }
}

void SessionHost::OnChildFocus(wxChildFocusEvent &event) {
  wxUnusedVar(event); // See the constructor
}

void SessionHost::OnPageChanged(wxAuiNotebookEvent &event) {
  event.Skip();
  const int index = event.GetSelection();
  if (index == wxNOT_FOUND ||
      static_cast<size_t>(index) >= m_book->GetPageCount()) {
    return;
  }
  wxCommandEvent shown(wxEVT_SESSIONHOST_PAGE_SHOWN, GetId());
  shown.SetEventObject(m_book->GetPage(static_cast<size_t>(index)));
  GetEventHandler()->ProcessEvent(shown);
}

void SessionHost::SetFocus() {
  if (wxWindow *page = m_book->GetCurrentPage()) {
    page->SetFocus();
    return;
  }
  wxPanel::SetFocus();
}

bool SessionHost::CanToggleTerminalPane() const {
  const SessionPage *session = GetSessionPage();
  return session != nullptr && session->CanToggleTerminalPane();
}

void SessionHost::ToggleTerminalPane() {
  if (!CanToggleTerminalPane()) {
    return;
  }
  const bool shown =
      GetTerminalPage() != nullptr && GetSplitterTerminal()->IsSplit();
  SetTerminalPane(!shown, /*focus=*/true);
}

SessionPage *SessionHost::GetTerminalPage() const {
  for (wxWindow *child : m_terminalPanel->GetChildren()) {
    if (auto *page = dynamic_cast<SessionPage *>(child)) {
      return page;
    }
  }
  return nullptr;
}

SessionPage *SessionHost::FindFocusedTerminalPage() const {
  SessionPage *page = GetTerminalPage();
  wxWindow *focus = wxWindow::FindFocus();
  const bool inside = page != nullptr && focus != nullptr &&
                      (focus == page || page->IsDescendant(focus));
  return inside ? page : nullptr;
}

void SessionHost::RestoreTerminalPane() {
  const SessionPage *session = GetSessionPage();
  if (session != nullptr && session->CanToggleTerminalPane()) {
    SetTerminalPane(session->GetSession().terminalPaneShown, /*focus=*/false);
  }
}

void SessionHost::SetTerminalPane(bool shown, bool focus) {
  ShowTerminalPanel(shown);
  if (GetTerminalPage() == nullptr) {
    if (shown) {
      // Deferred: the pane has its size once the window has laid it out.
      CallAfter(&SessionHost::CreateTerminalPage, focus);
    } else {
      CreateTerminalPage(/*focus=*/false);
    }
    return;
  }
  if (focus) {
    FocusTerminalPane(shown);
  }
  SaveTerminalPane();
}

void SessionHost::ShowTerminalPanel(bool shown) {
  wxSplitterWindow *splitter = GetSplitterTerminal();
  if (shown && !splitter->IsSplit()) {
    // Half each: the default position is the one of the last unsplit.
    splitter->SplitHorizontally(
        GetPagesPanel(), GetTerminalPanel(),
        (splitter->GetClientSize().y - splitter->GetSashSize()) / 2);
    GetTerminalPanel()->Layout();
  } else if (!shown && splitter->IsSplit()) {
    splitter->Unsplit(GetTerminalPanel());
  }
}

void SessionHost::CreateTerminalPage(bool focus) {
  SessionPage *session = GetSessionPage();
  if (session == nullptr || GetTerminalPage() != nullptr) {
    return; // Asked twice before the first one ran
  }
  SessionPage *page = session->Clone(GetTerminalPanel());
  if (page->GetTerminal() == nullptr) {
    // The terminal could not be made: no empty page in the pane.
    page->Destroy();
    ShowTerminalPanel(false);
    SaveTerminalPane();
    return;
  }
  AddTerminalPage(page, focus);
}

void SessionHost::AddTerminalPage(SessionPage *page, bool focus) {
  GetTerminalPanel()->GetSizer()->Add(page, wxSizerFlags(1).Expand());
  GetTerminalPanel()->Layout();
  if (focus && GetSplitterTerminal()->IsSplit()) {
    page->SetFocus();
  }
  SaveTerminalPane();
}

void SessionHost::CloseTerminalPage() {
  SessionPage *page = GetTerminalPage();
  if (page == nullptr) {
    return;
  }
  ShowTerminalPanel(false);
  page->Destroy();
  FocusCurrentPage();
  SaveTerminalPane();
}

void SessionHost::FocusTerminalPane(bool shown) {
  if (!shown) {
    FocusCurrentPage();
  } else if (SessionPage *page = GetTerminalPage()) {
    page->SetFocus();
  }
}

void SessionHost::FocusCurrentPage() {
  if (!IsShownOnScreen()) {
    return; // The focus stays in the session that the user is in
  }
  if (auto *file = dynamic_cast<FilePage *>(GetCurrentPage())) {
    file->FocusEditor();
  } else {
    SetFocus();
  }
}

void SessionHost::SaveTerminalPane() {
  if (SessionPage *session = GetSessionPage()) {
    const bool has = GetTerminalPage() != nullptr;
    session->SaveTerminalPaneState(has,
                                   has && GetSplitterTerminal()->IsSplit());
  }
}

void SessionHost::ColourTerminalPane(const wxColour &colour) {
  for (wxWindow *window : {static_cast<wxWindow *>(GetTerminalPanel()),
                           static_cast<wxWindow *>(GetSplitterTerminal())}) {
    window->SetBackgroundColour(colour);
    window->Refresh();
  }
}

void SessionHost::UpdateTabBar() {
  // 0 hides the bar, -1 gives it the height of its tabs.
  m_book->SetTabCtrlHeight(GetFiles().empty() ? 0 : -1);
}

std::optional<wxString> SessionHost::GetSelectedText() const {
  if (const SessionPage *pane = FindFocusedTerminalPage()) {
    return pane->GetSelectedText();
  }
  auto *curpage = GetCurrentPage();
  if (curpage == nullptr) {
    return std::nullopt;
  }
  if (auto *filepage = dynamic_cast<FilePage *>(curpage); filepage != nullptr) {
    return filepage->GetSelection();
  }
  if (auto *sessionPage = GetSessionPage(); sessionPage == curpage) {
    // The session is selected: the text of its terminal.
    return sessionPage->GetSelectedText();
  }
  return std::nullopt;
}

void SessionHost::ApplyPrefs(TabHeight height) {
  const auto &prefs = AppManager::Get().GetPrefs();
  const auto theme = ThemeManager::Get().ActiveTheme().value_or(
      wxSystemSettings::GetAppearance().IsDark()
          ? wxTerminalTheme::MakeDarkTheme()
          : wxTerminalTheme::MakeLightTheme());
  auto *art = new GlyphTabArt(theme);
  art->SetOutlineColour(
      SettingsDlg::GetTabOutlineColourOf(theme, prefs.tabOutlineColour));
  art->SetPaddingY(TabPaddingOf(height));
  // The notebook takes the art and owns it.
  m_book->SetArtProvider(art);
  m_book->Refresh();
  ColourTerminalPane(theme.bg);
}

void SessionHost::OnThemeApplied(wxCommandEvent &event) {
  event.Skip();
  ApplyPrefs(AppManager::Get().GetPrefs().tabHeight);
}

void SessionHost::OnTabHeight(wxCommandEvent &event) {
  event.Skip(); // The other notebooks show it too
  // The tab frames of the notebook hold copies of its art: a new art for each
  // change, as for the theme.
  ApplyPrefs(static_cast<TabHeight>(event.GetInt()));
}

void SessionHost::OnPageClose(wxAuiNotebookEvent &event) {
  // The notebook never closes a page by itself: a file is closed by the main
  // notebook (it asks Save / Discard / Cancel), a session is not closed here.
  event.Veto();
  const int index = event.GetSelection();
  if (index == wxNOT_FOUND) {
    return;
  }
  wxWindow *page = m_book->GetPage(static_cast<size_t>(index));
  if (const auto *file = dynamic_cast<FilePage *>(page)) {
    // Deferred: leave the handler of the tab first (a dialog may be shown).
    GetMainView()->GetSessionsBook()->CallAfter(&MainNotebook::CloseFileByKey,
                                                file->GetKey());
  } else {
    GetMainFrame()->SetActivityText(
        _("Close the session from its tab in the top bar"));
  }
}
