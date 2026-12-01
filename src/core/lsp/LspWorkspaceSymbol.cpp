#include "core/lsp/LspWorkspaceSymbol.h"

#include "core/json.hpp"
#include "core/lsp/LspUri.h"

using json = nlohmann::json;

wxDEFINE_EVENT(wxEVT_LSP_WORKSPACE_SYMBOLS, LspWorkspaceSymbolEvent);

namespace {

// Reads the symbols of the JSON of an answer: the shapes of a SymbolInformation
// (`location` with a `range`) and of a WorkspaceSymbol (`location` that may be
// only a `uri`). The answer is parsed once; json.hpp stays out of the header.
class WorkspaceSymbolReader {
public:
  // `item` is one of the list; false when it is not readable.
  bool Read(const json &item, LspWorkspaceSymbol *symbol) const {
    if (!item.is_object() || !ReadName(item, &symbol->symbol) ||
        !item.contains("location") || !item["location"].is_object()) {
      return false;
    }
    const json &location = item["location"];
    if (!location.contains("uri") || !location["uri"].is_string()) {
      return false;
    }
    symbol->path =
        LspUriPath(wxString::FromUTF8(location["uri"].get<std::string>()))
            .GetPath();
    ReadStart(location, &symbol->symbol);
    return !symbol->path.empty();
  }

private:
  bool ReadName(const json &item, LspSymbol *symbol) const {
    if (!item.contains("name") || !item["name"].is_string() ||
        !item.contains("kind") || !item["kind"].is_number_integer()) {
      return false;
    }
    symbol->name = wxString::FromUTF8(item["name"].get<std::string>());
    symbol->kind = item["kind"].get<int>();
    if (item.contains("containerName") && item["containerName"].is_string()) {
      symbol->detail =
          wxString::FromUTF8(item["containerName"].get<std::string>());
    }
    return true;
  }

  // The start of the range, when the location has one: otherwise the symbol is
  // at the start of its file.
  void ReadStart(const json &location, LspSymbol *symbol) const {
    const json::json_pointer line("/range/start/line");
    const json::json_pointer character("/range/start/character");
    if (location.contains(line) && location[line].is_number_integer() &&
        location.contains(character) &&
        location[character].is_number_integer()) {
      symbol->line = location[line].get<int>() + 1;
      symbol->column = location[character].get<int>() + 1;
    }
  }
};
} // namespace

std::string LspWorkspaceSymbols::GetClientCapability() const {
  return json{{"symbolKind", json::parse(LspSymbol::GetKindsCapability())}}
      .dump();
}

StatusOr<std::vector<LspWorkspaceSymbol>>
LspWorkspaceSymbols::GetSymbols(const std::string &result) const {
  const json answer = json::parse(result, nullptr, /*allow_exceptions=*/false);
  if (answer.is_discarded()) {
    return Status::Error("The symbols are not JSON");
  }
  std::vector<LspWorkspaceSymbol> symbols;
  if (answer.is_null()) {
    return symbols;
  }
  if (!answer.is_array()) {
    return Status::Error("The symbols are not a list");
  }
  for (const json &item : answer) {
    LspWorkspaceSymbol symbol;
    if (WorkspaceSymbolReader().Read(item, &symbol)) {
      symbols.push_back(std::move(symbol));
    }
    if (symbols.size() == kMaxSymbols) {
      break;
    }
  }
  return symbols;
}
