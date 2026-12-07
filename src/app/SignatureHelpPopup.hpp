#pragma once

#include "UI.hpp"
#include "app/SignatureText.hpp"
#include "core/lsp/LspSignatureHelp.h"

// The signature of the function that is called at the caret (see
// EditorSignatureHelp), with the parameter of the caret in bold, and "1/3" in
// front when the function has overloads. It is a popup that never takes the
// keyboard: the editor keeps it. It is made once for an editor, and shown and
// hidden again.
class SignatureHelpPopup : public SignatureHelpPopupBase {
public:
  explicit SignatureHelpPopup(wxWindow *parent);
  ~SignatureHelpPopup() override;

  // The signatures to show. The one that shows is the one of the server, until
  // the user chooses another (MoveSelection()): that choice stays while the
  // popup shows and the signatures are the same.
  void SetSignatures(const LspSignatures &signatures);
  // Shows the popup above the line whose screen rectangle is `line` (under it
  // when there is no room), or moves it there. A popup that shows keeps its
  // place from left to right.
  void ShowAt(const wxRect &line);
  bool HasOverloads() const { return m_signatures.items.size() > 1; }
  // Shows the signature `delta` further (goes round at the ends).
  void MoveSelection(int delta);

private:
  void OnPaint(wxPaintEvent &event) override;
  // What the popup shows now.
  SignatureText GetText() const;
  // The usable part of the screen that the editor is on.
  wxRect GetWorkArea() const;
  // The widest that a line of the text may be, in pixels.
  int GetMaxTextWidth() const;
  // The size of the popup for GetText().
  wxSize GetBestPopupSize() const;
  // Where a popup of `size` goes on the screen for `line` (see ShowAt()): not
  // higher than the room on that side of the line.
  wxRect GetPopupRect(const wxRect &line, wxSize size) const;

  // `active` is the index of the signature that shows.
  LspSignatures m_signatures;
  // The user chose the signature that shows.
  bool m_chosenByUser{false};
  // The rounded corners and the shadow are set once, when it first shows (the
  // native window must exist).
  bool m_styled{false};
};
