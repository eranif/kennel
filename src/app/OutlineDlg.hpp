#pragma once

#include "UI.hpp"
#include "app/DataViewTypeHelper.h"
#include "core/lsp/LspDocumentSymbol.h"

#include <map>
#include <memory>
#include <utility>
#include <vector>
#include <wx/eventfilter.h>
#include <wx/weakref.h>

// Sent to the sink when the outline is done. GetInt() is the line of the symbol
// that the user chose (from 1), GetExtraLong() its column (from 1, in bytes)
// and GetString() its name, or 0 for the line if the user cancelled (Escape, or
// a click outside of the popup). The popup destroys itself right after the
// event was queued.
wxDECLARE_EVENT(wxEVT_OUTLINE_DONE, wxCommandEvent);

// The outline of a file, as a popup at the top of its editor (as the page
// switcher is at the top of the main window): the list of its symbols
// (classes, functions...), each with what the server says of it (its detail:
// a signature, a type) and its kind. The symbol that holds the caret is
// selected when it opens. What is typed selects the next
// row that holds it (DataViewTypeHelper); Up / Down / Page Up / Page Down move
// in the list, Enter chooses and Esc closes. It has no buttons.
//
// The keys come through the event filter: on macOS the popup is never the key
// window, so the editor keeps the keyboard, and the list gets no key itself.
//
// Create it with `new`: it shows itself and destroys itself when done.
class OutlineDlg : public OutlineDlgBase, public wxEventFilter {
public:
  // `parent` is the editor: the popup is placed over its client area. The
  // answer is sent to `sink` (see wxEVT_OUTLINE_DONE); nothing is sent when
  // `sink` is gone. `caretLine` (from 1) is the line of the caret in the
  // editor: the symbol that holds it is selected.
  OutlineDlg(wxWindow *parent, wxEvtHandler *sink,
             std::vector<LspSymbol> symbols, int caretLine);
  ~OutlineDlg() override;

  // wxEventFilter: sees the keys of the whole application, so the list moves
  // and is searched wherever the keyboard is.
  int FilterEvent(wxEvent &event) override;

protected:
  // Called after the popup was hidden: by Finish(), or by a click outside.
  void OnDismiss() override;

private:
  // At the top of the client area of `parent` (the editor), centred
  // horizontally, half of its width and half of its height.
  void PlaceOver(const wxWindow *parent);
  // Fills the list with the symbols, and selects the one at `caretLine`.
  void Populate(int caretLine);
  // The row of the innermost symbol that holds `line`; else the row of the
  // last symbol before it; else the first row.
  int FindRowAtLine(int line) const;
  // The icon of the kind of `symbol`, with space in front of it for `depth` in
  // the outline (from m_indentedIcons).
  wxBitmapBundle GetSymbolIcon(const LspSymbol &symbol, int depth);
  wxBitmapBundle MakeIndentedIcon(const wxBitmapBundle &icon, int depth) const;
  // Adds the row of the symbol `index` of m_symbols, indented by its depth.
  void AppendSymbol(size_t index);
  // The symbol of the selected row; null when there is none.
  const LspSymbol *GetSelectedSymbol() const;
  void MoveSelection(int delta);
  // How many rows the key moves the selection (0: it is not a key that moves).
  int GetMoveDelta(int keyCode) const;
  // Handles a key of the list (Enter, Esc, the arrows); false for another key.
  bool HandleKey(const wxKeyEvent &key);
  // Gives a key that types a character to the type search of the list, and
  // returns true; false for another key.
  bool TypeSearch(const wxKeyEvent &key);
  void Finish(bool accept);
  void DestroyPopup();

  void OnListSize(wxSizeEvent &event);
  void OnActivated(wxDataViewEvent &event);

  std::vector<LspSymbol> m_symbols;
  wxWeakRef<wxEvtHandler> m_sink;
  // What the user chose (the line is 0 for none).
  LspSymbol m_chosen;
  bool m_done{false};
  // The answer was sent, and the popup is on its way out (see OnDismiss()).
  bool m_reported{false};
  // The icons with their space for the depth, by icon name and depth: a cache
  // on purpose, many symbols share one.
  std::map<std::pair<wxString, int>, wxBitmapBundle> m_indentedIcons;
  // The type search of the list.
  std::unique_ptr<DataViewTypeHelper> m_typeHelper;
};
