#include "app/SessionHost.hpp"

#include "GlyphTabArt.h"
#include "ThemeManager.h"
#include "app/FilePage.hpp"
#include "app/MainFrame.h"
#include "app/SessionPage.hpp"
#include "app/SettingsDlg.hpp"
#include "app/TabPadding.h"
#include "core/AppManager.h"
#include "core/EventNotifier.hpp"

#include <wx/aui/auibook.h>
#include <wx/settings.h>
#include <wx/sizer.h>

SessionHost::SessionHost(wxWindow *parent) : wxPanel(parent) {
  SetSizer(new wxBoxSizer(wxVERTICAL));
  // The tabs stay at the top; they can be moved, but not dragged out of the
  // notebook (no wxAUI_NB_TAB_SPLIT). No X on a tab: a middle click closes one,
  // and the bar has one X for the tab that is selected.
  m_book = new wxAuiNotebook(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                             wxAUI_NB_TOP | wxAUI_NB_TAB_MOVE |
                                 wxAUI_NB_MIDDLE_CLICK_CLOSE |
                                 wxAUI_NB_CLOSE_BUTTON | wxBORDER_NONE);
  GetSizer()->Add(m_book, wxSizerFlags(1).Expand());
  ApplyPrefs(AppManager::Get().GetPrefs().tabHeight);
  UpdateTabBar();

  m_book->Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSE, &SessionHost::OnPageClose, this);
  EventNotifier::Get()->Bind(wxEVT_THEME_APPLIED, &SessionHost::OnThemeApplied,
                             this);
  EventNotifier::Get()->Bind(wxEVT_APP_TAB_HEIGHT, &SessionHost::OnTabHeight,
                             this);
}

SessionHost::~SessionHost() {
  EventNotifier::Get()->Unbind(wxEVT_THEME_APPLIED,
                               &SessionHost::OnThemeApplied, this);
  EventNotifier::Get()->Unbind(wxEVT_APP_TAB_HEIGHT, &SessionHost::OnTabHeight,
                               this);
}

wxString SessionHost::GetSessionTabLabel(const SessionPage &page) const {
  const Session &session = page.GetSession();
  if (session.plainTerminal || session.agentName.empty()) {
    return _("Terminal");
  }
  return session.agentName;
}

wxWindow *SessionHost::GetPageParent() const { return m_book; }

void SessionHost::AddSessionPage(SessionPage *page) {
  m_book->AddPage(page, GetSessionTabLabel(*page), /*select=*/true);
  UpdateTabBar();
}

SessionPage *SessionHost::GetSessionPage() const {
  for (size_t i = 0; i < m_book->GetPageCount(); ++i) {
    if (auto *session = dynamic_cast<SessionPage *>(m_book->GetPage(i))) {
      return session;
    }
  }
  return nullptr;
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

void SessionHost::SetFocus() {
  if (wxWindow *page = m_book->GetCurrentPage()) {
    page->SetFocus();
    return;
  }
  wxPanel::SetFocus();
}

void SessionHost::UpdateTabBar() {
  // 0 hides the bar, -1 gives it the height of its tabs.
  m_book->SetTabCtrlHeight(GetFiles().empty() ? 0 : -1);
}

void SessionHost::ApplyPrefs(TabHeight height) {
  const auto &prefs = AppManager::Get().GetPrefs();
  const auto theme = ThemeManager::Get().ActiveTheme().value_or(
      wxSystemSettings::GetAppearance().IsDark()
          ? wxTerminalTheme::MakeDarkTheme()
          : wxTerminalTheme::MakeLightTheme());
  auto *art = new GlyphTabArt(theme, GlyphTabPainter::Style::Browser);
  art->SetOutlineColour(
      SettingsDlg::GetTabOutlineColourOf(theme, prefs.tabOutlineColour));
  art->SetPaddingY(TabPaddingOf(height));
  // The notebook takes the art and owns it.
  m_book->SetArtProvider(art);
  m_book->Refresh();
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
  const int index = event.GetSelection();
  if (index == wxNOT_FOUND ||
      dynamic_cast<SessionPage *>(m_book->GetPage(index)) == nullptr) {
    event.Skip();
    return;
  }
  event.Veto();
  GetMainFrame()->SetActivityText(
      _("Close the session from its tab in the top bar"));
}
