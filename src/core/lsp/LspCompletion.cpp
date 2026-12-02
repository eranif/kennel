#include "core/lsp/LspCompletion.h"

#include "core/json.hpp"

#include <algorithm>

using json = nlohmann::json;

wxDEFINE_EVENT(wxEVT_LSP_COMPLETION, LspCompletionEvent);

namespace {
// The icons of the CompletionItemKind of the protocol, from 1 (the files of the
// assets are symbol-<name>.svg, as for the outline): several kinds share one.
const char *const kKindIcons[] = {
    "literal",  "method",  "function",  "method",    "field",
    "variable", "class",   "interface", "namespace", "field",
    "literal",  "literal", "enum",      "literal",   "literal",
    "literal",  "file",    "literal",   "file",      "enum-member",
    "constant", "struct",  "event",     "operator",  "type-parameter"};
constexpr int kKindCount = sizeof(kKindIcons) / sizeof(kKindIcons[0]);

// Reads one CompletionItem. The answer is parsed once; json.hpp stays out of
// the header.
class CompletionReader {
public:
  // The items of `list` that have a text, by their sort key.
  std::vector<LspCompletionItem> ReadList(const json &list) const {
    std::vector<LspCompletionItem> items;
    for (const json &item : list) {
      LspCompletionItem completion;
      if (Read(item, &completion)) {
        items.push_back(completion);
      }
    }
    std::stable_sort(
        items.begin(), items.end(),
        [](const LspCompletionItem &a, const LspCompletionItem &b) {
          return a.sortKey < b.sortKey;
        });
    return items;
  }

  // False when `item` has no text to put in the text.
  bool Read(const json &item, LspCompletionItem *completion) const {
    if (!item.is_object()) {
      return false;
    }
    const wxString label = ReadString(item, "label");
    completion->text = ReadText(item, label);
    completion->detail = ReadString(item, "detail");
    completion->kind = item.contains("kind") && item["kind"].is_number_integer()
                           ? item["kind"].get<int>()
                           : 0;
    const wxString sortText = ReadString(item, "sortText");
    completion->sortKey = sortText.empty() ? label : sortText;
    return !completion->text.empty();
  }

private:
  // The `newText` of the `textEdit`, else the `insertText`, else `label`.
  wxString ReadText(const json &item, const wxString &label) const {
    if (item.contains("textEdit") && item["textEdit"].is_object()) {
      const wxString edited = ReadString(item["textEdit"], "newText");
      if (!edited.empty()) {
        return edited;
      }
    }
    const wxString inserted = ReadString(item, "insertText");
    // A label can have a mark in front of the name (clangd: an include will
    // be added): not part of the text.
    return inserted.empty() ? label.Strip(wxString::both) : inserted;
  }

  wxString ReadString(const json &object, const char *key) const {
    return object.contains(key) && object[key].is_string()
               ? wxString::FromUTF8(object[key].get<std::string>())
               : wxString();
  }
};
} // namespace

wxString LspCompletionItem::GetIconName() const {
  return "symbol-" + wxString(kind >= 1 && kind <= kKindCount
                                  ? kKindIcons[kind - 1]
                                  : "literal");
}

std::string LspCompletions::GetClientCapability() const {
  json kinds = json::array();
  for (int kind = 1; kind <= kKindCount; ++kind) {
    kinds.push_back(kind);
  }
  const json capability = {{"completionItem", {{"snippetSupport", false}}},
                           {"completionItemKind", {{"valueSet", kinds}}},
                           {"contextSupport", true}};
  return capability.dump();
}

StatusOr<std::vector<LspCompletionItem>>
LspCompletions::GetItems(const std::string &result) const {
  const json answer = json::parse(result, nullptr, /*allow_exceptions=*/false);
  if (answer.is_discarded()) {
    return Status::Error("The completion is not JSON");
  }
  std::vector<LspCompletionItem> items;
  if (answer.is_null()) {
    return items;
  }
  // A CompletionList has its items in `items`.
  const json &list =
      answer.is_object() && answer.contains("items") ? answer["items"] : answer;
  if (!list.is_array()) {
    return Status::Error("The completion is not a list");
  }
  return CompletionReader().ReadList(list);
}

wxString
LspCompletions::GetTriggerCharacters(const std::string &capabilities) const {
  const json parsed =
      json::parse(capabilities, nullptr, /*allow_exceptions=*/false);
  const json::json_pointer pointer{"/completionProvider/triggerCharacters"};
  if (!parsed.is_object() || !parsed.contains(pointer) ||
      !parsed[pointer].is_array()) {
    return wxEmptyString;
  }
  wxString characters;
  for (const json &character : parsed[pointer]) {
    if (character.is_string()) {
      characters << wxString::FromUTF8(character.get<std::string>());
    }
  }
  return characters;
}
