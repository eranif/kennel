#pragma once

#include "core/IEditor.h"
#include "core/lsp/LspCompletion.h"
#include "core/lsp/LspEvent.h"

#include <vector>
#include <wx/event.h>
#include <wx/stc/stc.h>
#include <wx/timer.h>

class CompletionPopup;

// The completion of the words of a file editor, from its language server: a
// popup under the caret (CompletionPopup) lists the words that the server
// offers, with the icon of their kind and their signature. It opens:
//
//   - on Ctrl+Space (the Control key, also on macOS, where Cmd+Space is
//     Spotlight);
//   - at once after a trigger character of the server (`.`, the `>` of `->`,
//     the `:` of `::`);
//   - when the user stops typing in a word of kMinWordLength characters or
//     more.
//
// The editor keeps the keyboard: what is typed goes into the text, and the
// list keeps the words that hold the word before the caret (those that start
// with it first). Up / Down / Page Up / Page Down move in the list, Enter or
// Tab puts the selected word in the text, Esc closes. The list closes when the
// caret leaves the word, the editor scrolls, or the focus goes elsewhere. An
// answer that comes after the caret left the word it was asked for is dropped.
class EditorCompletion : public wxEvtHandler {
public:
  // `editor` is the file page that owns `ctrl` and this object.
  EditorCompletion(IEditor *editor, wxStyledTextCtrl *ctrl);
  ~EditorCompletion() override;

  EditorCompletion(const EditorCompletion &) = delete;
  EditorCompletion &operator=(const EditorCompletion &) = delete;

  // Asks the server for the words at the caret, as Ctrl+Space does.
  void Complete();

private:
  void OnCharAdded(wxStyledTextEvent &event);
  void OnKeyDown(wxKeyEvent &event);
  // The keys of the list while it shows; false for another key.
  bool HandleListKey(const wxKeyEvent &event);
  // How many rows the key moves the selection of the list (0: it is not a key
  // that moves).
  int GetListMove(int keyCode) const;
  void OnUpdateUI(wxStyledTextEvent &event);
  void OnKillFocus(wxFocusEvent &event);
  void OnTypingPause(wxTimerEvent &event);
  void OnCompletion(LspCompletionEvent &event);
  void OnChosen(wxCommandEvent &event);
  // Asks the server for the words at the caret. `trigger` is the trigger
  // character that was typed; empty when the user asked or paused.
  void Request(const wxString &trigger);
  // Whether `ch` is a trigger character of the server of the file.
  bool IsTrigger(wxChar ch) const;
  // Whether `ch` is a character of a word (a letter, a digit, `_`).
  bool IsWordChar(wxChar ch) const;
  // The start of the word that ends at the caret (the caret when there is no
  // word).
  int GetWordStart() const;
  // Shows the words of m_items that hold the word before the caret, or closes
  // the list when none does.
  void ShowMatches();
  // The items of m_items that hold `typed` (the case is not looked at): those
  // that start with it first, each text with each detail once.
  std::vector<LspCompletionItem> GetMatches(const wxString &typed) const;
  // The screen rectangle of the line of the caret, from the start of the word.
  wxRect GetWordLineRect() const;
  // Puts the selected word in the text, in place of the word before the caret.
  void Accept();
  void Close();
  bool IsShown() const;

  IEditor *m_editor;
  wxStyledTextCtrl *m_ctrl;
  // Made once, shown and hidden: a child of the editor.
  CompletionPopup *m_popup{nullptr};
  // Started at each letter that is typed: when it fires, the user paused.
  wxTimer m_typingTimer;
  // The request in flight (0: none), and the start of the word that it was
  // asked for: its answer, and the list, are for that word only.
  RequestID m_requestId{0};
  int m_requestWordStart{0};
  // The words that the server offered for that word, while the list shows: the
  // list is filtered from them as the user types.
  std::vector<LspCompletionItem> m_items;
};
