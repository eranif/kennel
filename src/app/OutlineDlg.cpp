#include "OutlineDlg.hpp"

#include "app/DataViewUtils.hpp"
#include "app/PopupStyle.hpp"
#include "core/AppManager.h"

#include <algorithm>
#include <wx/dataview.h>
#include <wx/image.h>
#include <wx/tokenzr.h>
#include <wx/wupdlock.h>

wxDEFINE_EVENT(wxEVT_OUTLINE_DONE, wxCommandEvent);

namespace {
// How many rows Page Up / Page Down move.
constexpr int kPageSize = 10;
// The space in front of the icon for each level of the outline, in DIP.
constexpr int kIndentDip = 12;
} // namespace

OutlineDlg::OutlineDlg(wxWindow *parent, wxEvtHandler *sink,
                       std::vector<LspSymbol> symbols)
    : OutlineDlgBase(parent), m_symbols(std::move(symbols)), m_sink(sink) {
  m_chosen.line = 0;
  dv::StylePageView(m_dvListCtrl);
  m_dvListCtrl->Bind(wxEVT_SIZE, &OutlineDlg::OnListSize, this);
  m_dvListCtrl->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED, &OutlineDlg::OnActivated,
                     this);
  m_searchCtrl->SetDescriptiveText(_("Type to search..."));
  m_searchCtrl->Bind(wxEVT_TEXT, &OutlineDlg::OnText, this);
  Populate();
  wxEvtHandler::AddFilter(this);

  PlaceOver(parent);
  Popup(m_searchCtrl);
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

wxArrayString OutlineDlg::GetFilterWords() const {
  wxArrayString words;
  wxStringTokenizer tokenizer(m_searchCtrl->GetValue().Lower());
  while (tokenizer.HasMoreTokens()) {
    words.Add(tokenizer.GetNextToken());
  }
  return words;
}

bool OutlineDlg::IsMatch(const LspSymbol &symbol,
                         const wxArrayString &words) const {
  const wxString text = (symbol.name + " " + symbol.GetKindName()).Lower();
  return std::all_of(words.begin(), words.end(), [&text](const wxString &word) {
    return text.Contains(word);
  });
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
  // Made once for each icon and depth: the list is filled again at every key.
  const auto key = std::make_pair(name, depth);
  auto found = m_indentedIcons.find(key);
  if (found == m_indentedIcons.end()) {
    found = m_indentedIcons.emplace(key, MakeIndentedIcon(icon, depth)).first;
  }
  return found->second;
}

void OutlineDlg::AppendSymbol(size_t index, bool indented) {
  const LspSymbol &symbol = m_symbols[index];
  // A symbol whose parent is hidden by the filter would hang from nothing.
  const wxBitmapBundle icon =
      GetSymbolIcon(symbol, indented ? symbol.depth : 0);
  wxVector<wxVariant> row;
  row.push_back(wxVariant(wxDataViewIconText(symbol.name, icon)));
  row.push_back(symbol.GetKindName());
  m_dvListCtrl->AppendItem(row, static_cast<wxUIntPtr>(index));
}

void OutlineDlg::Populate() {
  wxWindowUpdateLocker locker{m_dvListCtrl};
  m_dvListCtrl->DeleteAllItems();
  const wxArrayString words = GetFilterWords();
  for (size_t i = 0; i < m_symbols.size(); ++i) {
    if (IsMatch(m_symbols[i], words)) {
      AppendSymbol(i, words.IsEmpty());
    }
  }
  if (m_dvListCtrl->GetItemCount() > 0) {
    m_dvListCtrl->SelectRow(0);
  }
  dv::AutoSizeColumns(m_dvListCtrl);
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

void OutlineDlg::OnText(wxCommandEvent &) { Populate(); }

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

int OutlineDlg::FilterEvent(wxEvent &event) {
  if (m_done || event.GetEventType() != wxEVT_CHAR_HOOK) {
    return Event_Skip;
  }
  return HandleKey(static_cast<wxKeyEvent &>(event)) ? Event_Processed
                                                     : Event_Skip;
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
    m_sink->QueueEvent(event.Clone());
  }
  // Destroy later: we may be inside one of our own event handlers. The event
  // above is queued first.
  CallAfter(&OutlineDlg::DestroyPopup);
}

void OutlineDlg::DestroyPopup() { Destroy(); }
