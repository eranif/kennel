#pragma once

#include "core/IEditor.h"
#include "core/lsp/LspEvent.h"
#include "core/lsp/LspSignatureHelp.h"

#include <cstdint>
#include <wx/event.h>
#include <wx/stc/stc.h>
#include <wx/timer.h>

class SignatureHelpPopup;

// The signature help of a file editor, from its language server: a popup above
// the line of the caret (SignatureHelpPopup) shows the function that is called
// there and the parameter of the caret. It opens:
//
//   - on Ctrl+Shift+Space (the Control key, also on macOS);
//   - after a trigger character of the server (`(`, `,`); a retrigger
//     character of the server only updates a popup that shows.
//
// While it shows, the server is asked again when the caret moves or the text
// changes: the parameter in bold follows, and the popup closes when the server
// has no signature there (the caret left the call). Up / Down choose among the
// overloads, Esc closes. It also closes when the editor scrolls or loses the
// focus. An open completion list takes Up, Down and Esc first.
class EditorSignatureHelp : public wxEvtHandler {
public:
  // `editor` is the file page that owns `ctrl` and this object.
  EditorSignatureHelp(IEditor *editor, wxStyledTextCtrl *ctrl);
  ~EditorSignatureHelp() override;

  EditorSignatureHelp(const EditorSignatureHelp &) = delete;
  EditorSignatureHelp &operator=(const EditorSignatureHelp &) = delete;

  // Asks the server for the signatures at the caret, as if the user asked.
  void Invoke();

  // Hides the popup, and drops the request and the refresh that wait.
  void Close();

private:
  void OnCharAdded(wxStyledTextEvent &event);
  void OnKeyDown(wxKeyEvent &event);
  // The keys of the popup while it shows; false for another key.
  bool HandlePopupKey(const wxKeyEvent &event);
  void OnUpdateUI(wxStyledTextEvent &event);
  void OnKillFocus(wxFocusEvent &event);
  void OnRefreshTimer(wxTimerEvent &event);
  void OnSignatureHelp(LspSignatureHelpEvent &event);
  // Asks the server for the signatures at the caret. `character` is the one
  // that was typed, for kTriggerCharacter.
  void Request(LspSignatureTriggerKind kind,
               const wxString &character = wxEmptyString);
  // What the server is told about a request that is made now.
  LspSignatureContext BuildContext(LspSignatureTriggerKind kind,
                                   const wxString &character);
  // Keeps the caret, the text and the scroll position of a request.
  void RememberView(int pos);
  // Whether the caret or the text is not what the server was last asked for.
  bool IsStale() const;
  // Whether the editor scrolled since the server was last asked.
  bool IsViewMoved() const;
  // Whether `point` of the editor is where its text shows.
  bool IsInView(const wxPoint &point) const;
  // Shows the popup at the line of the caret, or moves it there. Closes when
  // the caret is not in view.
  void ShowPopup();

  IEditor *m_editor;
  wxStyledTextCtrl *m_ctrl;
  // Made once, shown and hidden: a child of the editor.
  SignatureHelpPopup *m_popup{nullptr};
  // The pause before the server is asked again.
  wxTimer m_refreshTimer;
  // The request in flight (0: none), and the caret, the change counter and the
  // scroll position that it was made for.
  RequestID m_requestId{0};
  int m_requestPos{0};
  uint64_t m_requestChange{0};
  int m_requestFirstLine{0};
  int m_requestXOffset{0};
  // The user asked, and no popup has shown for it yet (until Close()).
  bool m_manualPending{false};
};
