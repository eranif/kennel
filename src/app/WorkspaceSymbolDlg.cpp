#include "WorkspaceSymbolDlg.hpp"

#include "app/DataViewUtils.hpp"
#include "app/MainFrame.h"
#include "app/PopupStyle.hpp"
#include "app/SearchBar.hpp"
#include "core/AppManager.h"
#include "core/EventNotifier.hpp"
#include "core/Globals.hpp"
#include "core/IManager.h"
#include "core/Logger.h"
#include "core/Ripgrep.h"
#include "core/lsp/LspManager.h"

#include <algorithm>
#include <wx/settings.h>
#include <wx/tokenzr.h>
#include <wx/wupdlock.h>

namespace {
// How many rows Page Up / Page Down move.
constexpr int kPageSize = 10;
// How long after the last key the server is asked, in milliseconds.
constexpr int kQueryDelayMs = 250;
// How long the server has to answer before the list gives up on its symbols.
constexpr int kAnswerTimeoutMs = 5000;
// How often the list is made again while the files still come.
constexpr int kRebuildDelayMs = 200;
// The kind of a symbol that is a file (SymbolKind of the protocol).
constexpr int kFileKind = 1;
#ifdef __WXMAC__
constexpr long kDialogStyle = 0;
#else
constexpr long kDialogStyle = wxCAPTION;
#endif
} // namespace

WorkspaceSymbolDlg::WorkspaceSymbolDlg(wxWindow *parent, SessionUID sessionUID,
                                       const wxString &selected)
    : WorkspaceSymbolDlgBase(parent, wxID_ANY, _("Open Resource"),
                             wxDefaultPosition, wxDefaultSize, kDialogStyle),
      m_sessionUID(sessionUID), m_timer(this), m_answerTimer(this),
      m_rebuildTimer(this) {
  StyleControls();
  BindEvents();
  StartFileList();
  SearchSelectedText(selected);
}

void WorkspaceSymbolDlg::SearchSelectedText(const wxString &selected) {
  const wxString text = SearchBar::TextFromSelection(selected);
  if (text.empty()) {
    return;
  }
  m_searchCtrl->SetValue(text); // The list and the server follow (OnText())
  m_searchCtrl->SelectAll();    // Typing replaces it
}

void WorkspaceSymbolDlg::StyleControls() {
  dv::StylePageView(m_dvListCtrl);
  m_searchCtrl->SetDescriptiveText(_("Type a file or symbol name..."));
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
  Bind(wxEVT_TIMER, &WorkspaceSymbolDlg::OnAnswerTimeout, this,
       m_answerTimer.GetId());
  Bind(wxEVT_TIMER, &WorkspaceSymbolDlg::OnRebuildTimer, this,
       m_rebuildTimer.GetId());
  Bind(wxEVT_FILE_LIST_BATCH, &WorkspaceSymbolDlg::OnFiles, this);
  Bind(wxEVT_FILE_LIST_DONE, &WorkspaceSymbolDlg::OnFilesDone, this);
  Bind(wxEVT_INSTALL_PROGRESS, &WorkspaceSymbolDlg::OnInstallProgress, this);
  Bind(wxEVT_INSTALL_DONE, &WorkspaceSymbolDlg::OnInstallDone, this);
  // The keys of the search box: the dialog has no buttons to take them.
  Bind(wxEVT_CHAR_HOOK, &WorkspaceSymbolDlg::OnCharHook, this);
  EventNotifier::Get()->Bind(wxEVT_LSP_WORKSPACE_SYMBOLS,
                             &WorkspaceSymbolDlg::OnSymbols, this);
}

WorkspaceSymbolDlg::~WorkspaceSymbolDlg() {
  m_timer.Stop();
  m_answerTimer.Stop();
  m_rebuildTimer.Stop();
  m_lister.Cancel(); // The lister waits for its worker
  m_installer.Cancel();
  EventNotifier::Get()->Unbind(wxEVT_LSP_WORKSPACE_SYMBOLS,
                               &WorkspaceSymbolDlg::OnSymbols, this);
}

const LspWorkspaceSymbol *WorkspaceSymbolDlg::GetChosen() const {
  if (m_chosen < 0 || static_cast<size_t>(m_chosen) >= m_rows.size()) {
    return nullptr;
  }
  return &m_rows[m_chosen];
}

ISession *WorkspaceSymbolDlg::FindSession() const {
  IManager *manager = GetKennelManager();
  return manager ? manager->FindSessionByUID(m_sessionUID) : nullptr;
}

IEditor *WorkspaceSymbolDlg::FindSymbolEditor() const {
  IManager *manager = GetKennelManager();
  const ISession *session = FindSession();
  if (manager == nullptr || session == nullptr) {
    return nullptr;
  }
  // The file that shows first, then the files of the session in their order.
  std::vector<IEditor *> editors = manager->GetAllEditors();
  if (IEditor *active = manager->GetActiveEditor()) {
    editors.insert(editors.begin(), active);
  }
  for (IEditor *editor : editors) {
    if (editor->GetSession() == session && editor->GeLspServerKey()) {
      return editor;
    }
  }
  return nullptr;
}

void WorkspaceSymbolDlg::StartFileList() {
  const ISession *session = FindSession();
  if (session == nullptr) {
    ShowFilesError(_("there is no session"));
    return;
  }
  m_account = session->GetAccount();
  const Status started = ripgrep::StartCheck(m_installer, m_account);
  if (!started.ok()) {
    ShowFilesError(started.message());
  }
}

void WorkspaceSymbolDlg::ListFiles() {
  const Status started = m_lister.Start(m_account, m_account.GetRootDir());
  if (!started.ok()) {
    ShowFilesError(started.message());
  }
}

void WorkspaceSymbolDlg::OnInstallProgress(InstallEvent &event) {
  GetMainFrame()->SetActivityText(event.GetString());
}

void WorkspaceSymbolDlg::OnInstallDone(InstallEvent &event) {
  if (event.IsCancelled()) {
    return;
  }
  const ripgrep::CheckOutcome outcome =
      ripgrep::CheckInstalledOrPrompt(m_installer, m_account, event, this);
  switch (outcome.readiness) {
  case ripgrep::Readiness::kReady:
    GetMainFrame()->SetActivityText(outcome.message);
    ListFiles();
    break;
  case ripgrep::Readiness::kInstalling:
    GetMainFrame()->SetActivityText(outcome.message);
    break;
  case ripgrep::Readiness::kDeclined:
    ShowFilesError(_("ripgrep is not installed"));
    break;
  case ripgrep::Readiness::kFailed:
    ShowFilesError(outcome.message);
    break;
  }
}

void WorkspaceSymbolDlg::ShowFilesError(const wxString &why) const {
  KLOG_WARN() << "Open Resource: the files could not be listed: " << why;
  GetMainFrame()->SetActivityText(
      wxString::Format(_("The files could not be listed: %s"), why));
}

WorkspaceSymbolDlg::FileEntry
WorkspaceSymbolDlg::MakeFileEntry(const wxString &path) const {
  FileEntry entry;
  entry.path = path;
  entry.name = path.AfterLast('/');
  entry.lowerRelative = m_account.GetPathInRootDir(path).Lower();
  return entry;
}

wxString WorkspaceSymbolDlg::GetQuery() const {
  return m_searchCtrl->GetValue().Trim().Trim(false);
}

bool WorkspaceSymbolDlg::SendSymbolRequest(const wxString &query) {
  IEditor *editor = FindSymbolEditor();
  const auto requestId =
      editor ? LspManager::Get().GetWorkspaceSymbolsFor(editor, query)
             : std::nullopt;
  if (requestId) {
    m_requestId = *requestId;
    m_answerTimer.StartOnce(kAnswerTimeoutMs); // A server may never answer
    return true;
  }
  if (editor != nullptr) { // A server that is not ready: say so
    GetMainFrame()->SetActivityText(
        _("The language server cannot search the workspace now"));
  }
  return false;
}

void WorkspaceSymbolDlg::SendQuery() {
  const wxString query = GetQuery();
  m_requestId = 0; // Whatever is on its way is for an older text
  m_answerTimer.Stop();
  if (!query.empty() && SendSymbolRequest(query)) {
    return; // The symbols of the older text stay until the answer comes
  }
  m_symbols.clear(); // No query, or none that could be sent: no symbols
  RebuildRows();
}

int WorkspaceSymbolDlg::GetRank(const wxString &lowerName,
                                const wxString &lowerQuery) const {
  if (lowerName == lowerQuery) {
    return 0;
  }
  if (lowerName.StartsWith(lowerQuery)) {
    return 1;
  }
  return lowerName.Contains(lowerQuery) ? 2 : 3;
}

wxArrayString WorkspaceSymbolDlg::GetWords(const wxString &lowerQuery) const {
  wxArrayString words;
  wxStringTokenizer tokenizer(lowerQuery);
  while (tokenizer.HasMoreTokens()) {
    words.Add(tokenizer.GetNextToken());
  }
  return words;
}

bool WorkspaceSymbolDlg::FitsWords(const FileEntry &file,
                                   const wxArrayString &words) const {
  return std::all_of(words.begin(), words.end(), [&](const wxString &word) {
    return file.lowerRelative.Contains(word);
  });
}

LspWorkspaceSymbol
WorkspaceSymbolDlg::MakeFileRow(const FileEntry &file) const {
  LspWorkspaceSymbol row;
  row.isFile = true;
  row.path = file.path;
  row.symbol.name = file.name;
  row.symbol.kind = kFileKind;
  return row;
}

void WorkspaceSymbolDlg::AddFileRows(const wxString &lowerQuery,
                                     std::vector<RankedRow> *ranked) const {
  const wxArrayString words = GetWords(lowerQuery);
  // Every file that fits is ranked, and the best ones are kept: not the first
  // ones that rg listed.
  RankBuckets buckets;
  for (const FileEntry &file : m_files) {
    if (buckets[0].size() >= kMaxFileRows) {
      break; // Nothing can rank better
    }
    if (!FitsWords(file, words)) {
      continue;
    }
    auto &bucket = buckets[GetRank(file.name.Lower(), lowerQuery)];
    if (bucket.size() < kMaxFileRows) {
      bucket.push_back(MakeFileRow(file));
    }
  }
  AppendBestRows(buckets, ranked);
}

void WorkspaceSymbolDlg::AppendBestRows(const RankBuckets &buckets,
                                        std::vector<RankedRow> *ranked) const {
  size_t added = 0;
  for (size_t rank = 0; rank < buckets.size(); ++rank) {
    for (const LspWorkspaceSymbol &row : buckets[rank]) {
      if (added++ == kMaxFileRows) {
        return;
      }
      ranked->emplace_back(static_cast<int>(rank), row);
    }
  }
}

void WorkspaceSymbolDlg::AddSymbolRows(const wxString &lowerQuery,
                                       std::vector<RankedRow> *ranked) const {
  for (const LspWorkspaceSymbol &symbol : m_symbols) {
    ranked->emplace_back(GetRank(symbol.symbol.name.Lower(), lowerQuery),
                         symbol);
  }
}

void WorkspaceSymbolDlg::RebuildRows() {
  const wxString lowerQuery = GetQuery().Lower();
  std::vector<RankedRow> ranked;
  if (!lowerQuery.empty()) {
    AddSymbolRows(lowerQuery, &ranked);
    AddFileRows(lowerQuery, &ranked);
  }
  // Stable: the rows of the same rank stay as they came (the symbols as the
  // server ordered them, then the files).
  std::stable_sort(
      ranked.begin(), ranked.end(),
      [](const RankedRow &a, const RankedRow &b) { return a.first < b.first; });
  m_rows.clear();
  for (RankedRow &entry : ranked) {
    m_rows.push_back(std::move(entry.second));
  }
  Populate();
}

void WorkspaceSymbolDlg::Populate() {
  wxWindowUpdateLocker locker{m_dvListCtrl};
  m_dvListCtrl->DeleteAllItems();
  for (size_t i = 0; i < m_rows.size(); ++i) {
    const LspSymbol &symbol = m_rows[i].symbol;
    const wxBitmapBundle icon = GetRowIcon(m_rows[i]);
    wxVector<wxVariant> row;
    row.push_back(wxVariant(wxDataViewIconText(symbol.name, icon)));
    row.push_back(symbol.GetKindName());
    row.push_back(GetFileLabel(m_rows[i]));
    m_dvListCtrl->AppendItem(row, static_cast<wxUIntPtr>(i));
  }
  if (m_dvListCtrl->GetItemCount() > 0) {
    m_dvListCtrl->SelectRow(0);
  }
  dv::AutoSizeColumns(m_dvListCtrl);
}

wxBitmapBundle
WorkspaceSymbolDlg::GetRowIcon(const LspWorkspaceSymbol &row) const {
  const Bitmaps &bitmaps = AppManager::Get().GetBitmaps();
  if (row.isFile) {
    // The icon of the type of the file, as the file explorer shows it.
    return bitmaps.GetFileIcon(row.path,
                               wxSystemSettings::GetAppearance().IsDark());
  }
  return bitmaps.Get(row.symbol.GetIconName(), false);
}

wxString WorkspaceSymbolDlg::GetFileLabel(const LspWorkspaceSymbol &row) const {
  return m_account.GetPathInRootDir(row.path);
}

void WorkspaceSymbolDlg::Accept() {
  const wxDataViewItem item = m_dvListCtrl->GetSelection();
  if (!item.IsOk()) {
    return;
  }
  const size_t index = m_dvListCtrl->GetItemData(item);
  if (index >= m_rows.size()) {
    return;
  }
  // A file is always right. A symbol may be of an older text while the user
  // still types, or the server still answers: it would jump to the wrong place.
  if (!m_rows[index].isFile && IsWaitingForSymbols()) {
    GetMainFrame()->SetActivityText(_("Waiting for the language server..."));
    return;
  }
  m_chosen = static_cast<int>(index);
  EndModal(wxID_OK);
}

bool WorkspaceSymbolDlg::IsWaitingForSymbols() const {
  return m_timer.IsRunning() || m_requestId != 0;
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
  RebuildRows(); // The files follow each key
  // The server is asked when the user stops typing (when there is a server).
  if (FindSymbolEditor() != nullptr) {
    m_timer.StartOnce(kQueryDelayMs);
  }
}

void WorkspaceSymbolDlg::OnTimer(wxTimerEvent &) { SendQuery(); }

void WorkspaceSymbolDlg::OnSymbols(LspWorkspaceSymbolEvent &event) {
  event.Skip(); // Other views may follow it too
  if (event.GetRequestId() != m_requestId) {
    return; // The answer to an older text
  }
  m_requestId = 0;
  m_answerTimer.Stop();
  m_symbols.clear();
  if (!event.GetString().empty()) {
    GetMainFrame()->SetActivityText(
        wxString::Format(_("Open Resource failed: %s"), event.GetString()));
  } else {
    m_symbols = event.GetSymbols();
  }
  RebuildRows();
}

void WorkspaceSymbolDlg::OnAnswerTimeout(wxTimerEvent &) {
  m_requestId = 0; // The server did not answer: the files are still right
  m_symbols.clear();
  GetMainFrame()->SetActivityText(_("The language server did not answer"));
  RebuildRows();
}

void WorkspaceSymbolDlg::OnRebuildTimer(wxTimerEvent &) { RebuildRows(); }

void WorkspaceSymbolDlg::OnFiles(FileListEvent &event) {
  if (event.GetInt() != m_lister.GetGeneration()) {
    return; // Of an older listing
  }
  for (const wxString &path : event.GetPaths()) {
    m_files.push_back(MakeFileEntry(path));
  }
  // The files that came may fit what is typed: the list is made again soon, not
  // for each batch.
  if (!GetQuery().empty() && !m_rebuildTimer.IsRunning()) {
    m_rebuildTimer.StartOnce(kRebuildDelayMs);
  }
}

void WorkspaceSymbolDlg::OnFilesDone(FileListEvent &event) {
  if (event.GetInt() != m_lister.GetGeneration()) {
    return; // Of an older listing
  }
  m_rebuildTimer.Stop();
  RebuildRows(); // With every file
  if (!event.IsCancelled() && !event.GetResult().ok()) {
    ShowFilesError(event.GetResult().message());
  }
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
