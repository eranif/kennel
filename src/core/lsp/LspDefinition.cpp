#include "core/lsp/LspDefinition.h"

#include "core/json.hpp"
#include "core/lsp/LspUri.h"

using json = nlohmann::json;

wxDEFINE_EVENT(wxEVT_LSP_DEFINITION, LspDefinitionEvent);

namespace {
// Reads the places of the JSON of an answer: the shapes of a Location (`uri`,
// `range`) and of a LocationLink (`targetUri`, `targetSelectionRange`). The
// answer is parsed once; json.hpp stays out of the header.
class PlaceReader {
public:
  // `item` is a Location or a LocationLink; false when it is neither.
  bool Read(const json &item, LspLocation *location) const {
    return ReadPlace(item, "/uri", "/range/start", location) ||
           ReadPlace(item, "/targetUri", "/targetSelectionRange/start",
                     location);
  }

private:
  bool ReadPlace(const json &item, const std::string &uriPath,
                 const std::string &startPath, LspLocation *location) const {
    const json::json_pointer uri(uriPath);
    const json::json_pointer line(startPath + "/line");
    const json::json_pointer character(startPath + "/character");
    if (!item.contains(uri) || !item[uri].is_string() || !item.contains(line) ||
        !item[line].is_number_integer() || !item.contains(character) ||
        !item[character].is_number_integer()) {
      return false;
    }
    location->path =
        LspUriPath(wxString::FromUTF8(item[uri].get<std::string>())).GetPath();
    location->line = item[line].get<int>() + 1;
    location->column = item[character].get<int>() + 1;
    return !location->path.empty();
  }
};
} // namespace

StatusOr<std::vector<LspLocation>>
LspDefinition::GetLocations(const std::string &result) const {
  const json answer = json::parse(result, nullptr, /*allow_exceptions=*/false);
  if (answer.is_discarded()) {
    return Status::Error("The definition is not JSON");
  }
  // One location, or a list of them.
  const json items = answer.is_array() ? answer : json::array({answer});
  std::vector<LspLocation> locations;
  for (const json &item : items) {
    LspLocation location;
    if (PlaceReader().Read(item, &location)) {
      locations.push_back(location);
    }
  }
  return locations;
}
