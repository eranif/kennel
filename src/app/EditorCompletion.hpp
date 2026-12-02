#pragma once

#include "core/IEditor.h"
#include "core/lsp/LspCompletion.h"
#include "core/lsp/LspEvent.h"

#include <vector>
#include <wx/event.h>
#include <wx/stc/stc.h>
#include <wx/timer.h>

// The completion of the words of a file editor, from its language server: the
// list of the editor (the AutoComp of Scintilla) shows the words that the
// server offers, with the icon of their kind. It opens:
//
//   - on Ctrl+Space (the Control key, also on macOS, where Cmd+Space is
//     Spotlight);
//   - at once after a trigger character of the server (`.`, the `>` of `->`,
//     the `:` of `::`);
//   - when the user stops typing in a word of kMinWordLength characters or
//     more.
//
// While the list is open, Scintilla filters it with what is typed. An answer
// that comes after the caret left the word it was asked for is dropped.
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
  void OnDpiChanged(wxDPIChangedEvent &event);
  void OnTypingPause(wxTimerEvent &event);
  void OnCompletion(LspCompletionEvent &event);
  // Asks the server for the words at the caret. `trigger` is the trigger
  // character that was typed; empty when the user asked or paused.
  void Request(const wxString &trigger);
  // Whether `ch` is a trigger character of the server of the file.
  bool IsTrigger(wxChar ch) const;
  // Whether `ch` is a character of a word (a letter, a digit, `_`).
  bool IsWordChar(wxChar ch) const;
  // The start of the word that ends at the caret (the caret when there is
  // no word).
  int GetWordStart() const;
  // Opens the list of the editor with `items`, for the word before the caret.
  void Show(const std::vector<LspCompletionItem> &items);
  // The text of the list that AutoCompShow() takes: each item once, with the
  // image of its kind.
  wxString MakeList(const std::vector<LspCompletionItem> &items) const;
  // The icons of the kinds, as the images of the list (the kind is the type).
  // Once, and again when the DPI changes.
  void RegisterIcons();

  IEditor *m_editor;
  wxStyledTextCtrl *m_ctrl;
  // Started at each letter that is typed: when it fires, the user paused.
  wxTimer m_typingTimer;
  // The request in flight (0: none), and the start of the word that it was
  // asked for: its answer is for that word only.
  RequestID m_requestId{0};
  int m_requestWordStart{0};
};
