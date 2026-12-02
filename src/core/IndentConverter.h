#pragma once

#include "core/IndentDetector.h"

#include <wx/string.h>

// Gives the indentation of a line another style at the same level: each step
// of `fromSize` columns becomes a step of the new style, and the columns left
// over (an alignment: the " * " of a block comment, the arguments under a
// parenthesis) stay as they are. With tabs, a step is one tab. GUI-free.
class IndentConverter {
public:
  // `fromSize`: the columns of a step of the text as it is now (when 0, the
  // columns are kept). `to`: the new style; its size is 2, 4 or 8.
  IndentConverter(int fromSize, const IndentStyle &to);

  // The whitespace in the new style of an indentation of `columns` (in the
  // columns of the text as it is now).
  wxString MakeIndent(int columns) const;

private:
  // The columns of an indentation of `columns` in the new style.
  int GetNewColumns(int columns) const;

  int m_fromSize;
  IndentStyle m_to;
};
