#pragma once

#include "UI.hpp"
#include "core/lsp/LspCompletion.h"

#include <vector>

// Sent by the popup to itself when the user double-clicks a row: the word to
// put in the text is GetSelectedItem().
wxDECLARE_EVENT(wxEVT_COMPLETION_POPUP_CHOSEN, wxCommandEvent);

// The list of the words that complete the text of an editor (see
// EditorCompletion): a row for each word, with the icon of its kind, and what
// the server says of it (a signature, a type). It is a popup that never takes
// the keyboard: the editor keeps it, so the user goes on typing, and
// EditorCompletion moves the selection and chooses with the keys of the editor.
// It is made once for an editor, and shown and hidden again.
class CompletionPopup : public CompletionPopupBase {
public:
  explicit CompletionPopup(wxWindow *parent);
  ~CompletionPopup() override;

  // The rows: `items`, in that order, the first one selected.
  void SetItems(const std::vector<LspCompletionItem> &items);
  // Shows the popup under the line whose screen rectangle is `line`, or above
  // it when there is no room under it on the screen.
  void ShowAt(const wxRect &line);
  // Moves the selection `delta` rows (stops at the first and the last).
  void MoveSelection(int delta);
  // The item of the selected row; null when there is none.
  const LspCompletionItem *GetSelectedItem() const;
  // How many rows Page Up / Page Down move: the rows that show at once.
  int GetPageSize() const;

private:
  // The size for the rows that are set: at most GetPageSize() rows high.
  wxSize GetBestPopupSize() const;
  void OnActivated(wxDataViewEvent &event);

  // The items of the rows, in the order of the rows.
  std::vector<LspCompletionItem> m_items;
  // The rounded corners and the shadow are set once, when it first shows (the
  // native window must exist).
  bool m_styled{false};
};
