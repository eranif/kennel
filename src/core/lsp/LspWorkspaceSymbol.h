#pragma once

#include "core/Status.h"
#include "core/lsp/LspDocumentSymbol.h"
#include "core/lsp/LspEvent.h"

#include <string>
#include <vector>
#include <wx/string.h>

// A symbol that a server found in the workspace (a class, a function... of any
// file of the project), for the query of the user. GUI-free.
struct LspWorkspaceSymbol {
  // The name, the kind, the container (in `detail`), and the place of its name:
  // the line and the column from 1, as for the outline.
  LspSymbol symbol;
  // The file of the symbol, on the machine of the server (in the notation of
  // the account of the editor that asked: a Linux path for WSL and for a remote
  // host).
  wxString path;
  // Not a symbol: a file of the folder (Open Resource lists them with the
  // symbols). `symbol` has its name, the kind 1 (a file) and the place 1:1.
  bool isFile{false};
};

// The answer of LspClient::GetWorkspaceSymbolsFor(): the symbols that fit the
// query, as the server ordered them. GetRequestId() is the ID that the call
// gave. Sent at once (ProcessEvent). No symbol at all means that the server
// found none. When the request failed (the server answered with an error, or
// the answer could not be read) there is no symbol either, and GetString() says
// why.
//
// The event does not say which query it answers, and a request is never
// cancelled: an answer for an older query comes too. The receiver keeps the ID
// of its last request and drops the events with another one. At most
// LspWorkspaceSymbols::kMaxSymbols symbols come.
class LspWorkspaceSymbolEvent : public LspEvent {
public:
  explicit LspWorkspaceSymbolEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : LspEvent(type, id) {}
  LspWorkspaceSymbolEvent(const LspWorkspaceSymbolEvent &) = default;
  wxEvent *Clone() const override { return new LspWorkspaceSymbolEvent(*this); }

  const std::vector<LspWorkspaceSymbol> &GetSymbols() const {
    return m_symbols;
  }
  void SetSymbols(const std::vector<LspWorkspaceSymbol> &symbols) {
    m_symbols = symbols;
  }

private:
  std::vector<LspWorkspaceSymbol> m_symbols;
};
wxDECLARE_EVENT(wxEVT_LSP_WORKSPACE_SYMBOLS, LspWorkspaceSymbolEvent);

// Reads the answer of `workspace/symbol`. GUI-free.
class LspWorkspaceSymbols {
public:
  // How many symbols are read: a server may answer thousands for a broad
  // query, and the first ones are the best (it ordered them).
  static constexpr size_t kMaxSymbols = 500;

  // What the client tells the server about the symbols of the workspace, as
  // JSON text: all the kinds.
  std::string GetClientCapability() const;

  // `result` is the JSON of the `result` of the answer: nothing (null), or a
  // list of SymbolInformation or of WorkspaceSymbol (a location that has no
  // range gives the line 1 and the column 1). An error when it is not a list.
  // Only the first kMaxSymbols are read, in the order of the server.
  StatusOr<std::vector<LspWorkspaceSymbol>>
  GetSymbols(const std::string &result) const;
};
