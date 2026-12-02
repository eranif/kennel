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
#ifdef __WXMAC__
constexpr long kDialogStyle = 0;
#else
constexpr long kDialogStyle = wxCAPTION;
#endif
} // namespace

OutlineDlg::OutlineDlg(wxWindow *parent, wxEvtHandler *sink,
                       std::vector<LspSymbol> symbols, int caretLine)
    : OutlineDlgBase(parent, wxID_ANY, _("Document Outline"), wxDefaultPosition,
                     wxDefaultSize, kDialogStyle),
      m_symbols(std::move(symbols)), m_sink(sink) {
  StyleControls();
  BindEvents();
  FillList();
  ShowRow(FindRowAtLine(caretLine));
  PlaceOver(parent);
  Show();
  // A shadow and rounded corners (macOS, Windows), after it is shown.
  StylePopupWindow(this);
  m_searchCtrl->SetFocus();
}

void OutlineDlg::StyleControls() {
  dv::StylePageView(m_dvListCtrl);
  m_searchCtrl->SetDescriptiveText(_("Type to search..."));
}

void OutlineDlg::BindEvents() {
  m_dvListCtrl->Bind(wxEVT_SIZE, &OutlineDlg::OnListSize, this);
  m_dvListCtrl->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED, &OutlineDlg::OnActivated,
                     this);
  m_searchCtrl->Bind(wxEVT_TEXT, &OutlineDlg::OnText, this);
  // The keys of the search box: the dialog has no buttons to take them.
  Bind(wxEVT_CHAR_HOOK, &OutlineDlg::OnCharHook, this);
  Bind(wxEVT_ACTIVATE, &OutlineDlg::OnActivate, this);
  Bind(wxEVT_CLOSE_WINDOW, &OutlineDlg::OnClose, this);
}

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

void OutlineDlg::AppendSymbol(size_t index, int depth) {
  const LspSymbol &symbol = m_symbols[index];
  const wxBitmapBundle icon = GetSymbolIcon(symbol, depth);
  wxVector<wxVariant> row;
  row.push_back(wxVariant(wxDataViewIconText(symbol.name, icon)));
  // A detail can have more than one line (a signature): one row each.
  wxString detail = symbol.detail;
  detail.Replace("\n", " ");
  row.push_back(detail);
  row.push_back(symbol.GetKindName());
  m_dvListCtrl->AppendItem(row, static_cast<wxUIntPtr>(index));
}

wxArrayString OutlineDlg::GetPatterns() const {
  return wxStringTokenize(m_searchCtrl->GetValue().Lower(), " ",
                          wxTOKEN_STRTOK);
}

void OutlineDlg::FillList() {
  const wxArrayString patterns = GetPatterns();
  wxWindowUpdateLocker locker{m_dvListCtrl};
  m_dvListCtrl->DeleteAllItems();
  for (size_t i = 0; i < m_symbols.size(); ++i) {
    if (m_symbols[i].Matches(patterns)) {
      // A search gives a flat list: the parents of a row may not be in it.
      AppendSymbol(i, patterns.empty() ? m_symbols[i].depth : 0);
    }
  }
  dv::AutoSizeColumns(m_dvListCtrl);
}

void OutlineDlg::ShowRow(int row) {
  if (row < 0 || row >= static_cast<int>(m_dvListCtrl->GetItemCount())) {
    return;
  }
  m_dvListCtrl->SelectRow(row);
  m_dvListCtrl->EnsureVisible(m_dvListCtrl->RowToItem(row));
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
  const int row = m_dvListCtrl->GetSelectedRow();
  ShowRow(std::clamp(row == wxNOT_FOUND ? 0 : row + delta, 0, count - 1));
}

void OutlineDlg::AcceptSelection() {
  if (GetSelectedSymbol() != nullptr) {
    Finish(true);
  }
}

void OutlineDlg::OnActivated(wxDataViewEvent &) { AcceptSelection(); }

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
    AcceptSelection();
    return true;
  }
  const int delta = GetMoveDelta(code);
  if (delta == 0) {
    return false;
  }
  MoveSelection(delta);
  return true;
}

void OutlineDlg::OnText(wxCommandEvent &event) {
  event.Skip();
  FillList();
  ShowRow(0);
}

void OutlineDlg::OnCharHook(wxKeyEvent &event) {
  if (!HandleKey(event)) {
    event.Skip(); // It is typed in the search box
  }
}

void OutlineDlg::OnActivate(wxActivateEvent &event) {
  event.Skip();
  if (!event.GetActive()) {
    // After the event: the focus is still on its way to the other window.
    CallAfter(&OutlineDlg::Finish, false);
  }
}

void OutlineDlg::OnClose(wxCloseEvent &) { Finish(false); }

void OutlineDlg::Finish(bool accept) {
  if (m_done) {
    return;
  }
  m_done = true;
  Report(accept ? GetSelectedSymbol() : nullptr);
  Hide();
  Destroy(); // Deferred: we may be inside one of our own event handlers
}

void OutlineDlg::Report(const LspSymbol *chosen) {
  if (m_sink == nullptr) {
    return;
  }
  wxCommandEvent event(wxEVT_OUTLINE_DONE);
  event.SetInt(chosen != nullptr ? chosen->line : 0);
  if (chosen != nullptr) {
    event.SetExtraLong(chosen->column);
    event.SetString(chosen->name);
  }
  m_sink->QueueEvent(event.Clone());
}
