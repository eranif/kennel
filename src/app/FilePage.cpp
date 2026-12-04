#include "app/FilePage.hpp"
#include "ToolBarArt.h"
#include "app/EditorConverterDlg.hpp"
#include "app/ToolBarUtils.h"

#include "app/EditFileDlg.hpp"
#include "app/FindResultsView.hpp"
#include "app/MainFrame.h"
#include "app/MainView.hpp"
#include "app/OutlineDlg.hpp"
#include "app/SearchBar.hpp"
#include "app/SessionHost.hpp"
#include "app/SessionPage.hpp"
#include "app/TabIcon.h"
#include "core/AppManager.h"
#include "core/EventNotifier.hpp"
#include "core/FileOrigin.h"
#include "core/Logger.h"
#include "core/SftpClient.h"
#include "core/WslPath.h"
#include "core/lsp/LspManager.h"
#include <wx/app.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/frame.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/utils.h>

#include <atomic>
#include <thread>
#include <utility>

wxDEFINE_EVENT(wxEVT_WRAP_LINES_CHANGED, wxCommandEvent);

// The ID of the next FilePage (see IEditor::GetEditorUID()).
static std::atomic_uint64_t FilePageIdCounter{1};

namespace {
const int ID_SAVER = wxWindow::NewControlId();
const int ID_RELOAD = wxWindow::NewControlId();
const int ID_WRAP = wxWindow::NewControlId();
const int ID_LINE_NUMBERS = wxWindow::NewControlId();
const int ID_HIGHLIGHT_WORD = wxWindow::NewControlId();
const int ID_BOOKMARK_TOGGLE = wxWindow::NewControlId();
const int ID_BOOKMARK_NEXT = wxWindow::NewControlId();
const int ID_BOOKMARK_PREVIOUS = wxWindow::NewControlId();
const int ID_BOOKMARK_CLEAR = wxWindow::NewControlId();
const int ID_TERMINAL = wxWindow::NewControlId();
const int ID_OUTLINE = wxWindow::NewControlId();
const int ID_CONVERT = wxWindow::NewControlId();
const int ID_NAVIGATE_BACK = wxWindow::NewControlId();
const int ID_NAVIGATE_FORWARD = wxWindow::NewControlId();
// The most places that the menu of the definitions lists, and the first ID of
// them.
constexpr int kMaxDefinitions = 40;
const int ID_DEFINITION_FIRST = wxWindow::NewControlId(kMaxDefinitions);
} // namespace

FilePage::FilePage(wxWindow *parent, const wxString &path,
                   const wxTerminalTheme &theme, const Account &remoteAccount)
    : wxPanel(parent), m_path{path}, m_remoteAccount{remoteAccount},
      m_uid{FilePageIdCounter++} {
  CreateToolBar();
  CreateEditorArea(theme);
  BindEditorEvents();
  BindPageEvents();
  BindNotifierEvents();
  BindEditorMenu();
  WatchFile();
}

void FilePage::CreateToolBar() {
  m_toolbar = new wxAuiToolBar(this);
  AddFileTools();
  AddEditorTools();
  AddBookmarkTools();
  BindToolBarEvents();
  AddNavigationTools();
  AddConvertTool();
  AddTerminalTool();
  m_toolbar->Realize();
  toolbar::ApplyStyle(m_toolbar); // As the toolbar of a session page
}

void FilePage::AddFileTools() {
  AppManager::Get().GetBitmaps().Get("save", false);
  toolbar::AddTool(m_toolbar, ID_SAVER, _("Save"),
                   AppManager::Get().GetBitmaps().Get("save", false),
                   _("Save File Modifications"));
  toolbar::AddTool(m_toolbar, ID_RELOAD, _("Reload"),
                   AppManager::Get().GetBitmaps().Get("reload", false),
                   _("Reload The Current File"));
  toolbar::AddTool(m_toolbar, ID_WRAP, _("Wrap Lines"),
                   AppManager::Get().GetBitmaps().Get("wrap", false),
                   _("Wrap the long lines of the file"), wxITEM_CHECK);
  m_toolbar->ToggleTool(ID_WRAP, AppManager::Get().GetPrefs().wrapLines);
}

void FilePage::AddEditorTools() {
  toolbar::AddTool(m_toolbar, ID_LINE_NUMBERS, _("Show Line Numbers"),
                   AppManager::Get().GetBitmaps().Get("line-numbers", false),
                   _("Show the line numbers"), wxITEM_CHECK);
  m_toolbar->ToggleTool(ID_LINE_NUMBERS,
                        AppManager::Get().GetPrefs().showLineNumbers);
  toolbar::AddTool(m_toolbar, ID_HIGHLIGHT_WORD, _("Highlight Word"),
                   AppManager::Get().GetBitmaps().Get("highlight-word", false),
                   _("Highlight the other places of the selected word"),
                   wxITEM_CHECK);
  m_toolbar->ToggleTool(ID_HIGHLIGHT_WORD,
                        AppManager::Get().GetPrefs().highlightWord);
}

void FilePage::AddBookmarkTools() {
  // The bookmarks, as a group (the same as the Bookmarks menu of Edit)
  m_toolbar->AddSeparator();
  auto &bitmaps = AppManager::Get().GetBitmaps();
  toolbar::AddTool(m_toolbar, ID_BOOKMARK_TOGGLE,
                   _("Toggle Bookmark\tRawCtrl+F2"),
                   bitmaps.Get("bookmark-toggle", false),
                   _("Toggle Bookmark") + "\nCtrl+F2");
  toolbar::AddTool(m_toolbar, ID_BOOKMARK_NEXT, _("Next Bookmark"),
                   bitmaps.Get("bookmark-next", false),
                   _("Next Bookmark") + "\nF2");
  toolbar::AddTool(m_toolbar, ID_BOOKMARK_PREVIOUS, _("Previous Bookmark"),
                   bitmaps.Get("bookmark-previous", false),
                   _("Previous Bookmark") + "\nShift+F2");
  toolbar::AddTool(m_toolbar, ID_BOOKMARK_CLEAR, _("Clear All Bookmarks"),
                   bitmaps.Get("bookmark-clear", false),
                   _("Clear All Bookmarks") + "\nCtrl+Shift+F2");
}

void FilePage::BindToolBarEvents() {
  m_toolbar->Bind(wxEVT_TOOL, &FilePage::OnSave, this, ID_SAVER);
  m_toolbar->Bind(wxEVT_TOOL, &FilePage::OnReload, this, ID_RELOAD);
  m_toolbar->Bind(wxEVT_TOOL, &FilePage::OnWrapToggled, this, ID_WRAP);
  for (const int id : {ID_LINE_NUMBERS, ID_HIGHLIGHT_WORD}) {
    m_toolbar->Bind(wxEVT_TOOL, &FilePage::OnEditorOptionToggled, this, id);
  }
  for (const int id : {ID_BOOKMARK_TOGGLE, ID_BOOKMARK_NEXT,
                       ID_BOOKMARK_PREVIOUS, ID_BOOKMARK_CLEAR}) {
    m_toolbar->Bind(wxEVT_TOOL, &FilePage::OnBookmarkTool, this, id);
  }
  for (const int id :
       {ID_BOOKMARK_NEXT, ID_BOOKMARK_PREVIOUS, ID_BOOKMARK_CLEAR}) {
    m_toolbar->Bind(wxEVT_UPDATE_UI, &FilePage::OnBookmarkUI, this, id);
  }
  m_toolbar->Bind(wxEVT_UPDATE_UI, &FilePage::OnSaveUI, this, ID_SAVER);
}

void FilePage::CreateEditorArea(const wxTerminalTheme &theme) {
  m_editor = new Editor(this, EditFileDlg::LangFromPath(m_path), theme);
  m_searchBar = new SearchBar(this, SearchBar::Kind::kEditor);
  m_searchBar->Hide();
  // The toolbar is horizontal, above the editor and the search bar.
  auto *outer = new wxBoxSizer(wxVERTICAL);
  auto *body = new wxBoxSizer(wxVERTICAL);
  SetSizer(outer);
  outer->Add(m_toolbar, wxSizerFlags(0).Expand());
  outer->Add(body, wxSizerFlags(1).Expand());
  body->Add(m_editor, wxSizerFlags(1).Expand());
  body->Add(m_searchBar, wxSizerFlags(0).Expand());
}

void FilePage::BindEditorEvents() {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  m_acceleratorInterceptor = std::make_unique<AcceleratorInterceptor>(ctrl);
  m_completion = std::make_unique<EditorCompletion>(this, ctrl);
  ctrl->Bind(wxEVT_KEY_DOWN, &FilePage::OnKeyDown, this);
  ctrl->Bind(wxEVT_STC_SAVEPOINTLEFT, &FilePage::OnSavePointChanged, this);
  ctrl->Bind(wxEVT_STC_SAVEPOINTREACHED, &FilePage::OnSavePointChanged, this);
}

void FilePage::BindPageEvents() {
  Bind(wxEVT_SEARCHBAR_FIND, &FilePage::OnSearchBarFind, this);
  Bind(wxEVT_SEARCHBAR_CLOSE, &FilePage::OnSearchBarClose, this);
  Bind(wxEVT_SEARCHBAR_REPLACE, &FilePage::OnSearchBarReplace, this);
  Bind(wxEVT_SEARCHBAR_REPLACE_ALL, &FilePage::OnSearchBarReplaceAll, this);
  Bind(wxEVT_CPP_COUNTERPART_FOUND, &FilePage::OnCppCounterpartFound, this);
}

void FilePage::WatchFile() {
  m_watch.reset(); // First: it may be the same file
  if (!IsWatchable()) {
    return;
  }
  m_watch = std::make_unique<WatchedFileLocker>(m_path, Account::LocalHost(),
                                                this, m_uid);
  if (!FileWatcher::Get().IsRunning()) {
    FileWatcher::Get().Start();
  }
}

void FilePage::OnWatchedFileChanged(FileEvent &event) {
  event.Skip();
  if (event.GetEditorUID() == m_uid) {
    CallAfter(&FilePage::ApplyDiskChange); // Not in the handler: it may ask
  }
}

void FilePage::ApplyDiskChange() {
  const bool ask = IsModified();
  if (ask && !AskToDiscardChanges()) {
    return;
  }
  const wxLogNull quiet; // No dialog of wx: HandleFailedReload() tells
  if (!LoadAgain()) {
    HandleFailedReload(!ask); // A retry would ask again, and again
  }
}

void FilePage::HandleFailedReload(bool mayRetry) {
  // The program that writes the file may still hold it.
  const bool retrying =
      mayRetry && m_watch != nullptr && m_watch->ReportAgain();
  KLOG_WARN() << "Could not reload " << m_path;
  GetMainFrame()->SetActivityText(wxString::Format(
      retrying ? _("Could not reload %s, trying again")
               : _("Could not reload %s: it differs from the file on disk"),
      m_path));
}

bool FilePage::AskToDiscardChanges() {
  // No second question about this file while this one shows.
  const WatchedFileDisabler quiet{m_path, Account::LocalHost(), this, m_uid};
  wxMessageDialog dialog(
      this,
      wxString::Format(
          _("Files modified on disk, reload and lose changes?\n\n%s"), m_path),
      _("File Modified"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION);
  dialog.SetYesNoLabels(_("Discard Changes and Reload"), _("No"));
  return dialog.ShowModal() == wxID_YES;
}

bool FilePage::LoadAgain() {
  EditorState state{*m_editor}; // Put back when the file is loaded
  return LoadLocal();
}

bool FilePage::WriteToDisk() {
  const WatchedFileDisabler quiet{m_path, Account::LocalHost(), this, m_uid};
  return m_editor->Save();
}

void FilePage::BindNotifierEvents() {
  EventNotifier::Get()->Bind(wxEVT_WATCHED_FILE_CHANGED,
                             &FilePage::OnWatchedFileChanged, this);
  EventNotifier::Get()->Bind(wxEVT_WRAP_LINES_CHANGED,
                             &FilePage::OnWrapLinesChanged, this);
  EventNotifier::Get()->Bind(wxEVT_EDITOR_OPTIONS_CHANGED,
                             &FilePage::OnEditorOptionsChanged, this);
  EventNotifier::Get()->Bind(wxEVT_LSP_SEMANTIC_TOKENS,
                             &FilePage::OnSemanticTokens, this);
  EventNotifier::Get()->Bind(wxEVT_LSP_SERVER_READY,
                             &FilePage::OnLspServerReady, this);
}

void FilePage::ApplyToolBarStyle() { toolbar::ApplyStyle(m_toolbar); }

void FilePage::OnEditorOptionToggled(wxCommandEvent &event) {
  auto &prefs = AppManager::Get().GetPrefs();
  const bool on = m_toolbar->GetToolToggled(event.GetId());
  if (event.GetId() == ID_LINE_NUMBERS) {
    prefs.showLineNumbers = on;
  } else {
    prefs.highlightWord = on;
  }
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not save the editor option: " << st.message();
  }
  // Every editor follows, this one too (see OnEditorOptionsChanged()).
  EventNotifier::Get()->AddPendingEvent(
      wxCommandEvent(wxEVT_EDITOR_OPTIONS_CHANGED));
}

void FilePage::OnEditorOptionsChanged(wxCommandEvent &event) {
  event.Skip();
  // The items of the Edit menu change the tools too.
  const auto &prefs = AppManager::Get().GetPrefs();
  m_toolbar->ToggleTool(ID_LINE_NUMBERS, prefs.showLineNumbers);
  m_toolbar->ToggleTool(ID_HIGHLIGHT_WORD, prefs.highlightWord);
  m_toolbar->Refresh();
}

void FilePage::OnBookmarkUI(wxUpdateUIEvent &event) {
  event.Enable(HasBookmarks());
}

void FilePage::OnBookmarkTool(wxCommandEvent &event) {
  const int id = event.GetId();
  if (id == ID_BOOKMARK_TOGGLE) {
    ToggleBookmark();
  } else if (id == ID_BOOKMARK_NEXT) {
    GotoBookmark(/*forward=*/true);
  } else if (id == ID_BOOKMARK_PREVIOUS) {
    GotoBookmark(/*forward=*/false);
  } else if (id == ID_BOOKMARK_CLEAR) {
    ClearBookmarks();
  }
  FocusEditor();
}

void FilePage::ToggleBookmark() { m_editor->ToggleBookmark(); }

void FilePage::GotoBookmark(bool forward) {
  if (m_editor->GotoBookmark(forward)) {
    GetMainFrame()->ClearActivityText();
  } else {
    GetMainFrame()->SetActivityText(_("There are no bookmarks"));
  }
}

void FilePage::ClearBookmarks() { m_editor->ClearBookmarks(); }

std::optional<wxString> FilePage::GetSelection() const {
  const wxString text = m_editor->GetCtrl()->GetStringSelection();
  if (text.empty()) {
    return std::nullopt;
  }
  return text;
}

void FilePage::OnWrapToggled(wxCommandEvent &) {
  auto &prefs = AppManager::Get().GetPrefs();
  prefs.wrapLines = m_toolbar->GetToolToggled(ID_WRAP);
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not save the wrap setting: " << st.message();
  }
  // Every page follows the setting, this one too (see OnWrapLinesChanged()).
  EventNotifier::Get()->AddPendingEvent(
      wxCommandEvent(wxEVT_WRAP_LINES_CHANGED));
}

void FilePage::OnWrapLinesChanged(wxCommandEvent &event) {
  event.Skip();
  const bool wrap = AppManager::Get().GetPrefs().wrapLines;
  m_editor->SetWrapLines(wrap);
  m_toolbar->ToggleTool(ID_WRAP, wrap);
  m_toolbar->Refresh();
}

FilePage::~FilePage() {
  StopCppCounterpartLookup();
  UnbindNotifierEvents();
  JoinWorkerThreads();
}

void FilePage::StopCppCounterpartLookup() {
  m_stopCppSwap.store(true);
  if (m_cppSwapBusy) {
    if (MainFrame *frame = GetMainFrame()) {
      frame->ClearActivityText();
    }
  }
}

void FilePage::UnbindNotifierEvents() {
  EventNotifier::Get()->Unbind(wxEVT_WATCHED_FILE_CHANGED,
                               &FilePage::OnWatchedFileChanged, this);
  EventNotifier::Get()->Unbind(wxEVT_WRAP_LINES_CHANGED,
                               &FilePage::OnWrapLinesChanged, this);
  EventNotifier::Get()->Unbind(wxEVT_EDITOR_OPTIONS_CHANGED,
                               &FilePage::OnEditorOptionsChanged, this);
  EventNotifier::Get()->Unbind(wxEVT_LSP_SEMANTIC_TOKENS,
                               &FilePage::OnSemanticTokens, this);
  EventNotifier::Get()->Unbind(wxEVT_LSP_SERVER_READY,
                               &FilePage::OnLspServerReady, this);
  EventNotifier::Get()->Unbind(wxEVT_LSP_DEFINITION, &FilePage::OnDefinition,
                               this);
  EventNotifier::Get()->Unbind(wxEVT_LSP_REFERENCES, &FilePage::OnReferences,
                               this);
  EventNotifier::Get()->Unbind(wxEVT_LSP_DOCUMENT_SYMBOLS,
                               &FilePage::OnDocumentSymbols, this);
}

void FilePage::JoinWorkerThreads() {
  if (m_saveThread.joinable()) {
    m_saveThread.join();
  }
  if (m_cppSwapThread.joinable()) {
    m_cppSwapThread.join();
  }
}

wxString FilePage::GetFirstLine() const {
  // Only the start of the line: a file can be one very long line.
  return m_editor->GetCtrl()->GetLine(0).Left(256);
}

void FilePage::DetectEditorLanguage() {
  const EditorLang lang =
      EditFileDlg::LangFromPathAndFirstLine(m_path, GetFirstLine());
  // The editor starts its lexer again for a language: only when it changed.
  if (lang != m_editor->GetEditorLanguage()) {
    m_editor->SetEditorLanguage(lang);
  }
}

bool FilePage::LoadLocal() {
  const bool loaded = m_editor->LoadFile(m_path);
  if (loaded) {
    // The whole content is in the editor.
    DetectEditorLanguage();
    NotifyLanguageServer();
  }
  return loaded;
}

void FilePage::LoadRemote(const wxString &text, bool editable) {
  m_editor->SetText(text);
  m_editor->SetEditable(editable);
  m_searchBar->EnableReplace(CanReplace());
  m_reloadState.reset(); // Of a reload: the bookmarks, the caret, the view
  // The whole content is in the editor.
  DetectEditorLanguage();
  NotifyLanguageServer();
}

LspLanguage FilePage::GetLanguageId() const {
  if (m_transient || m_untitled) {
    return LspLanguage::kNone;
  }
  // The language that the editor has: from the name, or from the first line.
  switch (m_editor->GetEditorLanguage()) {
  case EditorLang::kCxx:
    break; // See below
  case EditorLang::kGo:
    return LspLanguage::kGo;
  case EditorLang::kRust:
    return LspLanguage::kRust;
  case EditorLang::kPython:
    return LspLanguage::kPython;
  case EditorLang::kPhp:
    return LspLanguage::kPhp;
  default:
    return LspLanguage::kNone;
  }
  // The case counts: ".C" is C++ and ".M" is Objective-C++ (GCC, clangd).
  const wxString extension = m_path.AfterLast('.');
  if (extension == "c") {
    return LspLanguage::kC;
  }
  if (extension == "m") {
    return LspLanguage::kObjectiveC;
  }
  if (extension == "M" || extension.Lower() == "mm") {
    return LspLanguage::kObjectiveCpp;
  }
  return LspLanguage::kCpp;
}

ISession *FilePage::GetSession() const {
  const SessionHost *host = GetHost();
  return host != nullptr ? host->GetSessionPage() : nullptr;
}

void FilePage::RequestSemanticHighlights() {
  if (const auto requestId = LspManager::Get().GetSemanticHighlightsFor(this)) {
    m_lspRequestIds.insert(*requestId);
  }
}

void FilePage::NotifyLanguageServer() {
  // A file that no server will ever have (another language, an untitled page)
  // waits for nothing.
  if (!GeLspServerKey()) {
    // (After a Save As the old file was closed on its server.)
    m_lspState = EditorLspState::kInit;
    m_lspRequestIds.clear();
    return;
  }
  // Starts the server when there is none. When it is not ready yet, the manager
  // keeps nothing: the page tries again when a server is ready.
  if (!LspManager::Get().IsClientAvailableFor(this) ||
      !LspManager::Get().NotifyOpened(this)) {
    m_lspState = EditorLspState::kPendingReady;
    return;
  }
  RequestSemanticHighlights();
  m_lspState = EditorLspState::kRegistered;
}

void FilePage::OnLspServerReady(LspManagerEvent &event) {
  event.Skip();
  if (m_lspState != EditorLspState::kPendingReady) {
    return;
  }
  NotifyLanguageServer();
}

void FilePage::NotifyLspTerminated() {
  // The server is gone, and so are the answers that were on their way. The page
  // registers again when a new server is ready.
  m_lspState = EditorLspState::kPendingReady;
  m_lspRequestIds.clear();
  m_definitionRequestId = 0;
  m_outlineRequestId = 0;
}

void FilePage::OnSemanticTokens(LspSemanticTokensEvent &event) {
  event.Skip();
  // The answer of a request of this page, and of nobody else.
  if (m_lspRequestIds.erase(event.GetRequestId()) != 0) {
    m_editor->SetSemanticWords(event.GetWords());
  }
}

void FilePage::BindEditorMenu() {
  // The menu is ours: the editor does not show its own.
  m_editor->GetCtrl()->UsePopUp(wxSTC_POPUP_NEVER);
  m_editor->GetCtrl()->Bind(wxEVT_CONTEXT_MENU, &FilePage::OnEditorContextMenu,
                            this);
  EventNotifier::Get()->Bind(wxEVT_LSP_DEFINITION, &FilePage::OnDefinition,
                             this);
  EventNotifier::Get()->Bind(wxEVT_LSP_REFERENCES, &FilePage::OnReferences,
                             this);
  EventNotifier::Get()->Bind(wxEVT_LSP_DOCUMENT_SYMBOLS,
                             &FilePage::OnDocumentSymbols, this);
  Bind(wxEVT_OUTLINE_DONE, &FilePage::OnOutlineDone, this);
  BindDefinitionLink();
}

void FilePage::BindDefinitionLink() {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  ctrl->Bind(wxEVT_MOTION, &FilePage::OnEditorMouseMove, this);
  ctrl->Bind(wxEVT_LEFT_DOWN, &FilePage::OnEditorLeftDown, this);
  ctrl->Bind(wxEVT_KEY_DOWN, &FilePage::OnEditorAltKey, this);
  ctrl->Bind(wxEVT_KEY_UP, &FilePage::OnEditorAltKey, this);
  ctrl->Bind(wxEVT_LEAVE_WINDOW, &FilePage::OnEditorLinkReset, this);
  ctrl->Bind(wxEVT_KILL_FOCUS, &FilePage::OnEditorLinkReset, this);
}

void FilePage::UpdateDefinitionLink(bool altDown, const wxPoint &point) {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  const int pos = altDown ? ctrl->PositionFromPointClose(point.x, point.y)
                          : wxSTC_INVALID_POSITION;
  if (pos == wxSTC_INVALID_POSITION) {
    m_editor->HideLink();
  } else {
    m_editor->ShowLink(pos);
  }
}

void FilePage::OnEditorMouseMove(wxMouseEvent &event) {
  event.Skip();
  UpdateDefinitionLink(event.AltDown(), event.GetPosition());
}

void FilePage::OnEditorAltKey(wxKeyEvent &event) {
  event.Skip(); // Alt alone still opens the menu bar where the system does
  if (event.GetKeyCode() == WXK_ALT) {
    const wxPoint mouse =
        m_editor->GetCtrl()->ScreenToClient(wxGetMousePosition());
    UpdateDefinitionLink(event.GetEventType() == wxEVT_KEY_DOWN, mouse);
  }
}

void FilePage::OnEditorLinkReset(wxEvent &event) {
  event.Skip();
  m_editor->HideLink();
}

void FilePage::OnEditorLeftDown(wxMouseEvent &event) {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  // Alt+Shift+drag is the rectangular selection of the editor.
  const int pos = event.AltDown() && !event.ShiftDown()
                      ? ctrl->PositionFromPointClose(event.GetX(), event.GetY())
                      : wxSTC_INVALID_POSITION;
  if (pos == wxSTC_INVALID_POSITION) {
    event.Skip();
    return;
  }
  m_editor->HideLink();
  ctrl->GotoPos(pos);
  FindDefinition();
}

void FilePage::FindDefinition() {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  const int pos = ctrl->GetCurrentPos();
  const int line = ctrl->LineFromPosition(pos);
  // The position of the server: the line from 0, and the bytes of the line.
  const int character = pos - ctrl->PositionFromLine(line);
  const auto requestId =
      LspManager::Get().GetDefinitionFor(this, line, character);
  if (!requestId) {
    GetMainFrame()->SetActivityText(
        _("No language server can tell where this is defined"));
    return;
  }
  m_definitionRequestId = *requestId;
  m_definitionFrom = GetNavigationPlace();
}

void FilePage::FindReferences() {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  const int pos = ctrl->GetCurrentPos();
  const int line = ctrl->LineFromPosition(pos);
  // The position of the server: the line from 0, and the bytes of the line.
  const int character = pos - ctrl->PositionFromLine(line);
  const auto requestId =
      LspManager::Get().GetReferencesFor(this, line, character);
  if (!requestId) {
    GetMainFrame()->SetActivityText(
        _("No language server can tell where this is used"));
    return;
  }
  m_referencesRequestId = *requestId;
  m_referencesWord = GetWordAtCaret();
}

wxString FilePage::GetWordAtCaret() const {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  const int pos = ctrl->GetCurrentPos();
  return ctrl->GetTextRange(ctrl->WordStartPosition(pos, true),
                            ctrl->WordEndPosition(pos, true));
}

void FilePage::OnReferences(LspReferencesEvent &event) {
  event.Skip();
  // The answer to the last request of this page, and of nobody else.
  if (event.GetRequestId() != m_referencesRequestId) {
    return;
  }
  m_referencesRequestId = 0;
  const wxString word = std::move(m_referencesWord);
  m_referencesWord.clear();
  if (!event.GetString().empty()) {
    GetMainFrame()->SetActivityText(
        wxString::Format(_("Find References failed: %s"), event.GetString()));
    return;
  }
  ShowReferences(word, event.GetLocations());
}

void FilePage::ShowReferences(const wxString &word,
                              const std::vector<LspLocation> &locations) {
  std::vector<FindMatch> matches;
  for (const LspLocation &location : locations) {
    FindMatch match;
    match.path = location.path;
    match.line = location.line;
    match.column = location.column;
    matches.push_back(match);
  }
  const ISession *session = GetSession();
  GetMainView()->GetReferences()->ShowResults(
      GetAccount(), session ? session->GetAccount().GetRootDir() : wxString(),
      wxString::Format(_("References to \"%s\""), word), matches,
      static_cast<int>(word.length()));
  GetMainView()->ShowOutputTab(OutputView::Tab::kReferences);
}

void FilePage::ShowOutline() {
  const auto requestId = LspManager::Get().GetDocumentSymbolsFor(this);
  if (!requestId) {
    GetMainFrame()->SetActivityText(
        _("No language server can tell the outline of this file"));
    return;
  }
  m_outlineRequestId = *requestId;
}

void FilePage::OnDocumentSymbols(LspDocumentSymbolEvent &event) {
  event.Skip();
  // The answer to the last request of this page, and of nobody else.
  if (event.GetRequestId() != m_outlineRequestId) {
    return;
  }
  m_outlineRequestId = 0;
  if (!event.GetString().empty()) {
    GetMainFrame()->SetActivityText(
        wxString::Format(_("Document Outline failed: %s"), event.GetString()));
  } else if (event.GetSymbols().empty()) {
    GetMainFrame()->SetActivityText(_("No symbols found"));
  } else if (IsShownOnScreen()) {
    // It shows itself and ends itself: the answer comes as an event.
    new OutlineDlg(m_editor->GetCtrl(), this, event.GetSymbols(),
                   GetCaretLocation().line);
  }
}

void FilePage::OnOutlineDone(wxCommandEvent &event) {
  const int line = event.GetInt();
  if (line <= 0) {
    return; // Cancelled
  }
  // A jump: the notebook remembers where the user is, to come back to it.
  const int column = FindNameColumn(
      line, static_cast<int>(event.GetExtraLong()), event.GetString());
  GetMainView()->GetSessionsBook()->JumpTo(
      GetNavigationPlace(), GetAccount(),
      {GetAccountPath(), line, column, 0, true});
}

int FilePage::FindNameColumn(int line, int column, const wxString &name) const {
  const std::string text =
      m_editor->GetCtrl()->GetLine(line - 1).ToStdString(wxConvUTF8);
  const std::string wanted = name.ToStdString(wxConvUTF8);
  const size_t at = column > 0 ? static_cast<size_t>(column - 1) : 0;
  // compare() would throw past the end of the line.
  if (wanted.empty() ||
      (at <= text.size() && text.compare(at, wanted.size(), wanted) == 0)) {
    return column; // At its place (or nothing to look for)
  }
  const size_t found = text.find(wanted);
  return found != std::string::npos ? static_cast<int>(found) + 1 : column;
}

void FilePage::OnDefinition(LspDefinitionEvent &event) {
  event.Skip();
  // The answer to the last request of this page, and of nobody else: an older
  // one is for a place that the user has left.
  if (event.GetRequestId() != m_definitionRequestId) {
    return;
  }
  const auto from = m_definitionFrom;
  m_definitionRequestId = 0;
  m_definitionFrom.reset();
  ShowDefinitionResult(event, from);
}

void FilePage::ShowDefinitionResult(
    const LspDefinitionEvent &event,
    const std::optional<NavigationPlace> &from) {
  const std::vector<LspLocation> &locations = event.GetLocations();
  if (!event.GetString().empty()) {
    GetMainFrame()->SetActivityText(
        wxString::Format(_("Find Definition failed: %s"), event.GetString()));
  } else if (locations.empty()) {
    GetMainFrame()->SetActivityText(_("No definition found"));
  } else if (locations.size() == 1) {
    OpenDefinition(locations[0], from);
  } else if (!IsShownOnScreen()) {
    // The answer came after the user went to another page: a menu on a page
    // that is not showing has no place.
    GetMainFrame()->SetActivityText(
        _("Several definitions were found: press F12 again in the file"));
  } else {
    ShowDefinitionMenu(locations, from);
  }
}

void FilePage::OpenDefinition(const LspLocation &location,
                              const std::optional<NavigationPlace> &from) {
  // A jump: the notebook remembers where the user was, to come back to it.
  GetMainView()->GetSessionsBook()->JumpTo(
      from, GetAccount(),
      {location.path, location.line, location.column, 0, true});
}

std::optional<NavigationPlace> FilePage::GetNavigationPlace() const {
  if (m_untitled || m_transient) {
    return std::nullopt;
  }
  return NavigationPlace{GetAccount(), GetCaretLocation()};
}

FileLocation FilePage::GetCaretLocation() const {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  const int pos = ctrl->GetCurrentPos();
  const int line = ctrl->LineFromPosition(pos);
  return {GetAccountPath(), line + 1, pos - ctrl->PositionFromLine(line) + 1};
}

void FilePage::AddNavigationTools() {
  const auto &bitmaps = AppManager::Get().GetBitmaps();
  m_toolbar->AddSeparator();
  toolbar::AddTool(m_toolbar, ID_OUTLINE, _("Document Outline"),
                   bitmaps.Get("outline", false),
                   _("Document Outline") + "\nCtrl+Shift+O");
  m_toolbar->Bind(wxEVT_TOOL, &FilePage::OnOutlineTool, this, ID_OUTLINE);
  toolbar::AddTool(m_toolbar, ID_NAVIGATE_BACK, _("Navigate Back"),
                   bitmaps.Get("navigate-back", false),
                   _("Navigate Back") + "\n" +
                       MainNotebook::GetNavigateKey(true));
  toolbar::AddTool(m_toolbar, ID_NAVIGATE_FORWARD, _("Navigate Forward"),
                   bitmaps.Get("navigate-forward", false),
                   _("Navigate Forward") + "\n" +
                       MainNotebook::GetNavigateKey(false));
  for (const int id : {ID_NAVIGATE_BACK, ID_NAVIGATE_FORWARD}) {
    m_toolbar->Bind(wxEVT_TOOL, &FilePage::OnNavigateTool, this, id);
    m_toolbar->Bind(wxEVT_UPDATE_UI, &FilePage::OnNavigateUI, this, id);
  }
}

void FilePage::OnOutlineTool(wxCommandEvent &) { ShowOutline(); }

void FilePage::AddTerminalTool() {
  // The terminal pane is shared by all the pages of the session
  m_toolbar->AddSeparator();
  toolbar::AddTool(m_toolbar, ID_TERMINAL, _("Terminal"),
                   AppManager::Get().GetBitmaps().Get("terminal", false),
                   _("Show or hide the terminal of this session") + "\nF6");
  m_toolbar->Bind(wxEVT_TOOL, &FilePage::OnTerminalTool, this, ID_TERMINAL);
  m_toolbar->Bind(wxEVT_UPDATE_UI, &FilePage::OnTerminalToolUI, this,
                  ID_TERMINAL);
}

void FilePage::OnTerminalTool(wxCommandEvent &) {
  if (SessionHost *host = GetHost()) {
    host->ToggleTerminalPane();
  }
}

void FilePage::OnTerminalToolUI(wxUpdateUIEvent &event) {
  const SessionHost *host = GetHost();
  event.Enable(host != nullptr && host->CanToggleTerminalPane());
}

void FilePage::AddConvertTool() {
  m_toolbar->AddSeparator();
  toolbar::AddTool(m_toolbar, ID_CONVERT, _("Editor Converter"),
                   AppManager::Get().GetBitmaps().Get("convert", false),
                   _("Convert the line endings and the indentation"));
  m_toolbar->Bind(wxEVT_TOOL, &FilePage::OnConvertTool, this, ID_CONVERT);
  m_toolbar->Bind(wxEVT_UPDATE_UI, &FilePage::OnConvertUI, this, ID_CONVERT);
}

void FilePage::OnConvertTool(wxCommandEvent &) { ShowConverter(); }

void FilePage::OnConvertUI(wxUpdateUIEvent &event) {
  event.Enable(CanConvert());
}

void FilePage::ShowConverter() {
  if (!CanConvert()) {
    return;
  }
  EditorConverterDlg dlg(this, m_editor->GetFormat(),
                         m_editor->IsIndentFixed());
  if (dlg.ShowModal() == wxID_OK) {
    m_editor->Convert(dlg.GetFormat());
  }
}

void FilePage::OnNavigateTool(wxCommandEvent &event) {
  MainNotebook *book = GetMainView()->GetSessionsBook();
  if (event.GetId() == ID_NAVIGATE_BACK) {
    book->NavigateBack();
  } else {
    book->NavigateForward();
  }
}

void FilePage::OnNavigateUI(wxUpdateUIEvent &event) {
  const MainNotebook *book = GetMainView()->GetSessionsBook();
  event.Enable(event.GetId() == ID_NAVIGATE_BACK ? book->CanNavigateBack()
                                                 : book->CanNavigateForward());
}

wxString FilePage::GetDefinitionLabel(const LspLocation &location) const {
  // Inside the folder of the session: the path from that folder.
  const ISession *session = GetSession();
  const wxString path =
      session != nullptr ? session->GetAccount().GetPathInRootDir(location.path)
                         : location.path;
  return wxString::Format("%s:%d", path, location.line);
}

void FilePage::AppendDefinitionItems(
    wxMenu *menu, const std::vector<LspLocation> &locations) {
  const int count = std::min<int>(locations.size(), kMaxDefinitions);
  for (int i = 0; i < count; ++i) {
    menu->Append(ID_DEFINITION_FIRST + i, GetDefinitionLabel(locations[i]));
  }
  if (count < static_cast<int>(locations.size())) {
    // Said, not cut in silence; it does nothing.
    menu->Append(wxID_ANY,
                 wxString::Format(_("... and %d more"),
                                  static_cast<int>(locations.size()) - count))
        ->Enable(false);
  }
}

void FilePage::ShowDefinitionMenu(const std::vector<LspLocation> &locations,
                                  const std::optional<NavigationPlace> &from) {
  wxMenu menu;
  AppendDefinitionItems(&menu, locations);
  menu.Bind(
      wxEVT_MENU,
      [this, locations, from](wxCommandEvent &event) {
        OpenDefinition(locations[event.GetId() - ID_DEFINITION_FIRST], from);
      },
      ID_DEFINITION_FIRST, ID_DEFINITION_FIRST + kMaxDefinitions - 1);
  // Where the caret is: the answer came later, and the mouse may be far away.
  m_editor->GetCtrl()->PopupMenu(&menu, GetCaretPoint());
}

wxPoint FilePage::GetCaretPoint() const {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  const int pos = ctrl->GetCurrentPos();
  wxPoint point = ctrl->PointFromPosition(pos);
  point.y += ctrl->TextHeight(ctrl->LineFromPosition(pos)); // Below the line
  // The caret may be out of the view (the user scrolled): the menu stays in it.
  const wxSize size = ctrl->GetClientSize();
  point.x = std::clamp(point.x, 0, size.x);
  point.y = std::clamp(point.y, 0, size.y);
  return point;
}

bool FilePage::IsInMargin(const wxPoint &screenPos) const {
  if (screenPos == wxDefaultPosition) {
    return false; // The menu key
  }
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  int width = 0;
  for (int margin = 0; margin < ctrl->GetMarginCount(); ++margin) {
    width += ctrl->GetMarginWidth(margin);
  }
  return ctrl->ScreenToClient(screenPos).x < width;
}

void FilePage::MoveCaretToMouse(const wxPoint &screenPos) {
  if (screenPos == wxDefaultPosition) {
    return; // The menu key: the caret is where the user is
  }
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  const int pos = ctrl->PositionFromPoint(ctrl->ScreenToClient(screenPos));
  if (pos != wxSTC_INVALID_POSITION &&
      (pos < ctrl->GetSelectionStart() || pos > ctrl->GetSelectionEnd())) {
    ctrl->GotoPos(pos);
  }
}

void FilePage::OnEditorContextMenu(wxContextMenuEvent &event) {
  const wxPoint screenPos = event.GetPosition();
  if (IsInMargin(screenPos)) {
    return; // The line numbers and the bookmarks have no menu
  }
  MoveCaretToMouse(screenPos);
  wxMenu menu;
  AppendCodeNavigationItems(&menu);
  menu.AppendSeparator();
  AppendEditItems(&menu);
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  // At the mouse, or at the caret when the menu key opened it.
  ctrl->PopupMenu(&menu, screenPos == wxDefaultPosition
                             ? GetCaretPoint()
                             : ctrl->ScreenToClient(screenPos));
}

void FilePage::AppendCodeNavigationItems(wxMenu *menu) {
  menu->Append(XRCID("find-definition"), _("Find Definition\tF12"));
  menu->Bind(
      wxEVT_MENU, [this](wxCommandEvent &) { FindDefinition(); },
      XRCID("find-definition"));
  menu->Append(XRCID("find-references"), _("Find References\tShift+F12"));
  menu->Bind(
      wxEVT_MENU, [this](wxCommandEvent &) { FindReferences(); },
      XRCID("find-references"));
  AppendCppSwapItem(menu);
}

void FilePage::AppendCppSwapItem(wxMenu *menu) {
  const CppCounterpartFinder finder{GetAccount(), GetAccountPath()};
  if (!finder.IsKnownCppFile()) {
    return;
  }
  const int id = XRCID("swap-cpp-file");
  menu->Append(id, finder.IsHeader() ? _("Swap To Source File")
                                     : _("Swap To Header File"))
      ->Enable(!m_cppSwapBusy);
  menu->Bind(wxEVT_MENU, [this](wxCommandEvent &) { SwapCppFile(); }, id);
}

void FilePage::AppendEditItems(wxMenu *menu) {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  const bool hasSelection =
      ctrl->GetSelectionStart() != ctrl->GetSelectionEnd();
  AppendEditItem(menu, wxID_UNDO, ctrl->CanUndo());
  AppendEditItem(menu, wxID_REDO, ctrl->CanRedo());
  menu->AppendSeparator();
  AppendEditItem(menu, wxID_CUT, hasSelection && ctrl->IsEditable());
  AppendEditItem(menu, wxID_COPY, hasSelection);
  AppendEditItem(menu, wxID_PASTE, ctrl->CanPaste());
  menu->AppendSeparator();
  AppendEditItem(menu, wxID_SELECTALL, true);
}

void FilePage::SwapCppFile() {
  CppCounterpartFinder finder{GetAccount(), GetAccountPath()};
  if (!finder.IsKnownCppFile() || m_cppSwapBusy) {
    return;
  }
  if (m_cppSwapThread.joinable()) {
    m_cppSwapThread.join();
  }
  StartCppCounterpartLookup(std::move(finder));
}

void FilePage::StartCppCounterpartLookup(CppCounterpartFinder finder) {
  m_cppSwapBusy = true;
  m_stopCppSwap.store(false);
  GetMainFrame()->SetActivityText(_("Looking for the C++ counterpart"));
  wxEvtHandler *target = GetEventHandler();
  m_cppSwapThread =
      std::thread([finder = std::move(finder), target, stop = &m_stopCppSwap] {
        const StatusOr<wxString> result = finder.Find(*stop);
        if (stop->load()) {
          return;
        }
        CppCounterpartEvent event(wxEVT_CPP_COUNTERPART_FOUND);
        event.SetStatus(result.ok() ? Status::Ok() : result.status());
        if (result.ok()) {
          event.SetPath(result.value());
        }
        wxQueueEvent(target, event.Clone());
      });
}

void FilePage::OnCppCounterpartFound(CppCounterpartEvent &event) {
  m_cppSwapBusy = false;
  GetMainFrame()->ClearActivityText();
  if (!IsShownOnScreen()) {
    return;
  }
  if (!event.GetStatus().ok()) {
    GetMainFrame()->SetActivityText(event.GetStatus().message());
    return;
  }
  if (event.GetPath().empty()) {
    GetMainFrame()->SetActivityText(_("No C++ counterpart found"));
    return;
  }
  GetMainView()->GetSessionsBook()->FindOrOpenFile(GetAccount(),
                                                   {event.GetPath()});
}

void FilePage::AppendEditItem(wxMenu *menu, int id, bool enabled) {
  menu->Append(id)->Enable(enabled);
  // The menu lives only for the PopupMenu() call, and the page outlives it.
  menu->Bind(wxEVT_MENU, &FilePage::OnEditCommand, this, id);
}

void FilePage::OnEditCommand(wxCommandEvent &event) {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  switch (event.GetId()) {
  case wxID_UNDO:
    return ctrl->Undo();
  case wxID_REDO:
    return ctrl->Redo();
  case wxID_CUT:
    return ctrl->Cut();
  case wxID_COPY:
    return ctrl->Copy();
  case wxID_PASTE:
    return ctrl->Paste();
  case wxID_SELECTALL:
    return ctrl->SelectAll();
  default:
    return;
  }
}

void FilePage::CancelReload() {
  if (m_reloadState) {
    m_reloadState->Discard();
    m_reloadState.reset();
  }
}

void FilePage::LoadUntitled() {
  m_untitled = true;
  m_watch.reset(); // Not a file: the constructor did not know yet
  m_editor->SetText(wxEmptyString);
  m_editor->SetEditable(true);
  m_searchBar->EnableReplace(CanReplace());
}

void FilePage::LoadText(const wxString &text) {
  m_transient = true;
  m_watch.reset(); // Not a file: the constructor did not know yet
  LoadRemote(text, /*editable=*/false);
}

wxString FilePage::GetDisplayName() const {
  wxString folder;
  wxString name;
  if (IsRemote()) {
    folder = m_path.BeforeLast('/').AfterLast('/');
    name = m_path.AfterLast('/');
  } else {
    const wxFileName fn(m_path);
    const wxArrayString dirs = fn.GetDirs();
    if (!dirs.empty()) {
      folder = dirs[dirs.GetCount() - 1];
    }
    name = fn.GetFullName();
  }
  if (name.empty()) {
    return m_path;
  }
  return folder.empty() ? name : folder + "/" + name;
}

wxString FilePage::GetTabLabel() const {
  if (AppManager::Get().GetPrefs().fileTabShowsFolder) {
    return GetDisplayName();
  }
  const wxString name =
      IsRemote() ? m_path.AfterLast('/') : wxFileName(m_path).GetFullName();
  return name.empty() ? m_path : name;
}

Account FilePage::GetAccount() const {
  return FileOrigin(m_path, m_remoteAccount).GetAccount();
}

wxString FilePage::GetAccountPath() const {
  return FileOrigin(m_path, m_remoteAccount).GetAccountPath();
}

wxBitmapBundle FilePage::GetTabIcon() const {
  return TabIcon(AppManager::Get().GetBitmaps().GetFileIcon(
                     GetPath(), wxSystemSettings::GetAppearance().IsDark(),
                     GetFirstLine()),
                 IsModified());
}

SessionHost *FilePage::GetHost() const {
  return SessionHost::FindHostFrom(this);
}

wxString FilePage::GetDirectory() const {
  const wxString path = GetAccountPath();
  if (GetAccount().IsLocalHost()) {
    return wxFileName(path).GetPath();
  }
  // A Linux path (a remote host, WSL).
  wxString dir = path.BeforeLast('/');
  if (dir.empty() && path.StartsWith("/")) {
    dir = "/"; // A file at the root
  }
  return dir;
}

wxString FilePage::GetFolder() const {
  if (IsRemote()) {
    wxString dir = m_path.BeforeLast('/');
    if (dir.empty() && m_path.StartsWith("/")) {
      dir = "/"; // A file at the root
    }
    return m_remoteAccount.GetName() + ":" + dir;
  }
  return wxFileName(m_path).GetPath();
}

bool FilePage::SaveAsync() {
  if (!IsRemote() || m_saving || !m_editor->IsEditable()) {
    return false;
  }
  if (m_saveThread.joinable()) {
    m_saveThread.join(); // The previous upload finished; reap its thread.
  }

  m_saving = true;
  const std::string bytes = m_editor->GetText().ToStdString(wxConvUTF8);

  // Optimistically mark the document clean. Anything typed while the upload
  // runs makes it dirty again on its own, and FileSaved() re-marks it dirty if
  // the upload fails.
  m_editor->GetCtrl()->SetSavePoint();

  FileEvent event{wxEVT_FILE_SAVE_STARTED};
  event.SetPath(m_path);
  event.SetAccount(m_remoteAccount);
  EventNotifier::Get()->AddPendingEvent(event);

  // The thread gets copies of the data it needs, never touches the UI, and
  // reports back by posting an event to this page, which stays alive until the
  // destructor has joined the thread.
  m_saveThread =
      std::thread([this, remote = m_remoteAccount, path = m_path, bytes]() {
        CallAfter(&FilePage::FileSaved,
                  SftpClient::WriteFile(remote.GetName(), remote.GetUser(),
                                        path, bytes));
      });
  return true;
}

void FilePage::FileSaved(const Status &status) {
  m_saving = false;
  if (!status.ok() && !IsModified()) {
    MarkModified(); // The file was not saved after all.
  }

  // Always report the outcome, and do it before the (modal) error dialog so
  // that MainView's bookkeeping (activity indicator, close-after-save) does
  // not wait for the user to dismiss it.
  FileEvent event{wxEVT_FILE_SAVE_DONE};
  event.SetPath(m_path);
  event.SetAccount(m_remoteAccount);
  event.SetStatusCode(status);
  EventNotifier::Get()->AddPendingEvent(event);
  if (status.ok()) {
    SendSaved();
    RequestSemanticHighlights(); // The colours follow what was saved
  }

  if (!status.ok()) {
    ::wxMessageBox(status.message(), "Kennel", wxOK | wxICON_ERROR, this);
  }
}

void FilePage::MarkModified() {
  // wxStyledTextCtrl::MarkDirty() is not implemented, so make an edit that
  // leaves the text unchanged but moves the document off its save point.
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  EditableLocker editable{ctrl};
  ctrl->BeginUndoAction();
  ctrl->InsertText(0, " ");
  ctrl->DeleteRange(0, 1);
  ctrl->EndUndoAction();
}

bool FilePage::Save() {
  if (m_untitled) {
    return SaveAs();
  }
  if (IsRemote()) {
    return false; // Remote files save through SaveAsync().
  }
  if (!m_editor->CanSave()) {
    return false;
  }
  if (!WriteToDisk()) {
    ::wxMessageBox(wxString() << _("Could not write file:\n") << m_path,
                   "Kennel", wxOK | wxICON_ERROR, this);
    return false;
  }
  SendSaved();
  RequestSemanticHighlights(); // The colours follow what was saved
  return true;
}

std::optional<wxString> FilePage::AskSavePath() {
  // A file that is open in another tab is not a choice: two pages would have
  // the same key.
  for (;;) {
    wxFileDialog dialog(this, _("Save File"), wxEmptyString, m_path,
                        _("All files (*.*)|*.*"),
                        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dialog.ShowModal() != wxID_OK) {
      return std::nullopt;
    }
    const wxString path = wxFileName(dialog.GetPath()).GetFullPath();
    FilePage *other = GetMainView()->GetSessionsBook()->FindFile(path);
    if (other == nullptr || other == this) {
      return path;
    }
    ::wxMessageBox(
        wxString::Format(_("%s is already open in another tab.\nChoose another "
                           "file, or close that tab first."),
                         path),
        "Kennel", wxOK | wxICON_INFORMATION, this);
  }
}

bool FilePage::SaveAs() {
  const std::optional<wxString> path = AskSavePath();
  if (!path) {
    return false;
  }
  if (!m_editor->SaveAs(*path)) {
    ::wxMessageBox(wxString() << _("Could not write file:\n") << *path,
                   "Kennel", wxOK | wxICON_ERROR, this);
    return false;
  }
  AdoptPath(*path);
  return true;
}

void FilePage::AdoptPath(const wxString &path) {
  const wxString oldPath = GetAccountPath();
  // The server has the file under the old name (the ID of the editor stays):
  // it is closed there before the name changes.
  LspManager::Get().NotifyClosed(this);
  m_path = path;
  m_untitled = false;
  WatchFile();
  DetectEditorLanguage();
  NotifyLanguageServer(); // The new name is another file for the server
  FileEvent changed{wxEVT_FILE_PATH_CHANGED};
  changed.SetEventObject(this);
  changed.SetPath(path);
  changed.SetOldPath(oldPath);
  EventNotifier::Get()->AddPendingEvent(changed);
  SendSaved();
}

void FilePage::FocusEditor() { m_editor->GetCtrl()->SetFocus(); }

FileViewState FilePage::GetViewState() const {
  const wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  return {ctrl->GetAnchor(), ctrl->GetCurrentPos(),
          ctrl->GetFirstVisibleLine()};
}

void FilePage::SetViewState(const FileViewState &state) {
  ++m_viewSerial; // A centring that is still pending would undo this
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  ctrl->SetAnchor(state.anchor);
  ctrl->SetCurrentPos(state.caret);
  ctrl->SetFirstVisibleLine(state.firstLine);
}

void FilePage::GotoLine(int line, int column, int length) {
  m_editor->GotoLine(line, column, length);
  // Deferred: a page that was not showing yet has no size to centre in. Only
  // the last call centres.
  const int serial = ++m_viewSerial;
  CallAfter([this, serial] {
    if (serial == m_viewSerial) {
      m_editor->GetCtrl()->VerticalCentreCaret();
    }
  });
}

void FilePage::GotoLocation(const FileLocation &where) {
  GotoLine(where.line, where.column, where.length);
  if (where.selectWord) {
    m_editor->SelectWordAtCaret();
  }
}

void FilePage::OnKeyDown(wxKeyEvent &event) {
  // Cmd+S on macOS, Ctrl+S elsewhere.
  if (event.GetKeyCode() == 'S' && event.GetModifiers() == wxMOD_CONTROL) {
    if (IsRemote()) {
      SaveAsync();
    } else {
      Save();
    }
    return;
  }
  // Find (Ctrl+F) is in AcceleratorInterceptor, as it is the same for the
  // terminals. Replace is in the search bar.
  event.Skip();
}

void FilePage::PublishStatus() {
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  const int pos = ctrl->GetCurrentPos();
  wxString text =
      wxString::Format(_("Ln %d, Col %d"), ctrl->LineFromPosition(pos) + 1,
                       ctrl->GetColumn(pos) + 1);
  const int from = ctrl->GetSelectionStart();
  const int to = ctrl->GetSelectionEnd();
  if (from != to) {
    // Characters, not bytes: the text is UTF-8.
    text << wxString::Format(_(" (%d selected)"),
                             ctrl->CountCharacters(from, to));
  }
  GetMainFrame()->SetEditorStatus(text);
}

void FilePage::OnSavePointChanged(wxStyledTextEvent &event) {
  event.Skip();
  // The tab shows whether the file is modified.
  FileEvent changed{wxEVT_FILE_MODIFIED_CHANGED};
  changed.SetEventObject(this);
  changed.SetPath(m_path);
  changed.SetInt(IsModified() ? 1 : 0);
  EventNotifier::Get()->AddPendingEvent(changed);
  // A file that is reloaded in the background does not take the title.
  if (IsShownOnScreen()) {
    ShowPathInTitle();
  }
}

void FilePage::ShowPathInTitle() {
  wxFrame *frame = static_cast<wxFrame *>(wxTheApp->GetTopWindow());
  frame->SetLabel((m_editor->GetCtrl()->IsModified()
                       ? wxString::FromUTF8("💾 ") // U+1F4BE floppy disk
                       : wxString{}) +
                  m_path);
}

void FilePage::OnSave(wxCommandEvent &event) {
  wxUnusedVar(event);
  if (!m_untitled && !m_editor->IsModified()) {
    return;
  }
  if (IsRemote()) {
    SaveAsync();
  } else {
    Save();
  }
}

void FilePage::SendSaved() {
  FileEvent event{wxEVT_FILE_SAVED};
  event.SetEventObject(this);
  event.SetEditorUID(m_uid);
  event.SetPath(GetAccountPath());
  event.SetAccount(GetAccount());
  EventNotifier::Get()->AddPendingEvent(event);
}

void FilePage::OnSaveUI(wxUpdateUIEvent &event) {
  event.Enable(m_editor && (m_untitled || m_editor->IsModified()));
}

void FilePage::OnReload(wxCommandEvent &) { Reload(); }

void FilePage::Reload() {
  if (m_transient || m_untitled) {
    return; // Not a file: there is nothing to read again
  }
  if (m_saving) {
    return; // The upload is not done: what is reloaded now may be the old copy.
  }
  if (IsModified() &&
      ::wxMessageBox(
          wxString::Format(_("Discard your changes to %s and reload it?"),
                           GetDisplayName()),
          "Kennel", wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) != wxYES) {
    return;
  }

  if (IsRemote()) {
    ReloadRemote();
  } else if (!LoadAgain()) {
    ::wxMessageBox(wxString::Format(_("Could not open %s"), m_path), "Kennel",
                   wxOK | wxICON_ERROR, this);
  }
}

void FilePage::ReloadRemote() {
  // Read on a worker thread by MainView, which then replaces the text
  // (LoadRemote()): the state is put back then. A state that is still here is
  // of a reload that did not give a text: it is dropped, not put back.
  CancelReload();
  if (GetMainView()->GetSessionsBook()->ReloadRemoteFile(m_remoteAccount,
                                                         m_path)) {
    m_reloadState = std::make_unique<EditorState>(*m_editor);
  }
}

// ---------------------------------------------------------------------------
// Find and Replace
// ---------------------------------------------------------------------------

wxString FilePage::GetFindWhat() const {
  return SearchBar::TextFromSelection(m_editor->GetCtrl()->GetSelectedText());
}

SearchTarget FilePage::GetSearchTarget() const {
  const Account account = GetAccount();
  const wxString path = GetAccountPath();
  wxString folder;
  if (account.IsLocalHost()) {
    folder = wxFileName(path).GetPath();
  } else {
    folder = path.BeforeLast('/');
    if (folder.empty() && path.StartsWith("/")) {
      folder = "/"; // A file at the root
    }
  }
  return {account, folder};
}

void FilePage::ShowFind() {
  if (!m_searchBar->IsShown()) {
    m_searchBar->SetOptions(m_findOptions);
    m_searchBar->Show();
    Layout();
  }
  m_searchBar->EnableReplace(CanReplace());
  // The selected text (its first line) is what the user looks for.
  const wxString selected = GetFindWhat();
  m_searchBar->Activate(selected.empty() ? m_findText : selected);
}

int FilePage::FindSearchFlags() const {
  int result = 0;
  if (m_findOptions & SearchBar::kMatchCase) {
    result |= wxSTC_FIND_MATCHCASE;
  }
  if (m_findOptions & SearchBar::kWholeWord) {
    result |= wxSTC_FIND_WHOLEWORD;
  }
  return result;
}

bool FilePage::FindIn(bool forward, bool incremental) {
  const wxString what = m_findText;
  if (what.empty()) {
    return false;
  }

  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  ctrl->SetSearchFlags(FindSearchFlags());
  const int length = ctrl->GetLength();
  // A target that ends before it starts is searched backwards.
  auto search = [&](int start, int end) {
    ctrl->SetTargetStart(start);
    ctrl->SetTargetEnd(end);
    return ctrl->SearchInTarget(what);
  };

  int found;
  bool wrapped = false;
  if (forward) {
    found = search(incremental ? ctrl->GetSelectionStart()
                               : ctrl->GetSelectionEnd(),
                   length);
    if (found == wxNOT_FOUND) {
      wrapped = true;
      found = search(0, length);
    }
  } else {
    found = search(ctrl->GetSelectionStart(), 0);
    if (found == wxNOT_FOUND) {
      wrapped = true;
      found = search(length, 0);
    }
  }

  if (found == wxNOT_FOUND) {
    GetMainFrame()->SetActivityText(
        wxString::Format(_("\"%s\" was not found"), what));
    return false;
  }

  ctrl->SetSelection(ctrl->GetTargetStart(), ctrl->GetTargetEnd());
  ctrl->EnsureCaretVisible();
  ctrl->VerticalCentreCaret(); // The match is in the middle of the editor
  if (wrapped) {
    GetMainFrame()->SetActivityText(
        forward ? _("Search continued from the top")
                : _("Search continued from the bottom"));
  } else {
    GetMainFrame()->ClearActivityText();
  }
  return true;
}

void FilePage::FindNext(bool forward) {
  const wxString selected = GetFindWhat();
  if (!selected.empty()) {
    // Text is selected: that is what to look for. The search bar shows (the
    // focus stays in the editor, for the next F3) and has that text; then it
    // is the same search as for any other text, from the selection.
    if (!m_searchBar->IsShown()) {
      m_searchBar->SetOptions(m_findOptions);
      m_searchBar->EnableReplace(CanReplace());
      m_searchBar->Show();
      Layout();
    }
    const bool caseMatters = (m_findOptions & SearchBar::kMatchCase) != 0;
    if (!selected.IsSameAs(m_findText, caseMatters)) {
      m_findText = selected;
      m_searchBar->SetText(selected);
    }
  } else if (m_findText.empty()) {
    ShowFind();
    return;
  }
  FindIn(forward);
}

void FilePage::TakeSearch(const wxCommandEvent &event) {
  m_findText = event.GetString();
  m_findOptions =
      event.GetInt() & (SearchBar::kWholeWord | SearchBar::kMatchCase);
}

void FilePage::OnSearchBarFind(wxCommandEvent &event) {
  TakeSearch(event);
  if (m_findText.empty()) {
    GetMainFrame()->ClearActivityText();
    return;
  }
  const int flags = event.GetInt();
  FindIn((flags & SearchBar::kForward) != 0 ||
             (flags & SearchBar::kIncremental) != 0,
         (flags & SearchBar::kIncremental) != 0);
}

void FilePage::OnSearchBarReplace(wxCommandEvent &event) {
  TakeSearch(event);
  if (!CanReplace()) {
    return;
  }

  // The match that is selected is replaced; with anything else selected this
  // finds the next match first, as the user expects.
  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  // Search the selection with the options of the bar (whole word, case): it
  // is a match only if the match is all of it.
  bool matches = false;
  if (!m_findText.empty()) {
    const int from = ctrl->GetSelectionStart();
    const int to = ctrl->GetSelectionEnd();
    ctrl->SetSearchFlags(FindSearchFlags());
    ctrl->SetTargetStart(from);
    ctrl->SetTargetEnd(to);
    matches = from != to && ctrl->SearchInTarget(m_findText) != wxNOT_FOUND &&
              ctrl->GetTargetStart() == from && ctrl->GetTargetEnd() == to;
  }
  if (matches) {
    ctrl->ReplaceSelection(m_searchBar->GetReplaceText());
  }
  FindIn(true);
}

void FilePage::OnSearchBarReplaceAll(wxCommandEvent &event) {
  TakeSearch(event);
  const wxString what = m_findText;
  if (!CanReplace() || what.empty()) {
    return;
  }

  wxStyledTextCtrl *ctrl = m_editor->GetCtrl();
  const wxString with = m_searchBar->GetReplaceText();
  ctrl->SetSearchFlags(FindSearchFlags());
  int count = 0;
  int from = 0;
  // One undo step for all of them.
  ctrl->BeginUndoAction();
  for (;;) {
    ctrl->SetTargetStart(from);
    ctrl->SetTargetEnd(ctrl->GetLength());
    if (ctrl->SearchInTarget(what) == wxNOT_FOUND) {
      break;
    }
    const int start = ctrl->GetTargetStart();
    // The length (in bytes) of the replacement: the search goes on after it.
    from = start + ctrl->ReplaceTarget(with);
    ++count;
  }
  ctrl->EndUndoAction();

  GetMainFrame()->SetActivityText(
      count == 0 ? wxString::Format(_("\"%s\" was not found"), what)
                 : wxString::Format(wxPLURAL("Replaced %d occurrence",
                                             "Replaced %d occurrences", count),
                                    count));
}

void FilePage::OnSearchBarClose(wxCommandEvent &event) {
  wxUnusedVar(event);
  m_searchBar->Hide();
  Layout();
  FocusEditor();
}
