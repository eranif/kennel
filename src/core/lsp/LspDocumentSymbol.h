#pragma once

#include "core/Status.h"
#include "core/lsp/LspEvent.h"

#include <string>
#include <vector>
#include <wx/arrstr.h>
#include <wx/string.h>

// A symbol of the outline of a file (a class, a function, a field...) that a
// server named. GUI-free.
struct LspSymbol {
  wxString name;
  // What the server says more of it (a signature, the type): may be empty. For
  // a server that answers with a flat list it is the name of the container.
  wxString detail;
  // The SymbolKind of the protocol, 1 to 26 (1 is a file, 12 a function).
  int kind{0};
  // How deep it is in the tree of the outline: 0 for the first level.
  int depth{0};
  // Where its name is: the line from 1 and the column from 1, as the server
  // counts them. The line is exact. The column is a byte offset in the line of
  // the editor when the server counts in UTF-8 (what the client asks for); it
  // is approximate after non-ASCII text on the line for a server that counts in
  // UTF-16 anyway (see LspSemanticTokens, and the plan: Decision 4).
  int line{1};
  int column{1};
  // The lines of the whole symbol (its body too), from 1: the `range` of the
  // protocol. 0 when the server did not say: then only `line`.
  int firstLine{0};
  int lastLine{0};

  // Whether the symbol holds `line` (from 1): its body is around it.
  bool HoldsLine(int line) const;

  // Whether each of `patterns` (in lower case) is in its name, its detail or
  // the name of its kind, whatever the case. True when there is no pattern.
  bool Matches(const wxArrayString &patterns) const;

  // The name of its kind, for the user: "Function", "Class"...
  wxString GetKindName() const;
  // The name of the icon of its kind (an SVG of the assets, without the
  // extension): "symbol-function", "symbol-class"...
  wxString GetIconName() const;
  // The `symbolKind` that a client tells a server it understands, as JSON text:
  // all the kinds, 1 to 26. For the outline and for the workspace symbols.
  static std::string GetKindsCapability();
};

// The answer of LspClient::GetDocumentSymbolsFor(): the outline of the file.
// GetRequestId() is the ID that the call gave. Sent at once (ProcessEvent). No
// symbol at all means that the file has none. When the request failed (the
// server answered with an error, or the answer could not be read) there is no
// symbol either, and GetString() says why.
class LspDocumentSymbolEvent : public LspEvent {
public:
  explicit LspDocumentSymbolEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : LspEvent(type, id) {}
  LspDocumentSymbolEvent(const LspDocumentSymbolEvent &) = default;
  wxEvent *Clone() const override { return new LspDocumentSymbolEvent(*this); }

  const std::vector<LspSymbol> &GetSymbols() const { return m_symbols; }
  void SetSymbols(const std::vector<LspSymbol> &symbols) {
    m_symbols = symbols;
  }

private:
  std::vector<LspSymbol> m_symbols;
};
wxDECLARE_EVENT(wxEVT_LSP_DOCUMENT_SYMBOLS, LspDocumentSymbolEvent);

// Reads the answer of `textDocument/documentSymbol`. GUI-free.
class LspDocumentSymbols {
public:
  // What the client tells the server about the outline, as JSON text: the tree
  // of symbols is wanted, and all the kinds.
  std::string GetClientCapability() const;

  // `result` is the JSON of the `result` of the answer: nothing (null), a list
  // of DocumentSymbol (a tree) or a list of SymbolInformation (flat). The tree
  // is flattened in the order of the file, each symbol with its depth. An error
  // when it is not one of them.
  StatusOr<std::vector<LspSymbol>> GetSymbols(const std::string &result) const;
};
