#pragma once

#include "UI.hpp"
#include "core/FilePageUID.h"
#include "core/lsp/LspEvent.h"
#include "core/lsp/LspWorkspaceSymbol.h"

#include <vector>
#include <wx/timer.h>

// "Open Resource": a search box above a list of the symbols of the whole
// workspace (classes, functions... of any file of the project) that fit what is
// typed. The symbols come from the language server of the editor that the
// dialog was made for: a short time after the last key, the server is asked
// (LspManager::GetWorkspaceSymbolsFor()) and its answer replaces the list. Up /
// Down / Page Up / Page Down move in the list, Enter chooses and Esc closes. It
// has no buttons.
//
// A dialog, not a popup: a popup window does not get the keyboard on macOS.
class WorkspaceSymbolDlg : public WorkspaceSymbolDlgBase {
public:
  // `editorUID` is the editor (IEditor::GetEditorUID()) whose server is asked.
  // It is found again for each query: the editor may be closed meanwhile.
  WorkspaceSymbolDlg(wxWindow *parent, FilePageUID editorUID);
  ~WorkspaceSymbolDlg() override;

  // The symbol that the user chose; null if the dialog was closed without one.
  const LspWorkspaceSymbol *GetChosen() const;

  int ShowModal() override;

private:
  // Asks the server for the symbols that fit what is typed. An empty text
  // clears the list instead.
  void SendQuery();
  // Fills the list with `m_symbols`.
  void Populate();
  // The text of the file column: the path from the folder of the session of the
  // editor, when the file is in it.
  wxString GetFileLabel(const LspWorkspaceSymbol &symbol) const;
  // Chooses the selected row and closes the dialog. Does nothing while the list
  // is for an older text (the user types, or the server has not answered).
  void Accept();
  void MoveSelection(int delta);
  // Moves the selection for the arrow and page keys; false for another key.
  bool MoveSelectionFor(int keyCode);
  // The look of the controls, and the focus.
  void StyleControls();
  // The events of the controls, the timer and the answers of the server.
  void BindEvents();

  void OnText(wxCommandEvent &event);
  void OnTimer(wxTimerEvent &event);
  void OnSymbols(LspWorkspaceSymbolEvent &event);
  void OnCharHook(wxKeyEvent &event);
  void OnActivated(wxDataViewEvent &event);
  void OnListSize(wxSizeEvent &event);

  FilePageUID m_editorUID{0};
  wxTimer m_timer;
  // The symbols in the list, as the last answer gave them.
  std::vector<LspWorkspaceSymbol> m_symbols;
  // The request that the list waits for (0: none). An answer for another one is
  // for an older text: it is dropped.
  RequestID m_requestId{0};
  int m_chosen{-1}; // An index in m_symbols
};
