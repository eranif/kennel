#include "app/SignatureText.hpp"

#include <algorithm>

wxSize SignatureText::Measure(wxDC &dc, int maxWidth) const {
  return Walk(dc, nullptr, maxWidth);
}

int SignatureText::GetBoldBottom(wxDC &dc, int maxWidth) const {
  // The text up to there is laid out as it is in the whole text.
  const SignatureText upToBold{m_text.substr(0, m_boldEnd), m_boldStart,
                               m_boldEnd};
  return upToBold.Measure(dc, maxWidth).y;
}

void SignatureText::Draw(wxDC &dc, const wxPoint &origin, int maxWidth) const {
  Walk(dc, &origin, maxWidth);
}

wxSize SignatureText::Walk(wxDC &dc, const wxPoint *origin,
                           int maxWidth) const {
  const wxFont normal = dc.GetFont();
  wxPoint at{0, 0};
  int width = 0;
  for (size_t from = 0, end = 0; from < m_text.length(); from = end) {
    end = GetPieceEnd(from);
    const bool bold = from >= m_boldStart && from < m_boldEnd;
    dc.SetFont(bold ? normal.Bold() : normal);
    end = from + GetFitLength(dc, m_text.substr(from, end - from), maxWidth);
    at = PlacePiece(dc, m_text.substr(from, end - from), at, origin, maxWidth);
    width = std::max(width, at.x);
  }
  dc.SetFont(normal);
  return {width, at.y + dc.GetCharHeight()};
}

wxPoint SignatureText::PlacePiece(wxDC &dc, const wxString &piece, wxPoint at,
                                  const wxPoint *origin, int maxWidth) const {
  const int width = dc.GetTextExtent(piece).x;
  if (at.x > 0 && at.x + width > maxWidth) {
    at = {0, at.y + dc.GetCharHeight()};
  }
  if (origin != nullptr) {
    dc.DrawText(piece, *origin + at);
  }
  return {at.x + width, at.y};
}

size_t SignatureText::GetFitLength(wxDC &dc, const wxString &piece,
                                   int maxWidth) const {
  wxArrayInt widths;
  if (!dc.GetPartialTextExtents(piece, widths)) {
    return piece.length();
  }
  const auto tooWide = std::upper_bound(widths.begin(), widths.end(), maxWidth);
  // At least one character: the walk must go on.
  return std::max<size_t>(tooWide - widths.begin(), 1);
}

size_t SignatureText::GetPieceEnd(size_t from) const {
  const size_t space = m_text.find(' ', from);
  size_t end = space == wxString::npos ? m_text.length() : space + 1;
  for (const size_t edge : {m_boldStart, m_boldEnd}) {
    if (edge > from && edge < end) {
      end = edge;
    }
  }
  return end;
}
