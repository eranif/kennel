#include "core/lsp/LspClient.h"

#include "core/EventNotifier.hpp"
#include "core/Globals.hpp"
#include "core/IManager.h"
#include "core/Logger.h"
#include "core/json.hpp"
#include "core/lsp/LspDefinition.h"
#include "core/lsp/LspDocumentSymbol.h"
#include "core/lsp/LspSemanticTokens.h"
#include "core/lsp/LspUri.h"
#include "core/lsp/LspWorkspaceSymbol.h"

#include <atomic>
#include <iterator>
#include <utility>
#include <vector>
#include <wx/utils.h>

using json = nlohmann::json;

wxDEFINE_EVENT(wxEVT_LSP_CLIENT_READY, wxCommandEvent);
wxDEFINE_EVENT(wxEVT_LSP_CLIENT_FAILED, wxCommandEvent);

LspClient::LspClient(const LspServerKey &key, const wxString &program)
    : m_key(key), m_server(this, key.GetTransportType(), key.m_kind, program,
                           key.m_account.GetName(), key.m_account.GetUser()),
      m_framer(this) {}

LspClient::~LspClient() = default;

namespace {
// The kinds of tokens that the client understands (semantic tokens).
const char *const kSemanticTokenTypes[] = {
    "namespace",  "type",          "class",     "enum",     "interface",
    "struct",     "typeParameter", "parameter", "variable", "property",
    "enumMember", "event",         "function",  "method",   "macro",
    "keyword",    "modifier",      "comment",   "string",   "number",
    "regexp",     "operator",      "decorator"};
} // namespace

Status LspClient::Start() {
  Status started = m_server.Start();
  if (!started.ok()) {
    return started;
  }
  return SendInitialize();
}

std::string LspClient::GetTextDocumentCapabilities() const {
  const json semanticTokens = {
      {"requests", {{"full", true}}},
      {"tokenTypes", std::vector<std::string>(std::begin(kSemanticTokenTypes),
                                              std::end(kSemanticTokenTypes))},
      {"tokenModifiers", json::array()},
      {"formats", json::array({"relative"})}};
  const json textDocument = {
      {"synchronization", {{"didSave", true}}},
      {"semanticTokens", semanticTokens},
      {"documentSymbol",
       json::parse(LspDocumentSymbols().GetClientCapability())},
      {"completion", json::parse(LspCompletions().GetClientCapability())},
      {"signatureHelp", json::parse(LspSignatureHelp().GetClientCapability())}};
  return textDocument.dump();
}

std::string LspClient::GetClientCapabilities() const {
  // What this client can do. More is added with the features that use it.
  const json capabilities = {
      {"general", {{"positionEncodings", json::array({"utf-8", "utf-16"})}}},
      {"textDocument", json::parse(GetTextDocumentCapabilities())},
      {"workspace",
       {{"symbol", json::parse(LspWorkspaceSymbols().GetClientCapability())}}}};
  return capabilities.dump();
}

Status LspClient::SendInitialize() {
  const json params = {
      {"processId", static_cast<int>(wxGetProcessId())},
      {"clientInfo", {{"name", "Kennel"}}},
      {"rootUri",
       LspUri(m_key.m_account.GetRootDir()).GetUri().ToStdString(wxConvUTF8)},
      {"capabilities", json::parse(GetClientCapabilities())},
  };
  m_initializeId = 1;
  KLOG_DEBUG() << "LSP | sending initialize, root: "
               << params["rootUri"].get<std::string>();
  const json request = {{"jsonrpc", "2.0"},
                        {"id", m_initializeId},
                        {"method", "initialize"},
                        {"params", params}};
  return Send(request.dump());
}

Status LspClient::Send(const std::string &body) {
  return m_server.Send("Content-Length: " + std::to_string(body.size()) +
                       "\r\n\r\n" + body);
}

Status LspClient::SendNotification(const std::string &method,
                                   const std::string &params) {
  // The envelope is written by hand: `params` holds the whole text of a file
  // and is not parsed again.
  return Send("{\"jsonrpc\":\"2.0\",\"method\":" + json(method).dump() +
              ",\"params\":" + params + "}");
}

Status LspClient::DidOpen(const wxString &path, LspLanguage language,
                          int version, const wxString &text) {
  // The name that the protocol gives to the language.
  std::string languageId;
  switch (language) {
  case LspLanguage::kC:
    languageId = "c";
    break;
  case LspLanguage::kObjectiveC:
    languageId = "objective-c";
    break;
  case LspLanguage::kObjectiveCpp:
    languageId = "objective-cpp";
    break;
  case LspLanguage::kGo:
    languageId = "go";
    break;
  case LspLanguage::kRust:
    languageId = "rust";
    break;
  case LspLanguage::kPython:
    languageId = "python";
    break;
  case LspLanguage::kPhp:
    languageId = "php";
    break;
  case LspLanguage::kCpp:
  case LspLanguage::kNone:
    languageId = "cpp";
    break;
  }
  const json params = {{"textDocument",
                        {{"uri", LspUri(path).GetUri().ToStdString(wxConvUTF8)},
                         {"languageId", languageId},
                         {"version", version},
                         {"text", text.ToStdString(wxConvUTF8)}}}};
  KLOG_DEBUG() << "LSP | didOpen " << path;
  return SendNotification("textDocument/didOpen", params.dump());
}

Status LspClient::DidChange(const wxString &path, int version,
                            const wxString &text) {
  // The whole text: one change without a range.
  const json params = {
      {"textDocument",
       {{"uri", LspUri(path).GetUri().ToStdString(wxConvUTF8)},
        {"version", version}}},
      {"contentChanges",
       json::array({json{{"text", text.ToStdString(wxConvUTF8)}}})}};
  KLOG_DEBUG() << "LSP | didChange " << path << ", version " << version;
  return SendNotification("textDocument/didChange", params.dump());
}

StatusOr<int> LspClient::RequestSemanticTokens(const wxString &path) {
  const json params = {
      {"textDocument",
       {{"uri", LspUri(path).GetUri().ToStdString(wxConvUTF8)}}}};
  KLOG_DEBUG() << "LSP | semanticTokens/full " << path;
  return SendRequest("textDocument/semanticTokens/full", params.dump());
}

StatusOr<int> LspClient::SendRequest(const std::string &method,
                                     const std::string &params) {
  const int id = m_nextProtocolId++;
  const Status sent = Send("{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(id) +
                           ",\"method\":" + json(method).dump() +
                           ",\"params\":" + params + "}");
  if (!sent.ok()) {
    return sent;
  }
  return id;
}

bool LspClient::NotifyOpened(IEditor *editor) {
  // Until the handshake is done the server is not ready for anything.
  if (editor == nullptr || m_serverCapabilities.empty()) {
    return false;
  }
  const wxString path = editor->GetFilePath();
  const uint64_t changeCounter = editor->GetChangeCounter();
  // The change counter is the version of the text: it goes up with each change
  // and never goes back.
  const int version = static_cast<int>(changeCounter);
  const FilePageUID editorId = editor->GetEditorUID();
  const bool isOpen = m_changeCounters.count(editorId) != 0;
  // A file that is loaded again (a reload) is open already: its text is sent as
  // a change, a document is opened once.
  const Status sent = isOpen ? DidChange(path, version, editor->GetText())
                             : DidOpen(path, editor->GetLanguageId(), version,
                                       editor->GetText());
  if (!sent.ok()) {
    KLOG_WARN() << "LSP | " << path << ": " << sent.message();
    return false;
  }
  m_changeCounters[editorId] = changeCounter;
  return true;
}

bool LspClient::SendPendingChanges(IEditor *editor) {
  if (editor == nullptr) {
    return false;
  }
  // The server has the file since NotifyOpened(), or it is not ready.
  const auto known = m_changeCounters.find(editor->GetEditorUID());
  if (known == m_changeCounters.end()) {
    return false;
  }
  // The changes since: before a request, the server answers for the text that
  // it has.
  const uint64_t changeCounter = editor->GetChangeCounter();
  if (known->second != changeCounter && !SendChange(editor)) {
    return false;
  }
  known->second = changeCounter;
  return true;
}

bool LspClient::SendChange(IEditor *editor) {
  const wxString path = editor->GetFilePath();
  const Status changed = DidChange(
      path, static_cast<int>(editor->GetChangeCounter()), editor->GetText());
  if (!changed.ok()) {
    KLOG_WARN() << "LSP | didChange " << path << ": " << changed.message();
  }
  return changed.ok();
}

RequestID LspClient::AddRequest(int protocolId, IEditor *editor,
                                RequestKind kind) {
  // One ID for all the clients: an editor may wait for answers of several.
  static std::atomic<RequestID> nextRequestId{1};
  Request request;
  request.id = nextRequestId++;
  request.kind = kind;
  request.editorId = editor->GetEditorUID();
  request.account = editor->GetAccount();
  request.path = editor->GetFilePath();
  request.changeCounter = editor->GetChangeCounter();
  m_requests.emplace(protocolId, request);
  return request.id;
}

std::optional<RequestID> LspClient::GetSemanticHighlightsFor(IEditor *editor) {
  if (!SendPendingChanges(editor)) {
    return std::nullopt;
  }
  const StatusOr<int> sent = RequestSemanticTokens(editor->GetFilePath());
  if (!sent.ok()) {
    KLOG_WARN() << "LSP | semantic tokens " << editor->GetFilePath() << ": "
                << sent.status().message();
    return std::nullopt;
  }
  return AddRequest(*sent, editor, RequestKind::kSemanticTokens);
}

std::optional<RequestID> LspClient::GetDefinitionFor(IEditor *editor, int line,
                                                     int character) {
  if (!SendPendingChanges(editor)) {
    return std::nullopt;
  }
  const StatusOr<int> sent =
      RequestDefinition(editor->GetFilePath(), line, character);
  if (!sent.ok()) {
    KLOG_WARN() << "LSP | definition " << editor->GetFilePath() << ": "
                << sent.status().message();
    return std::nullopt;
  }
  return AddRequest(*sent, editor, RequestKind::kDefinition);
}

std::optional<RequestID> LspClient::GetDocumentSymbolsFor(IEditor *editor) {
  if (!SendPendingChanges(editor)) {
    return std::nullopt;
  }
  const StatusOr<int> sent = RequestDocumentSymbols(editor->GetFilePath());
  if (!sent.ok()) {
    KLOG_WARN() << "LSP | document symbols " << editor->GetFilePath() << ": "
                << sent.status().message();
    return std::nullopt;
  }
  return AddRequest(*sent, editor, RequestKind::kDocumentSymbols);
}

StatusOr<int> LspClient::RequestDocumentSymbols(const wxString &path) {
  const json params = {
      {"textDocument",
       {{"uri", LspUri(path).GetUri().ToStdString(wxConvUTF8)}}}};
  KLOG_DEBUG() << "LSP | document symbols " << path;
  return SendRequest("textDocument/documentSymbol", params.dump());
}

std::optional<RequestID>
LspClient::GetWorkspaceSymbolsFor(IEditor *editor, const wxString &query) {
  if (editor == nullptr) {
    return std::nullopt;
  }
  const StatusOr<int> sent = RequestWorkspaceSymbols(query);
  if (!sent.ok()) {
    KLOG_WARN() << "LSP | workspace symbols '" << query
                << "': " << sent.status().message();
    return std::nullopt;
  }
  return AddRequest(*sent, editor, RequestKind::kWorkspaceSymbols);
}

StatusOr<int> LspClient::RequestWorkspaceSymbols(const wxString &query) {
  const json params = {{"query", query.ToStdString(wxConvUTF8)}};
  KLOG_DEBUG() << "LSP | workspace symbols '" << query << "'";
  return SendRequest("workspace/symbol", params.dump());
}

std::optional<RequestID> LspClient::GetReferencesFor(IEditor *editor, int line,
                                                     int character) {
  if (!SendPendingChanges(editor)) {
    return std::nullopt;
  }
  const StatusOr<int> sent =
      RequestReferences(editor->GetFilePath(), line, character);
  if (!sent.ok()) {
    KLOG_WARN() << "LSP | references " << editor->GetFilePath() << ": "
                << sent.status().message();
    return std::nullopt;
  }
  return AddRequest(*sent, editor, RequestKind::kReferences);
}

std::optional<RequestID>
LspClient::GetCompletionsFor(IEditor *editor, int line, int character,
                             const wxString &triggerCharacter) {
  if (!SendPendingChanges(editor)) {
    return std::nullopt;
  }
  const StatusOr<int> sent = RequestCompletion(editor->GetFilePath(), line,
                                               character, triggerCharacter);
  if (!sent.ok()) {
    KLOG_WARN() << "LSP | completion " << editor->GetFilePath() << ": "
                << sent.status().message();
    return std::nullopt;
  }
  return AddRequest(*sent, editor, RequestKind::kCompletion);
}

wxString LspClient::GetCompletionTriggers() const {
  return LspCompletions().GetTriggerCharacters(m_serverCapabilities);
}

StatusOr<int> LspClient::RequestCompletion(const wxString &path, int line,
                                           int character,
                                           const wxString &triggerCharacter) {
  // The kind of the trigger: 1 the user asked, 2 a trigger character.
  json context = {{"triggerKind", triggerCharacter.empty() ? 1 : 2}};
  if (!triggerCharacter.empty()) {
    context["triggerCharacter"] = triggerCharacter.ToStdString(wxConvUTF8);
  }
  const json params = {
      {"textDocument",
       {{"uri", LspUri(path).GetUri().ToStdString(wxConvUTF8)}}},
      {"position", {{"line", line}, {"character", character}}},
      {"context", context}};
  KLOG_DEBUG() << "LSP | completion " << path << " " << line << ":"
               << character;
  return SendRequest("textDocument/completion", params.dump());
}

void LspClient::OnCompletionResponse(const Request &request,
                                     const std::string &result) {
  // The text may have changed since (the user goes on typing): the editor
  // decides whether the words still fit. Only an editor that is gone has no
  // use for them.
  if (FindRequestingEditor(request) == nullptr) {
    return;
  }
  const auto items = LspCompletions().GetItems(result);
  if (!items.ok()) {
    OnRequestFailed(request, items.status().message());
    return;
  }
  SendCompletionEvent(request, *items, wxEmptyString);
}

void LspClient::SendCompletionEvent(const Request &request,
                                    const std::vector<LspCompletionItem> &items,
                                    const wxString &error) {
  LspCompletionEvent event(wxEVT_LSP_COMPLETION);
  SetRequestOnEvent(request, &event);
  event.SetItems(items);
  event.SetString(error);
  EventNotifier::Get()->ProcessEvent(event);
}

std::optional<RequestID>
LspClient::GetSignatureHelpFor(IEditor *editor, int line, int character,
                               const LspSignatureContext &context) {
  if (!SendPendingChanges(editor)) {
    return std::nullopt;
  }
  const StatusOr<int> sent =
      RequestSignatureHelp(editor->GetFilePath(), line, character, context);
  if (!sent.ok()) {
    KLOG_WARN() << "LSP | signature help " << editor->GetFilePath() << ": "
                << sent.status().message();
    return std::nullopt;
  }
  return AddRequest(*sent, editor, RequestKind::kSignatureHelp);
}

LspSignatureTriggers LspClient::GetSignatureTriggers() const {
  return LspSignatureHelp().GetTriggers(m_serverCapabilities);
}

StatusOr<int>
LspClient::RequestSignatureHelp(const wxString &path, int line, int character,
                                const LspSignatureContext &context) {
  json why = {{"triggerKind", static_cast<int>(context.kind)},
              {"isRetrigger", context.isRetrigger}};
  if (!context.character.empty()) {
    why["triggerCharacter"] = context.character.ToStdString(wxConvUTF8);
  }
  const json params = {
      {"textDocument",
       {{"uri", LspUri(path).GetUri().ToStdString(wxConvUTF8)}}},
      {"position", {{"line", line}, {"character", character}}},
      {"context", why}};
  KLOG_DEBUG() << "LSP | signature help " << path << " " << line << ":"
               << character;
  return SendRequest("textDocument/signatureHelp", params.dump());
}

void LspClient::OnSignatureHelpResponse(const Request &request,
                                        const std::string &result) {
  // As for the completion: the editor decides whether it still fits.
  if (FindRequestingEditor(request) == nullptr) {
    return;
  }
  const auto signatures = LspSignatureHelp().GetSignatures(result);
  if (!signatures.ok()) {
    OnRequestFailed(request, signatures.status().message());
    return;
  }
  SendSignatureHelpEvent(request, *signatures, wxEmptyString);
}

void LspClient::SendSignatureHelpEvent(const Request &request,
                                       const LspSignatures &signatures,
                                       const wxString &error) {
  LspSignatureHelpEvent event(wxEVT_LSP_SIGNATURE_HELP);
  SetRequestOnEvent(request, &event);
  event.SetSignatures(signatures);
  event.SetString(error);
  EventNotifier::Get()->ProcessEvent(event);
}

StatusOr<int> LspClient::RequestReferences(const wxString &path, int line,
                                           int character) {
  const json params = {
      {"textDocument",
       {{"uri", LspUri(path).GetUri().ToStdString(wxConvUTF8)}}},
      {"position", {{"line", line}, {"character", character}}},
      {"context", {{"includeDeclaration", true}}}};
  KLOG_DEBUG() << "LSP | references " << path << " " << line << ":"
               << character;
  return SendRequest("textDocument/references", params.dump());
}

StatusOr<int> LspClient::RequestDefinition(const wxString &path, int line,
                                           int character) {
  const json params = {
      {"textDocument",
       {{"uri", LspUri(path).GetUri().ToStdString(wxConvUTF8)}}},
      {"position", {{"line", line}, {"character", character}}}};
  KLOG_DEBUG() << "LSP | definition " << path << " " << line << ":"
               << character;
  return SendRequest("textDocument/definition", params.dump());
}

IEditor *LspClient::FindRequestingEditor(const Request &request) const {
  // The editor is fetched from the live application, if it is still there.
  IManager *manager = GetKennelManager();
  return manager ? manager->FindEditorByUID(request.editorId) : nullptr;
}

void LspClient::SetRequestOnEvent(const Request &request,
                                  LspEvent *event) const {
  event->SetRequestId(request.id);
  event->SetAccount(request.account);
  event->SetFilePath(request.path);
}

void LspClient::OnResponse(int id, const std::string &result,
                           const wxString &error) {
  const auto found = m_requests.find(id);
  if (found == m_requests.end()) {
    return;
  }
  const Request request = found->second;
  m_requests.erase(found);
  if (!error.empty()) {
    OnRequestFailed(request, error);
    return;
  }
  DispatchResponse(request, result);
}

void LspClient::DispatchResponse(const Request &request,
                                 const std::string &result) {
  switch (request.kind) {
  case RequestKind::kSemanticTokens:
    return OnSemanticTokensResponse(request, result);
  case RequestKind::kDefinition:
    return OnDefinitionResponse(request, result);
  case RequestKind::kDocumentSymbols:
    return OnDocumentSymbolsResponse(request, result);
  case RequestKind::kWorkspaceSymbols:
    return OnWorkspaceSymbolsResponse(request, result);
  case RequestKind::kReferences:
    return OnReferencesResponse(request, result);
  case RequestKind::kCompletion:
    return OnCompletionResponse(request, result);
  case RequestKind::kSignatureHelp:
    return OnSignatureHelpResponse(request, result);
  }
}

void LspClient::OnSemanticTokensResponse(const Request &request,
                                         const std::string &result) {
  IEditor *editor = FindRequestingEditor(request);
  // The file was closed, or its text changed since the server was asked: the
  // answer is for the old one. The editor asks again for the new one.
  if (editor == nullptr ||
      editor->GetChangeCounter() != request.changeCounter) {
    return;
  }
  const StatusOr<LspSemanticWords> words =
      LspSemanticTokens(m_serverCapabilities)
          .GetWords(result, editor->GetText());
  if (!words.ok()) {
    KLOG_WARN() << "LSP | " << request.path << ": " << words.status().message();
    return;
  }
  SendSemanticTokensEvent(request, *words);
}

void LspClient::SendSemanticTokensEvent(const Request &request,
                                        const LspSemanticWords &words) {
  LspSemanticTokensEvent tokens(wxEVT_LSP_SEMANTIC_TOKENS);
  SetRequestOnEvent(request, &tokens);
  tokens.SetWords(words);
  EventNotifier::Get()->ProcessEvent(tokens);
}

void LspClient::OnDefinitionResponse(const Request &request,
                                     const std::string &result) {
  // The text may have changed since: the place that the server named is still
  // the one that the user asked for. Only an editor that is gone has no use
  // for it.
  if (FindRequestingEditor(request) == nullptr) {
    return;
  }
  const auto locations = LspDefinition().GetLocations(result);
  if (!locations.ok()) {
    OnRequestFailed(request, locations.status().message());
    return;
  }
  SendDefinitionEvent(request, *locations, wxEmptyString);
}

void LspClient::OnDocumentSymbolsResponse(const Request &request,
                                          const std::string &result) {
  const IEditor *editor = FindRequestingEditor(request);
  if (editor == nullptr) {
    return;
  }
  // The lines are those of the text that the server had: the user typed since.
  if (editor->GetChangeCounter() != request.changeCounter) {
    OnRequestFailed(request, "The file changed, try again");
    return;
  }
  const auto symbols = LspDocumentSymbols().GetSymbols(result);
  if (!symbols.ok()) {
    OnRequestFailed(request, symbols.status().message());
    return;
  }
  SendDocumentSymbolsEvent(request, *symbols, wxEmptyString);
}

void LspClient::SendDocumentSymbolsEvent(const Request &request,
                                         const std::vector<LspSymbol> &symbols,
                                         const wxString &error) {
  LspDocumentSymbolEvent event(wxEVT_LSP_DOCUMENT_SYMBOLS);
  SetRequestOnEvent(request, &event);
  event.SetSymbols(symbols);
  event.SetString(error);
  EventNotifier::Get()->ProcessEvent(event);
}

void LspClient::OnWorkspaceSymbolsResponse(const Request &request,
                                           const std::string &result) {
  // The symbols are of the files of the project, not of the text of an editor:
  // only an editor that is gone has no use for them.
  if (FindRequestingEditor(request) == nullptr) {
    return;
  }
  const auto symbols = LspWorkspaceSymbols().GetSymbols(result);
  if (!symbols.ok()) {
    OnRequestFailed(request, symbols.status().message());
    return;
  }
  SendWorkspaceSymbolsEvent(request, *symbols, wxEmptyString);
}

void LspClient::SendWorkspaceSymbolsEvent(
    const Request &request, const std::vector<LspWorkspaceSymbol> &symbols,
    const wxString &error) {
  LspWorkspaceSymbolEvent event(wxEVT_LSP_WORKSPACE_SYMBOLS);
  SetRequestOnEvent(request, &event);
  event.SetSymbols(symbols);
  event.SetString(error);
  EventNotifier::Get()->ProcessEvent(event);
}

void LspClient::OnReferencesResponse(const Request &request,
                                     const std::string &result) {
  // The text may have changed since: the places that the server named are still
  // those of the symbol that the user asked for. Only an editor that is gone
  // has no use for them.
  if (FindRequestingEditor(request) == nullptr) {
    return;
  }
  const auto locations = LspDefinition().GetLocations(result);
  if (!locations.ok()) {
    OnRequestFailed(request, locations.status().message());
    return;
  }
  SendReferencesEvent(request, *locations, wxEmptyString);
}

void LspClient::SendReferencesEvent(const Request &request,
                                    const std::vector<LspLocation> &locations,
                                    const wxString &error) {
  LspReferencesEvent event(wxEVT_LSP_REFERENCES);
  SetRequestOnEvent(request, &event);
  event.SetLocations(locations);
  event.SetString(error);
  EventNotifier::Get()->ProcessEvent(event);
}

void LspClient::OnRequestFailed(const Request &request, const wxString &error) {
  KLOG_WARN() << "LSP | " << request.path << ": " << error;
  // The user asked for it: it says why nothing happened.
  if (FindRequestingEditor(request) == nullptr) {
    return;
  }
  SendFailureEvent(request, error);
}

void LspClient::SendFailureEvent(const Request &request,
                                 const wxString &error) {
  if (request.kind == RequestKind::kDefinition) {
    SendDefinitionEvent(request, {}, error);
  } else if (request.kind == RequestKind::kDocumentSymbols) {
    SendDocumentSymbolsEvent(request, {}, error);
  } else if (request.kind == RequestKind::kWorkspaceSymbols) {
    SendWorkspaceSymbolsEvent(request, {}, error);
  } else if (request.kind == RequestKind::kReferences) {
    SendReferencesEvent(request, {}, error);
  } else if (request.kind == RequestKind::kCompletion) {
    SendCompletionEvent(request, {}, error);
  } else if (request.kind == RequestKind::kSignatureHelp) {
    SendSignatureHelpEvent(request, {}, error);
  }
}

void LspClient::SendDefinitionEvent(const Request &request,
                                    const std::vector<LspLocation> &locations,
                                    const wxString &error) {
  LspDefinitionEvent event(wxEVT_LSP_DEFINITION);
  SetRequestOnEvent(request, &event);
  event.SetLocations(locations);
  event.SetString(error);
  EventNotifier::Get()->ProcessEvent(event);
}

void LspClient::NotifyTerminated() {
  // The process is dead, but the manager notices it once a second: an editor
  // may have called this client since. What it was told is cleared here too.
  IManager *manager = GetKennelManager();
  for (const auto &opened : m_changeCounters) {
    if (IEditor *editor =
            manager ? manager->FindEditorByUID(opened.first) : nullptr) {
      editor->NotifyLspTerminated();
    }
  }
  m_changeCounters.clear();
  m_requests.clear();
}

void LspClient::CloseDocument(IEditor *editor) {
  if (editor == nullptr ||
      m_changeCounters.erase(editor->GetEditorUID()) == 0) {
    return; // Not open here
  }
  const wxString path = editor->GetFilePath();
  const Status closed = DidClose(path);
  if (!closed.ok()) {
    KLOG_WARN() << "LSP | didClose " << path << ": " << closed.message();
  }
}

void LspClient::OnDocumentSaved(IEditor *editor) {
  if (editor == nullptr ||
      m_changeCounters.count(editor->GetEditorUID()) == 0) {
    return; // Not open here
  }
  const wxString path = editor->GetFilePath();
  const Status saved = DidSave(path);
  if (!saved.ok()) {
    KLOG_WARN() << "LSP | didSave " << path << ": " << saved.message();
  }
}

Status LspClient::DidSave(const wxString &path) {
  const json params = {
      {"textDocument",
       {{"uri", LspUri(path).GetUri().ToStdString(wxConvUTF8)}}}};
  KLOG_DEBUG() << "LSP | didSave " << path;
  return SendNotification("textDocument/didSave", params.dump());
}

Status LspClient::DidClose(const wxString &path) {
  const json params = {
      {"textDocument",
       {{"uri", LspUri(path).GetUri().ToStdString(wxConvUTF8)}}}};
  KLOG_DEBUG() << "LSP | didClose " << path;
  return SendNotification("textDocument/didClose", params.dump());
}

void LspClient::Notify(wxEventType type, const wxString &text) {
  wxCommandEvent event(type);
  event.SetEventObject(this);
  event.SetString(text);
  EventNotifier::Get()->AddPendingEvent(event);
}

void LspClient::OnServerStdout(std::string buffer) {
  m_framer.Feed(std::move(buffer));
}

void LspClient::OnServerStderr(std::string buffer) {
  KLOG_DEBUG() << "LSP | " << buffer;
}

void LspClient::OnParsed(std::string body) {
  const json message = json::parse(body, nullptr, /*allow_exceptions=*/false);
  if (!message.is_object()) {
    KLOG_WARN() << "LSP | a message that is not JSON";
    return;
  }
  const bool hasId = message.contains("id");
  KLOG_TRACE() << "LSP | a message came, "
               << (message.contains("method") && message["method"].is_string()
                       ? message["method"].get<std::string>()
                       : std::string("an answer"));

  if (message.contains("method")) {
    // A request of the server must be answered (the server may wait for the
    // answer): progress, registering a capability, the configuration. None of
    // them has something to say yet.
    if (hasId) {
      const bool isConfiguration =
          message["method"].is_string() &&
          message["method"] == "workspace/configuration";
      const json reply = {{"jsonrpc", "2.0"},
                          {"id", message["id"]},
                          {"result", isConfiguration ? json::array() : json()}};
      Send(reply.dump());
    }
    // A notification of the server: nothing uses them yet.
    return;
  }

  if (!hasId) {
    return;
  }
  if (message["id"] != m_initializeId) {
    // The answer to a request of an editor.
    if (message["id"].is_number_integer()) {
      wxString error;
      if (message.contains("error")) {
        const json &failure = message["error"];
        error = failure.is_object() && failure.contains("message") &&
                        failure["message"].is_string()
                    ? wxString::FromUTF8(failure["message"].get<std::string>())
                    : wxString("The request failed");
      }
      OnResponse(message["id"].get<int>(),
                 message.contains("result") ? message["result"].dump() : "null",
                 error);
    }
    return;
  }

  // The answer to `initialize`.
  KLOG_DEBUG() << "LSP | the answer to initialize came";
  m_initializeId = -1;
  if (message.contains("error")) {
    const json &error = message["error"];
    wxString why = "initialize failed";
    if (error.is_object() && error.contains("message") &&
        error["message"].is_string()) {
      why = wxString::FromUTF8(error["message"].get<std::string>());
    }
    Notify(wxEVT_LSP_CLIENT_FAILED, why);
    return;
  }
  const json &result = message.contains("result") ? message["result"] : json();
  m_serverCapabilities =
      result.contains("capabilities") ? result["capabilities"].dump() : "{}";

  const json initialized = {{"jsonrpc", "2.0"},
                            {"method", "initialized"},
                            {"params", json::object()}};
  const Status sent = Send(initialized.dump());
  if (!sent.ok()) {
    Notify(wxEVT_LSP_CLIENT_FAILED, sent.message());
    return;
  }
  KLOG_DEBUG() << "LSP | sent initialized; capabilities: "
               << m_serverCapabilities.size() << " bytes";
  Notify(wxEVT_LSP_CLIENT_READY, wxEmptyString);
}
