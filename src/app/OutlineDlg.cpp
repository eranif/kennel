#include "OutlineDlg.hpp"

#include "app/DataViewUtils.hpp"
#include "app/PopupStyle.hpp"
#include "core/AppManager.h"

#include <algorithm>
#include <wx/dataview.h>
#include <wx/image.h>
#include <wx/wupdlock.h>

wxDEFINE_EVENT(wxEVT_OUTLINE_DONE, wxCommandEvent);

namespace {
// How many rows Page Up / Page Down move.
constexpr int kPageSize = 10;
// The space in front of the icon for each level of the outline, in DIP.
constexpr int kIndentDip = 12;
} // namespace

OutlineDlg::OutlineDlg(wxWindow *parent, wxEvtHandler *sink,
                       std::vector<LspSymbol> symbols, int caretLine)
    : OutlineDlgBase(parent), m_symbols(std::move(symbols)), m_sink(sink) {
  m_chosen.line = 0;
  dv::StylePageView(m_dvListCtrl);
  m_dvListCtrl->Bind(wxEVT_SIZE, &OutlineDlg::OnListSize, this);
  m_dvListCtrl->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED, &OutlineDlg::OnActivated,
                     this);
  // A symbol is found anywhere in its name or its kind.
  m_typeHelper = std::make_unique<DataViewTypeHelper>(
      m_dvListCtrl, DataViewTypeHelper::SearchMethod::kContains);
  Populate(caretLine);
  wxEvtHandler::AddFilter(this);

  PlaceOver(parent);
  Popup(m_dvListCtrl);
  // A shadow and rounded corners (macOS, Windows), after the window exists.
  StylePopupWindow(this);
}

OutlineDlg::~OutlineDlg() { wxEvtHandler::RemoveFilter(this); }

void OutlineDlg::PlaceOver(const wxWindow *parent) {
  const wxRect parentRect(parent->ClientToScreen(wxPoint(0, 0)),
                          parent->GetClientSize());
  wxRect ourRect(0, 0, parentRect.GetWidth() / 2, parentRect.GetHeight() / 2);
  ourRect = ourRect.CenterIn(parentRect, wxHORIZONTAL);
  ourRect.SetY(parentRect.GetY());
  SetSize(ourRect);
}

wxBitmapBundle OutlineDlg::MakeIndentedIcon(const wxBitmapBundle &icon,
                                            int depth) const {
  // The depth in the outline is empty space in front of the icon, in physical
  // pixels: the bitmap keeps the scale factor of the screen.
  wxImage image = icon.GetBitmapFor(m_dvListCtrl).ConvertToImage();
  const int indent = depth * m_dvListCtrl->FromDIP(kIndentDip);
  image.Resize(wxSize(image.GetWidth() + indent, image.GetHeight()),
               wxPoint(indent, 0));
  wxBitmap bitmap(image);
  bitmap.SetScaleFactor(m_dvListCtrl->GetContentScaleFactor());
  return wxBitmapBundle::FromBitmap(bitmap);
}

wxBitmapBundle OutlineDlg::GetSymbolIcon(const LspSymbol &symbol, int depth) {
  const wxString name = symbol.GetIconName();
  const wxBitmapBundle &icon = AppManager::Get().GetBitmaps().Get(name, false);
  if (depth == 0 || !icon.IsOk()) {
    return icon;
  }
  // Made once for each icon and depth: many symbols share one.
  const auto key = std::make_pair(name, depth);
  auto found = m_indentedIcons.find(key);
  if (found == m_indentedIcons.end()) {
    found = m_indentedIcons.emplace(key, MakeIndentedIcon(icon, depth)).first;
  }
  return found->second;
}

void OutlineDlg::AppendSymbol(size_t index) {
  const LspSymbol &symbol = m_symbols[index];
  const wxBitmapBundle icon = GetSymbolIcon(symbol, symbol.depth);
  wxVector<wxVariant> row;
  row.push_back(wxVariant(wxDataViewIconText(symbol.name, icon)));
  // A detail can have more than one line (a signature): one row each.
  wxString detail = symbol.detail;
  detail.Replace("\n", " ");
  row.push_back(detail);
  row.push_back(symbol.GetKindName());
  m_dvListCtrl->AppendItem(row, static_cast<wxUIntPtr>(index));
}

void OutlineDlg::Populate(int caretLine) {
  wxWindowUpdateLocker locker{m_dvListCtrl};
  m_dvListCtrl->DeleteAllItems();
  for (size_t i = 0; i < m_symbols.size(); ++i) {
    AppendSymbol(i);
  }
  dv::AutoSizeColumns(m_dvListCtrl);
  if (m_dvListCtrl->GetItemCount() > 0) {
    const int row = FindRowAtLine(caretLine);
    m_dvListCtrl->SelectRow(row);
    m_dvListCtrl->EnsureVisible(m_dvListCtrl->RowToItem(row));
  }
}

int OutlineDlg::FindRowAtLine(int line) const {
  // The rows are the symbols, in the order of the file, a child after its
  // parent: the last one that holds the line is the innermost.
  int holding = wxNOT_FOUND;
  int before = wxNOT_FOUND;
  for (size_t i = 0; i < m_symbols.size(); ++i) {
    if (m_symbols[i].HoldsLine(line)) {
      holding = static_cast<int>(i);
    } else if (m_symbols[i].line <= line) {
      before = static_cast<int>(i);
    }
  }
  return holding != wxNOT_FOUND ? holding : std::max(before, 0);
}

const LspSymbol *OutlineDlg::GetSelectedSymbol() const {
  const wxDataViewItem item = m_dvListCtrl->GetSelection();
  if (!item.IsOk()) {
    return nullptr;
  }
  const size_t index = m_dvListCtrl->GetItemData(item);
  return index < m_symbols.size() ? &m_symbols[index] : nullptr;
}

void OutlineDlg::MoveSelection(int delta) {
  const int count = static_cast<int>(m_dvListCtrl->GetItemCount());
  if (count == 0) {
    return;
  }
  int row = m_dvListCtrl->GetSelectedRow();
  row = row == wxNOT_FOUND ? 0 : row + delta;
  row = std::clamp(row, 0, count - 1);
  m_dvListCtrl->SelectRow(row);
  m_dvListCtrl->EnsureVisible(m_dvListCtrl->RowToItem(row));
}

void OutlineDlg::OnActivated(wxDataViewEvent &) { Finish(true); }

void OutlineDlg::OnListSize(wxSizeEvent &event) {
  event.Skip();
  dv::AutoSizeColumns(m_dvListCtrl);
}

int OutlineDlg::GetMoveDelta(int keyCode) const {
  switch (keyCode) {
  case WXK_DOWN:
    return 1;
  case WXK_UP:
    return -1;
  case WXK_PAGEDOWN:
    return kPageSize;
  case WXK_PAGEUP:
    return -kPageSize;
  default:
    return 0;
  }
}

bool OutlineDlg::HandleKey(const wxKeyEvent &key) {
  const int code = key.GetKeyCode();
  if (code == WXK_ESCAPE) {
    Finish(false);
    return true;
  }
  if (code == WXK_RETURN || code == WXK_NUMPAD_ENTER) {
    Finish(true);
    return true;
  }
  const int delta = GetMoveDelta(code);
  if (delta == 0) {
    return false;
  }
  MoveSelection(delta);
  return true;
}

bool OutlineDlg::TypeSearch(const wxKeyEvent &key) {
  const wxChar ch = key.GetUnicodeKey();
  if (ch == WXK_NONE || key.HasModifiers() || wxIscntrl(ch)) {
    return false;
  }
  // The type search listens to the keys of the list.
  wxKeyEvent down(wxEVT_KEY_DOWN, key);
  down.SetEventObject(m_dvListCtrl);
  m_dvListCtrl->GetEventHandler()->ProcessEvent(down);
  return true;
}

int OutlineDlg::FilterEvent(wxEvent &event) {
  if (m_done || event.GetEventType() != wxEVT_CHAR_HOOK) {
    return Event_Skip;
  }
  const auto &key = static_cast<wxKeyEvent &>(event);
  // A character is never typed into the editor under the popup.
  return HandleKey(key) || TypeSearch(key) ? Event_Processed : Event_Skip;
}

void OutlineDlg::Finish(bool accept) {
  if (m_done) {
    return;
  }
  m_done = true;
  if (const LspSymbol *symbol = accept ? GetSelectedSymbol() : nullptr) {
    m_chosen = *symbol;
  }
  // Hides the popup and calls OnDismiss(), which reports the result.
  DismissAndNotify();
}

void OutlineDlg::OnDismiss() {
  // Also called for a click outside of the popup: Finish() was not called then,
  // and nothing was chosen. Only the first call reports and ends the popup.
  m_done = true;
  if (m_reported) {
    return;
  }
  m_reported = true;
  if (m_sink != nullptr) {
    wxCommandEvent event(wxEVT_OUTLINE_DONE);
    event.SetInt(m_chosen.line);
    event.SetExtraLong(m_chosen.column);
    event.SetString(m_chosen.name);
    m_sink->QueueEvent(event.Clone());
  }
  // Destroy later: we may be inside one of our own event handlers. The event
  // above is queued first.
  CallAfter(&OutlineDlg::DestroyPopup);
}

void OutlineDlg::DestroyPopup() { Destroy(); }
