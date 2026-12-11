#include "app/GlyphBookAdapter.h"

#include "GlyphBook.h"
#include "ThemeManager.h"
#include "app/SettingsDlg.hpp"
#include "app/TabPadding.h"
#include "core/UiPrefs.h"

#include <algorithm>
#include <wx/settings.h>

wxDEFINE_EVENT(wxEVT_BOOK_TAB_CLOSE_REQUESTED, wxNotifyEvent);
wxDEFINE_EVENT(wxEVT_BOOK_TAB_CONTEXT_MENU, wxCommandEvent);
wxDEFINE_EVENT(wxEVT_BOOK_BAR_CONTEXT_MENU, wxCommandEvent);

GlyphBookAdapter::GlyphBookAdapter(wxWindow *parent, bool transparentTabBar)
    : m_book(new GlyphBook(
          parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
          wxAUI_NB_CLOSE_ON_ACTIVE_TAB | wxAUI_NB_TAB_MOVE |
              wxAUI_NB_MIDDLE_CLICK_CLOSE | wxAUI_NB_CLOSE_ON_ALL_TABS |
              wxAUI_NB_SCROLL_BUTTONS | wxAUI_NB_TAB_FIXED_WIDTH |
              wxAUI_NB_RIGHT | wxBORDER_NONE,
          wxS("GlyphBook"), transparentTabBar)) {
  m_book->GetTabBar()->SetCursor(wxCURSOR_HAND);
  BindEvents();
}

void GlyphBookAdapter::BindEvents() {
  m_book->Bind(wxEVT_GLYPHBOOK_PAGE_CLOSE, &GlyphBookAdapter::OnPageClose,
               this);
  m_book->Bind(wxEVT_GLYPHBOOK_TAB_CONTEXT_MENU,
               &GlyphBookAdapter::OnTabContextMenu, this);
  m_book->Bind(wxEVT_GLYPHBOOK_BAR_CONTEXT_MENU,
               &GlyphBookAdapter::OnBarContextMenu, this);
}

GlyphBookAdapter::~GlyphBookAdapter() {
  m_book->Unbind(wxEVT_GLYPHBOOK_PAGE_CLOSE, &GlyphBookAdapter::OnPageClose,
                 this);
  m_book->Unbind(wxEVT_GLYPHBOOK_TAB_CONTEXT_MENU,
                 &GlyphBookAdapter::OnTabContextMenu, this);
  m_book->Unbind(wxEVT_GLYPHBOOK_BAR_CONTEXT_MENU,
                 &GlyphBookAdapter::OnBarContextMenu, this);
}

void GlyphBookAdapter::OnPageClose(GlyphBookEvent &event) {
  wxNotifyEvent request(wxEVT_BOOK_TAB_CLOSE_REQUESTED, m_book->GetId());
  request.StopPropagation();
  request.SetEventObject(m_book);
  request.SetInt(event.GetSelection());
  m_book->ProcessWindowEvent(request);
  if (!request.IsAllowed()) {
    event.Veto();
  }
}

void GlyphBookAdapter::OnTabContextMenu(GlyphBookEvent &event) {
  wxCommandEvent request(wxEVT_BOOK_TAB_CONTEXT_MENU, m_book->GetId());
  request.StopPropagation();
  request.SetEventObject(m_book);
  request.SetInt(event.GetSelection());
  m_book->ProcessWindowEvent(request);
}

void GlyphBookAdapter::OnBarContextMenu(GlyphBookEvent &event) {
  wxCommandEvent request(wxEVT_BOOK_BAR_CONTEXT_MENU, m_book->GetId());
  request.StopPropagation();
  request.SetEventObject(m_book);
  request.SetInt(event.GetSelection());
  m_book->ProcessWindowEvent(request);
}

wxWindow *GlyphBookAdapter::GetWindow() const { return m_book; }

bool GlyphBookAdapter::AddPage(wxWindow *page, const wxString &title) {
  return m_book->AddPage(page, title, false);
}

bool GlyphBookAdapter::DeletePage(size_t page) {
  return m_book->DeletePage(page);
}

bool GlyphBookAdapter::DeleteAllPages() { return m_book->DeleteAllPages(); }

size_t GlyphBookAdapter::GetPageCount() const { return m_book->GetPageCount(); }

wxWindow *GlyphBookAdapter::GetPage(size_t page) const {
  return m_book->GetPage(page);
}

wxWindow *GlyphBookAdapter::GetCurrentPage() const {
  return m_book->GetCurrentPage();
}

int GlyphBookAdapter::FindPage(const wxWindow *page) const {
  return m_book->FindPage(page);
}

int GlyphBookAdapter::ChangeSelection(size_t page) {
  return m_book->ChangeSelection(page);
}

void GlyphBookAdapter::MovePage(size_t page, size_t position) {
  m_book->GetTabBar()->Move(page, position);
}

wxString GlyphBookAdapter::GetPageText(size_t page) const {
  return m_book->GetPageText(page);
}

bool GlyphBookAdapter::SetPageText(size_t page, const wxString &text) {
  return m_book->SetPageText(page, text);
}

bool GlyphBookAdapter::SetPageToolTip(size_t page, const wxString &text) {
  return m_book->SetPageToolTip(page, text);
}

wxBitmap GlyphBookAdapter::GetPageBitmap(size_t page) const {
  return m_book->GetPageBitmap(page);
}

bool GlyphBookAdapter::SetPageBitmap(size_t page,
                                     const wxBitmapBundle &bitmap) {
  return m_book->SetPageBitmap(page, bitmap);
}

int GlyphBookAdapter::AddPageToNewGroup(size_t page, const wxString &name) {
  return m_book->AddPageToNewGroup(page, name, GetFreeGroupColour());
}

bool GlyphBookAdapter::AddPageToGroup(size_t page, int group) {
  return m_book->AddPageToGroup(page, group);
}

void GlyphBookAdapter::Ungroup(int group) { m_book->Ungroup(group); }

std::vector<int> GlyphBookAdapter::GetGroups() const {
  return m_book->GetGroups();
}

wxString GlyphBookAdapter::GetGroupName(int group) const {
  return m_book->GetGroupName(group);
}

void GlyphBookAdapter::SetGroupName(int group, const wxString &name) {
  m_book->SetGroupName(group, name);
}

bool GlyphBookAdapter::AreGroupsShown() const {
  return m_book->AreGroupsShown();
}

bool GlyphBookAdapter::IsGroupCollapsed(int group) const {
  return m_book->IsGroupCollapsed(group);
}

bool GlyphBookAdapter::IsSelectedInGroup(int group) const {
  return m_book->IsSelectedInGroup(group);
}

bool GlyphBookAdapter::SetGroupCollapsed(int group, bool collapsed) {
  return m_book->SetGroupCollapsed(group, collapsed);
}

void GlyphBookAdapter::SetTabPosition(wxDirection position) {
  m_book->SetTabPosition(position);
}

void GlyphBookAdapter::SendSizeEvent() { m_book->SendSizeEvent(); }

void GlyphBookAdapter::SetTabHeight(TabHeight height) {
  m_book->SetTabPaddingY(TabPaddingOf(height));
  m_book->Refresh();
}

wxColour GlyphBookAdapter::GetFreeGroupColour() const {
  std::vector<wxColour> used;
  for (const int group : GetGroups()) {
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

void GlyphBookAdapter::ApplyAppearance(const UiPrefs &prefs) {
  const auto theme = ThemeManager::Get().ActiveTheme().value_or(
      wxSystemSettings::GetAppearance().IsDark()
          ? wxTerminalTheme::MakeDarkTheme()
          : wxTerminalTheme::MakeLightTheme());
  m_book->SetBackgroundColour(theme.bg);
  m_book->SetTheme(
      theme, SettingsDlg::GetTabOutlineColourOf(theme, prefs.tabOutlineColour));
  SetCloseButtons(prefs.tabHasCloseButton);
  SetTabPosition(prefs.tabPosition);
  SetTabHeight(prefs.tabHeight);
}

void GlyphBookAdapter::SetCloseButtons(bool show) {
  auto flags = m_book->GetWindowStyleFlag();
  if (show) {
    flags |= wxAUI_NB_CLOSE_ON_ALL_TABS;
  } else {
    flags &= ~(wxAUI_NB_CLOSE_ON_ALL_TABS | wxAUI_NB_CLOSE_ON_ACTIVE_TAB);
  }
  m_book->SetWindowStyleFlag(flags);
}
