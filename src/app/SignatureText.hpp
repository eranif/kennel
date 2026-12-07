#pragma once

#include <cstddef>
#include <wx/dc.h>
#include <wx/gdicmn.h>
#include <wx/string.h>

// A line of text with one part in bold, wrapped at its spaces to a width: what
// the signature help shows. The text is measured and drawn by the same walk, so
// the size is that of what is drawn.
class SignatureText {
public:
  // The part from `boldStart` up to `boldEnd` of `text` is bold.
  SignatureText(const wxString &text, size_t boldStart, size_t boldEnd)
      : m_text{text}, m_boldStart{boldStart}, m_boldEnd{boldEnd} {}

  // The size of the text in the font of `dc`, in lines of `maxWidth` pixels.
  wxSize Measure(wxDC &dc, int maxWidth) const;
  // How far from the top the line that ends the bold part reaches (the first
  // line when no part is bold).
  int GetBoldBottom(wxDC &dc, int maxWidth) const;
  // Draws the text at `origin`, in the font and the colour of `dc`.
  void Draw(wxDC &dc, const wxPoint &origin, int maxWidth) const;

private:
  // Places each piece; draws it at `origin` when `origin` is not null.
  wxSize Walk(wxDC &dc, const wxPoint *origin, int maxWidth) const;
  // Places `piece` at `at` (on the next line when it does not fit), draws it
  // when `origin` is not null, and returns where the next one goes.
  wxPoint PlacePiece(wxDC &dc, const wxString &piece, wxPoint at,
                     const wxPoint *origin, int maxWidth) const;
  // How many characters of `piece` fit on a line of `maxWidth` pixels, in the
  // font of `dc`.
  size_t GetFitLength(wxDC &dc, const wxString &piece, int maxWidth) const;
  // The end of the piece that starts at `from`: after a space, or where the
  // bold part starts or ends.
  size_t GetPieceEnd(size_t from) const;

  wxString m_text;
  size_t m_boldStart;
  size_t m_boldEnd;
};
