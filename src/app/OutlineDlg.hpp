#pragma once

#include "UI.hpp"
#include "core/lsp/LspDocumentSymbol.h"

#include <map>
#include <utility>
#include <vector>
#include <wx/eventfilter.h>
#include <wx/weakref.h>

// Sent to the sink when the outline is done. GetInt() is the line of the symbol
// that the user chose (from 1) and GetExtraLong() its column (from 1, in
// bytes), or 0 for the line if the user cancelled (Escape, or a click outside
// of the popup). The popup destroys itself right after the event was queued.
wxDECLARE_EVENT(wxEVT_OUTLINE_DONE, wxCommandEvent);

// The outline of a file, as a popup at the top of its editor (as the page
// switcher is at the top of the main window): a search box above the list of
// its symbols (classes, functions...), each with its kind. What is typed
// filters the list (every word must be in the name or in the kind); Up / Down /
// Page Up / Page Down move in the list, Enter chooses and Esc closes. It has no
// buttons.
//
// Create it with `new`: it shows itself and destroys itself when done.
class OutlineDlg : public OutlineDlgBase, public wxEventFilter {
public:
  // `parent` is the editor: the popup is placed over its client area. The
  // answer is sent to `sink` (see wxEVT_OUTLINE_DONE); nothing is sent when
  // `sink` is gone.
  OutlineDlg(wxWindow *parent, wxEvtHandler *sink,
             std::vector<LspSymbol> symbols);
  ~OutlineDlg() override;

  // wxEventFilter: sees the keys of the whole application, so the list moves
  // while the typing goes to the search box.
  int FilterEvent(wxEvent &event) override;

protected:
  // Called after the popup was hidden: by Finish(), or by a click outside.
  void OnDismiss() override;

private:
  // At the top of the client area of `parent` (the editor), centred
  // horizontally, half of its width and half of its height.
  void PlaceOver(const wxWindow *parent);
  // Fills the list with the symbols that match what is typed.
  void Populate();
  // The words of the search box, in lower case.
  wxArrayString GetFilterWords() const;
  // Whether the name and the kind of `symbol` hold every one of `words`.
  bool IsMatch(const LspSymbol &symbol, const wxArrayString &words) const;
  // The icon of the kind of `symbol`, with space in front of it for `depth` in
  // the outline (from m_indentedIcons).
  wxBitmapBundle GetSymbolIcon(const LspSymbol &symbol, int depth);
  wxBitmapBundle MakeIndentedIcon(const wxBitmapBundle &icon, int depth) const;
  // Adds the row of the symbol `index` of m_symbols; its name is indented by
  // its depth when `indented`.
  void AppendSymbol(size_t index, bool indented);
  // The symbol of the selected row; null when there is none.
  const LspSymbol *GetSelectedSymbol() const;
  void MoveSelection(int delta);
  // How many rows the key moves the selection (0: it is not a key that moves).
  int GetMoveDelta(int keyCode) const;
  // Handles a key of the list (Enter, Esc, the arrows); false for another key.
  bool HandleKey(const wxKeyEvent &key);
  void Finish(bool accept);
  void DestroyPopup();

  void OnText(wxCommandEvent &event);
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
  // on purpose, they are made again at every key typed otherwise.
  std::map<std::pair<wxString, int>, wxBitmapBundle> m_indentedIcons;
};
