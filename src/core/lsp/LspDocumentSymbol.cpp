#include "core/lsp/LspDocumentSymbol.h"

#include "core/json.hpp"

using json = nlohmann::json;

wxDEFINE_EVENT(wxEVT_LSP_DOCUMENT_SYMBOLS, LspDocumentSymbolEvent);

namespace {
// The names of the SymbolKind of the protocol, from 1.
const char *const kKindNames[] = {
    "File",          "Module",      "Namespace", "Package",     "Class",
    "Method",        "Property",    "Field",     "Constructor", "Enum",
    "Interface",     "Function",    "Variable",  "Constant",    "String",
    "Number",        "Boolean",     "Array",     "Object",      "Key",
    "Null",          "Enum Member", "Struct",    "Event",       "Operator",
    "Type Parameter"};
constexpr int kKindCount = sizeof(kKindNames) / sizeof(kKindNames[0]);

// The icons of the SymbolKind of the protocol, from 1 (the files of the assets
// are symbol-<name>.svg): several kinds share one.
const char *const kKindIcons[] = {
    "file",          "namespace",   "namespace", "namespace", "class",
    "method",        "field",       "field",     "method",    "enum",
    "interface",     "function",    "variable",  "constant",  "literal",
    "literal",       "literal",     "array",     "object",    "literal",
    "literal",       "enum-member", "struct",    "event",     "operator",
    "type-parameter"};
static_assert(sizeof(kKindIcons) / sizeof(kKindIcons[0]) == kKindCount,
              "An icon for each kind");

// Reads the symbols of the JSON of an answer: the shapes of a DocumentSymbol
// (`selectionRange`, `children`) and of a SymbolInformation (`location`,
// `containerName`). The answer is parsed once; json.hpp stays out of the
// header.
class SymbolReader {
public:
  // Adds the symbols of `items` (and their children) to `symbols`.
  void ReadItems(const json &items, int depth,
                 std::vector<LspSymbol> *symbols) const {
    for (const json &item : items) {
      LspSymbol symbol;
      const bool readable = ReadSymbol(item, &symbol);
      if (readable) {
        symbol.depth = depth;
        symbols->push_back(symbol);
      }
      // The children of a symbol that cannot be read are not lost: they take
      // its place in the tree.
      if (item.is_object() && item.contains("children") &&
          item["children"].is_array()) {
        ReadItems(item["children"], readable ? depth + 1 : depth, symbols);
      }
    }
  }

private:
  bool ReadSymbol(const json &item, LspSymbol *symbol) const {
    if (!item.is_object() || !item.contains("name") ||
        !item["name"].is_string() || !item.contains("kind") ||
        !item["kind"].is_number_integer()) {
      return false;
    }
    symbol->name = wxString::FromUTF8(item["name"].get<std::string>());
    symbol->kind = item["kind"].get<int>();
    symbol->detail = ReadDetail(item);
    ReadRange(item, symbol);
    return ReadStart(item, symbol);
  }

  // The lines of the whole symbol: `range` of a DocumentSymbol, the `range` of
  // the `location` of a SymbolInformation. Nothing when there is none.
  void ReadRange(const json &item, LspSymbol *symbol) const {
    for (const char *path : {"/range", "/location/range"}) {
      const json::json_pointer range{path};
      const int first = ReadLine(item, range / "start");
      const int last = ReadLine(item, range / "end");
      if (first > 0 && last >= first) {
        symbol->firstLine = first;
        symbol->lastLine = last;
        return;
      }
    }
  }

  // The line (from 1) of the position at `pointer`; 0 when there is none.
  int ReadLine(const json &item, const json::json_pointer &pointer) const {
    if (!item.contains(pointer) || !item[pointer].is_object() ||
        !item[pointer].contains("line") ||
        !item[pointer]["line"].is_number_integer()) {
      return 0;
    }
    return item[pointer]["line"].get<int>() + 1;
  }

  // `detail` of a DocumentSymbol, `containerName` of a SymbolInformation.
  wxString ReadDetail(const json &item) const {
    for (const char *key : {"detail", "containerName"}) {
      if (item.contains(key) && item[key].is_string()) {
        return wxString::FromUTF8(item[key].get<std::string>());
      }
    }
    return wxEmptyString;
  }

  // The start of the name: `selectionRange` of a DocumentSymbol, the `range` of
  // the `location` of a SymbolInformation.
  bool ReadStart(const json &item, LspSymbol *symbol) const {
    for (const char *path :
         {"/selectionRange/start", "/location/range/start"}) {
      const json::json_pointer start{path};
      if (item.contains(start) && item[start].is_object() &&
          item[start].contains("line") &&
          item[start]["line"].is_number_integer() &&
          item[start].contains("character") &&
          item[start]["character"].is_number_integer()) {
        symbol->line = item[start]["line"].get<int>() + 1;
        symbol->column = item[start]["character"].get<int>() + 1;
        return true;
      }
    }
    return false;
  }
};
} // namespace

bool LspSymbol::HoldsLine(int line) const {
  return firstLine > 0 ? firstLine <= line && line <= lastLine
                       : this->line == line;
}

bool LspSymbol::Matches(const wxArrayString &patterns) const {
  const wxString text = (name + " " + detail + " " + GetKindName()).Lower();
  for (const wxString &pattern : patterns) {
    if (!text.Contains(pattern)) {
      return false;
    }
  }
  return true;
}

wxString LspSymbol::GetKindName() const {
  return kind >= 1 && kind <= kKindCount ? wxString(kKindNames[kind - 1])
                                         : wxString();
}

wxString LspSymbol::GetIconName() const {
  return "symbol-" + wxString(kind >= 1 && kind <= kKindCount
                                  ? kKindIcons[kind - 1]
                                  : "object");
}

std::string LspSymbol::GetKindsCapability() {
  json kinds = json::array();
  for (int kind = 1; kind <= kKindCount; ++kind) {
    kinds.push_back(kind);
  }
  return json{{"valueSet", kinds}}.dump();
}

std::string LspDocumentSymbols::GetClientCapability() const {
  const json capability = {
      {"hierarchicalDocumentSymbolSupport", true},
      {"symbolKind", json::parse(LspSymbol::GetKindsCapability())}};
  return capability.dump();
}

StatusOr<std::vector<LspSymbol>>
LspDocumentSymbols::GetSymbols(const std::string &result) const {
  const json answer = json::parse(result, nullptr, /*allow_exceptions=*/false);
  if (answer.is_discarded()) {
    return Status::Error("The outline is not JSON");
  }
  std::vector<LspSymbol> symbols;
  if (answer.is_null()) {
    return symbols;
  }
  if (!answer.is_array()) {
    return Status::Error("The outline is not a list");
  }
  SymbolReader().ReadItems(answer, 0, &symbols);
  return symbols;
}
