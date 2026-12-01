#include "WorkspaceSymbolDlg.hpp"

#include "app/DataViewUtils.hpp"
#include "app/MainFrame.h"
#include "app/PopupStyle.hpp"
#include "core/AppManager.h"
#include "core/EventNotifier.hpp"
#include "core/Globals.hpp"
#include "core/IManager.h"
#include "core/lsp/LspManager.h"

#include <algorithm>
#include <wx/settings.h>
#include <wx/wupdlock.h>

namespace {
// How many rows Page Up / Page Down move.
constexpr int kPageSize = 10;
// How long after the last key the server is asked, in milliseconds.
constexpr int kQueryDelayMs = 250;
#ifdef __WXMAC__
constexpr long kDialogStyle = 0;
#else
constexpr long kDialogStyle = wxCAPTION;
#endif
} // namespace

WorkspaceSymbolDlg::WorkspaceSymbolDlg(wxWindow *parent, FilePageUID editorUID)
    : WorkspaceSymbolDlgBase(parent, wxID_ANY, _("Open Resource"),
                             wxDefaultPosition, wxDefaultSize, kDialogStyle),
      m_editorUID(editorUID), m_timer(this) {
  StyleControls();
  BindEvents();
}

void WorkspaceSymbolDlg::StyleControls() {
  dv::StylePageView(m_dvListCtrl);
  m_searchCtrl->SetDescriptiveText(_("Type a symbol name..."));
  StylePopupWindow(this);
  CenterOnParent();
  m_searchCtrl->SetFocus();
}

void WorkspaceSymbolDlg::BindEvents() {
  m_dvListCtrl->Bind(wxEVT_SIZE, &WorkspaceSymbolDlg::OnListSize, this);
  m_dvListCtrl->Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED,
                     &WorkspaceSymbolDlg::OnActivated, this);
  m_searchCtrl->Bind(wxEVT_TEXT, &WorkspaceSymbolDlg::OnText, this);
  Bind(wxEVT_TIMER, &WorkspaceSymbolDlg::OnTimer, this, m_timer.GetId());
  // The keys of the search box: the dialog has no buttons to take them.
  Bind(wxEVT_CHAR_HOOK, &WorkspaceSymbolDlg::OnCharHook, this);
  EventNotifier::Get()->Bind(wxEVT_LSP_WORKSPACE_SYMBOLS,
                             &WorkspaceSymbolDlg::OnSymbols, this);
}

WorkspaceSymbolDlg::~WorkspaceSymbolDlg() {
  m_timer.Stop();
  EventNotifier::Get()->Unbind(wxEVT_LSP_WORKSPACE_SYMBOLS,
                               &WorkspaceSymbolDlg::OnSymbols, this);
}

const LspWorkspaceSymbol *WorkspaceSymbolDlg::GetChosen() const {
  if (m_chosen < 0 || static_cast<size_t>(m_chosen) >= m_symbols.size()) {
    return nullptr;
  }
  return &m_symbols[m_chosen];
}

void WorkspaceSymbolDlg::SendQuery() {
  const wxString query = m_searchCtrl->GetValue().Trim().Trim(false);
  m_requestId = 0; // Whatever is on its way is for an older text
  if (!query.empty()) {
    IManager *manager = GetKennelManager();
    IEditor *editor = manager ? manager->FindEditorByUID(m_editorUID) : nullptr;
    const auto requestId =
        editor ? LspManager::Get().GetWorkspaceSymbolsFor(editor, query)
               : std::nullopt;
    if (requestId) {
      m_requestId = *requestId;
      return; // The rows of the older text stay until the answer comes
    }
    GetMainFrame()->SetActivityText(
        _("No language server can search the workspace"));
  }
  m_symbols.clear(); // No query, or none that could be sent: no rows
  Populate();
}

void WorkspaceSymbolDlg::Populate() {
  wxWindowUpdateLocker locker{m_dvListCtrl};
  m_dvListCtrl->DeleteAllItems();
  for (size_t i = 0; i < m_symbols.size(); ++i) {
    const LspSymbol &symbol = m_symbols[i].symbol;
    const wxBitmapBundle icon =
        AppManager::Get().GetBitmaps().Get(symbol.GetIconName(), false);
    wxVector<wxVariant> row;
    row.push_back(wxVariant(wxDataViewIconText(symbol.name, icon)));
    row.push_back(symbol.GetKindName());
    row.push_back(GetFileLabel(m_symbols[i]));
    m_dvListCtrl->AppendItem(row, static_cast<wxUIntPtr>(i));
  }
  if (m_dvListCtrl->GetItemCount() > 0) {
    m_dvListCtrl->SelectRow(0);
  }
  dv::AutoSizeColumns(m_dvListCtrl);
}

wxString
WorkspaceSymbolDlg::GetFileLabel(const LspWorkspaceSymbol &symbol) const {
  IManager *manager = GetKennelManager();
  IEditor *editor = manager ? manager->FindEditorByUID(m_editorUID) : nullptr;
  const ISession *session = editor ? editor->GetSession() : nullptr;
  if (session == nullptr) {
    return symbol.path;
  }
  return session->GetAccount().GetPathInRootDir(symbol.path);
}

void WorkspaceSymbolDlg::Accept() {
  // The rows are for an older text while the user still types, or the server
  // still answers: choosing one of them would jump to the wrong place.
  if (m_timer.IsRunning() || m_requestId != 0) {
    return;
  }
  const wxDataViewItem item = m_dvListCtrl->GetSelection();
  if (!item.IsOk()) {
    return;
  }
  m_chosen = static_cast<int>(m_dvListCtrl->GetItemData(item));
  EndModal(wxID_OK);
}

void WorkspaceSymbolDlg::MoveSelection(int delta) {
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

void WorkspaceSymbolDlg::OnText(wxCommandEvent &) {
  // Not at each key: the server is asked when the user stops typing.
  m_timer.StartOnce(kQueryDelayMs);
}

void WorkspaceSymbolDlg::OnTimer(wxTimerEvent &) { SendQuery(); }

void WorkspaceSymbolDlg::OnSymbols(LspWorkspaceSymbolEvent &event) {
  event.Skip(); // Other views may follow it too
  if (event.GetRequestId() != m_requestId) {
    return; // The answer to an older text
  }
  m_requestId = 0;
  m_symbols.clear();
  if (!event.GetString().empty()) {
    GetMainFrame()->SetActivityText(
        wxString::Format(_("Open Resource failed: %s"), event.GetString()));
  } else {
    m_symbols = event.GetSymbols();
  }
  Populate();
}

void WorkspaceSymbolDlg::OnActivated(wxDataViewEvent &) { Accept(); }

void WorkspaceSymbolDlg::OnListSize(wxSizeEvent &event) {
  event.Skip();
  dv::AutoSizeColumns(m_dvListCtrl);
}

bool WorkspaceSymbolDlg::MoveSelectionFor(int keyCode) {
  switch (keyCode) {
  case WXK_DOWN:
    MoveSelection(1);
    return true;
  case WXK_UP:
    MoveSelection(-1);
    return true;
  case WXK_PAGEDOWN:
    MoveSelection(kPageSize);
    return true;
  case WXK_PAGEUP:
    MoveSelection(-kPageSize);
    return true;
  default:
    return false;
  }
}

void WorkspaceSymbolDlg::OnCharHook(wxKeyEvent &event) {
  const int keyCode = event.GetKeyCode();
  if (keyCode == WXK_ESCAPE) {
    EndModal(wxID_CANCEL);
  } else if (keyCode == WXK_RETURN || keyCode == WXK_NUMPAD_ENTER) {
    Accept();
  } else if (!MoveSelectionFor(keyCode)) {
    event.Skip();
  }
}

int WorkspaceSymbolDlg::ShowModal() {
#ifdef __WXMAC__
  const int captionHeight = FromDIP(32);
#else
  const int captionHeight = wxSystemSettings::GetMetric(wxSYS_CAPTION_Y);
#endif
  Move(GetPosition().x, GetParent()->GetPosition().y + captionHeight);
  return wxDialog::ShowModal();
}
