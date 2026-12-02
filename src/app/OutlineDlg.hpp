#pragma once

#include "UI.hpp"
#include "core/lsp/LspDocumentSymbol.h"

#include <map>
#include <utility>
#include <vector>
#include <wx/arrstr.h>
#include <wx/weakref.h>

// Sent to the sink when the outline is done. GetInt() is the line of the symbol
// that the user chose (from 1), GetExtraLong() its column (from 1, in bytes)
// and GetString() its name, or 0 for the line if the user cancelled (Escape, or
// another window got the focus). The dialog destroys itself right after the
// event was queued.
wxDECLARE_EVENT(wxEVT_OUTLINE_DONE, wxCommandEvent);

// The outline of a file, in a dialog at the top of its editor: a search box
// above the list of its symbols (classes, functions...), each with what the
// server says of it (its detail: a signature, a type) and its kind. The symbol
// that holds the caret is selected when it opens. The list has the symbols
// that fit what is typed (LspSymbol::Matches() with each word of it), without
// indentation while something is typed. Up / Down / Page Up / Page Down move in
// the list, Enter chooses and Esc closes. It has no buttons.
//
// Create it with `new`: it shows itself and destroys itself when done.
class OutlineDlg : public OutlineDlgBase {
public:
  // `parent` is the editor: the dialog is placed over its client area. The
  // answer is sent to `sink` (see wxEVT_OUTLINE_DONE); nothing is sent when
  // `sink` is gone. `caretLine` (from 1) is the line of the caret in the
  // editor: the symbol that holds it is selected.
  OutlineDlg(wxWindow *parent, wxEvtHandler *sink,
             std::vector<LspSymbol> symbols, int caretLine);

private:
  // The look of the controls.
  void StyleControls();
  void BindEvents();
  // At the top of the client area of `parent` (the editor), centred
  // horizontally, half of its width and half of its height.
  void PlaceOver(const wxWindow *parent);
  // The words of the search box, in lower case.
  wxArrayString GetPatterns() const;
  // Fills the list with the symbols that fit what is typed.
  void FillList();
  // Selects the row and scrolls to it; nothing when the list is empty.
  void ShowRow(int row);
  // The index in m_symbols of the innermost symbol that holds `line`; else of
  // the last symbol before it; else 0. It is the row while the list has all.
  int FindRowAtLine(int line) const;
  // The icon of the kind of `symbol`, with space in front of it for `depth` in
  // the outline (from m_indentedIcons).
  wxBitmapBundle GetSymbolIcon(const LspSymbol &symbol, int depth);
  wxBitmapBundle MakeIndentedIcon(const wxBitmapBundle &icon, int depth) const;
  // Adds the row of the symbol `index` of m_symbols, indented by `depth`.
  void AppendSymbol(size_t index, int depth);
  // The symbol of the selected row; null when there is none.
  const LspSymbol *GetSelectedSymbol() const;
  void MoveSelection(int delta);
  // How many rows the key moves the selection (0: it is not a key that moves).
  int GetMoveDelta(int keyCode) const;
  // Handles a key of the list (Enter, Esc, the arrows); false for another key.
  bool HandleKey(const wxKeyEvent &key);
  // Chooses the selected symbol and ends the dialog; does nothing when none is
  // selected (nothing fits the search).
  void AcceptSelection();
  // Sends the answer (the chosen symbol, or none) and ends the dialog. Only the
  // first call does something.
  void Finish(bool accept);
  // Sends wxEVT_OUTLINE_DONE for `chosen` (null: none).
  void Report(const LspSymbol *chosen);

  void OnText(wxCommandEvent &event);
  void OnCharHook(wxKeyEvent &event);
  // Another window got the focus: the dialog is cancelled.
  void OnActivate(wxActivateEvent &event);
  void OnClose(wxCloseEvent &event);
  void OnListSize(wxSizeEvent &event);
  void OnActivated(wxDataViewEvent &event);

  std::vector<LspSymbol> m_symbols;
  wxWeakRef<wxEvtHandler> m_sink;
  // The answer was sent, and the dialog is on its way out.
  bool m_done{false};
  // The icons with their space for the depth, by icon name and depth: a cache
  // on purpose, many symbols share one.
  std::map<std::pair<wxString, int>, wxBitmapBundle> m_indentedIcons;
};
