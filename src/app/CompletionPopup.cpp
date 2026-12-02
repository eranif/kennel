#include "CompletionPopup.hpp"

#include "app/DataViewUtils.hpp"
#include "app/PopupStyle.hpp"
#include "core/AppManager.h"

#include <algorithm>
#include <wx/dataview.h>
#include <wx/display.h>
#include <wx/wupdlock.h>

wxDEFINE_EVENT(wxEVT_COMPLETION_POPUP_CHOSEN, wxCommandEvent);

namespace {
// The most rows that show at once.
constexpr int kVisibleRows = 8;
// The width of the popup, in DIP.
constexpr int kWidthDip = 480;
// The space around the list (the border of the sizer of the base class), in
// DIP.
constexpr int kBorderDip = 5;
} // namespace

CompletionPopup::CompletionPopup(wxWindow *parent)
    : CompletionPopupBase(parent) {
  m_dvListCtrl->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,
                     &CompletionPopup::OnActivated, this);
}

CompletionPopup::~CompletionPopup() = default;

void CompletionPopup::SetItems(const std::vector<LspCompletionItem> &items) {
  wxWindowUpdateLocker locker{m_dvListCtrl};
  m_items = items;
  m_dvListCtrl->DeleteAllItems();
  const auto &bitmaps = AppManager::Get().GetBitmaps();
  for (const LspCompletionItem &item : m_items) {
    wxVector<wxVariant> row;
    row.push_back(wxVariant(
        wxDataViewIconText(item.text, bitmaps.Get(item.GetIconName(), false))));
    row.push_back(item.detail);
    m_dvListCtrl->AppendItem(row);
  }
  if (!m_items.empty()) {
    m_dvListCtrl->SelectRow(0);
    m_dvListCtrl->EnsureVisible(m_dvListCtrl->RowToItem(0));
  }
  dv::AutoSizeColumns(m_dvListCtrl);
}

wxSize CompletionPopup::GetBestPopupSize() const {
  const int rows = std::min<int>(GetPageSize(), m_items.size());
  // The rows of the list, and the frame around it.
  const int rowHeight = m_dvListCtrl->GetCharHeight() + FromDIP(8);
  return {FromDIP(kWidthDip), rows * rowHeight + 2 * FromDIP(kBorderDip) + 2};
}

void CompletionPopup::ShowAt(const wxRect &line) {
  const wxSize size = GetBestPopupSize();
  const int index = wxDisplay::GetFromWindow(GetParent());
  const wxRect screen =
      wxDisplay(index == wxNOT_FOUND ? 0 : index).GetClientArea();
  wxPoint where = line.GetBottomLeft() + wxPoint(0, 1);
  if (where.y + size.y > screen.GetBottom()) {
    where.y = line.GetTop() - size.y; // No room under the line
  }
  where.x = std::min(where.x, screen.GetRight() - size.x);
  SetSize(wxRect(where, size));
  Show();
  if (!m_styled) {
    m_styled = true;
    StylePopupWindow(this);
  }
}

void CompletionPopup::MoveSelection(int delta) {
  const int count = static_cast<int>(m_items.size());
  if (count == 0) {
    return;
  }
  const int selected = m_dvListCtrl->GetSelectedRow();
  const int row =
      std::clamp(selected == wxNOT_FOUND ? 0 : selected + delta, 0, count - 1);
  m_dvListCtrl->SelectRow(row);
  m_dvListCtrl->EnsureVisible(m_dvListCtrl->RowToItem(row));
}

const LspCompletionItem *CompletionPopup::GetSelectedItem() const {
  const int row = m_dvListCtrl->GetSelectedRow();
  return row >= 0 && row < static_cast<int>(m_items.size()) ? &m_items[row]
                                                            : nullptr;
}

int CompletionPopup::GetPageSize() const { return kVisibleRows; }

void CompletionPopup::OnActivated(wxDataViewEvent &) {
  wxCommandEvent chosen(wxEVT_COMPLETION_POPUP_CHOSEN);
  chosen.SetEventObject(this);
  GetEventHandler()->AddPendingEvent(chosen);
}
