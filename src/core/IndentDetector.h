#pragma once

#include <map>
#include <optional>
#include <wx/string.h>

// How the lines of a text are indented.
struct IndentStyle {
  bool useTabs{false};
  // The columns of one step of indentation: 2, 4 or 8. 0 when it is not known
  // (a text indented with tabs: the width of a tab is a choice of the reader).
  int size{0};
};

// Finds how a text is indented from its indented lines: with tabs or with
// spaces (what most of them start with), and for spaces the width of a step
// (the increase from a line to the next that is seen most often: 2, 4 or 8).
// GUI-free.
class IndentDetector {
public:
  // Nothing when no line of `text` is indented.
  std::optional<IndentStyle> Detect(const wxString &text) const;

private:
  // What the lines tell so far.
  struct Counts {
    int tabLines{0};
    int spaceLines{0};
    // The indentation (in spaces) of the last line that is indented with
    // spaces or not at all; -1 before the first one.
    int lastSpaces{-1};
    // How many times each step (2, 4, 8) was seen from a line to the next.
    std::map<int, int> steps;
  };
  // Adds what `line` tells to `counts`. A line that is empty or only spaces
  // tells nothing.
  void ReadLine(const wxString &line, Counts *counts) const;
  // Whether `line`, whose text starts at `text`, is a line of a block comment
  // (" * text", " */").
  bool IsCommentLine(const wxString &line, size_t text) const;
  // The step seen most often (the smallest of those seen as often); 0 when none
  // was seen.
  int GetMostCommonStep(const Counts &counts) const;
};
