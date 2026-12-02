#pragma once

#include "core/Status.h"
#include "core/lsp/LspEvent.h"

#include <string>
#include <vector>
#include <wx/string.h>

// One word that a server offers to complete the text with (a function, a
// variable, a keyword...). GUI-free.
struct LspCompletionItem {
  // What is put in the text: the `newText` of its `textEdit`, else its
  // `insertText`, else its `label`. Plain text: the client asks for no
  // snippets.
  wxString text;
  // What the server says more of it (a signature, a type): may be empty.
  wxString detail;
  // The CompletionItemKind of the protocol, 1 to 25 (3 is a function, 6 a
  // variable). 0 when the server did not say.
  int kind{0};
  // Where the server puts it in the list: its `sortText`, else its `label`.
  wxString sortKey;

  // The name of the icon of its kind (an SVG of the assets, without the
  // extension): the icons of the symbols, "symbol-function"...
  wxString GetIconName() const;
};

// The answer of LspClient::GetCompletionsFor(): the words that fit the place.
// GetRequestId() is the ID that the call gave. Sent at once (ProcessEvent). No
// item at all means that the server has nothing to offer there. When the
// request failed (the server answered with an error, or the answer could not
// be read) there is no item either, and GetString() says why.
class LspCompletionEvent : public LspEvent {
public:
  explicit LspCompletionEvent(wxEventType type = wxEVT_NULL, int id = 0)
      : LspEvent(type, id) {}
  LspCompletionEvent(const LspCompletionEvent &) = default;
  wxEvent *Clone() const override { return new LspCompletionEvent(*this); }

  // In the order of the server (by their sort key).
  const std::vector<LspCompletionItem> &GetItems() const { return m_items; }
  void SetItems(const std::vector<LspCompletionItem> &items) {
    m_items = items;
  }

private:
  std::vector<LspCompletionItem> m_items;
};
wxDECLARE_EVENT(wxEVT_LSP_COMPLETION, LspCompletionEvent);

// Reads the answer of `textDocument/completion`, and what a server says of its
// completion. GUI-free.
class LspCompletions {
public:
  // What the client tells the server about completion, as JSON text: plain
  // text (no snippets), and the kinds of the items.
  std::string GetClientCapability() const;

  // `result` is the JSON of the `result` of the answer: nothing (null), a list
  // of CompletionItem, or a CompletionList (its `items`). The items are sorted
  // by their sort key, and those that have no text are left out. An error when
  // it is not one of them.
  StatusOr<std::vector<LspCompletionItem>>
  GetItems(const std::string &result) const;

  // The characters that make the server offer words by themselves (`.`, `>` of
  // `->`, `:` of `::`...): the `triggerCharacters` of the `completionProvider`
  // of `capabilities` (the JSON that the server answered to `initialize`).
  // Empty when the server has none, or no completion at all.
  wxString GetTriggerCharacters(const std::string &capabilities) const;
};
