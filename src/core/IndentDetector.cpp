#include "core/IndentDetector.h"

#include <wx/tokenzr.h>

std::optional<IndentStyle> IndentDetector::Detect(const wxString &text) const {
  Counts counts;
  wxStringTokenizer lines(text, "\r\n", wxTOKEN_STRTOK);
  while (lines.HasMoreTokens()) {
    ReadLine(lines.GetNextToken(), &counts);
  }
  if (counts.tabLines == 0 && counts.spaceLines == 0) {
    return std::nullopt;
  }
  IndentStyle style;
  style.useTabs = counts.tabLines > counts.spaceLines;
  style.size = style.useTabs ? 0 : GetMostCommonStep(counts);
  return style;
}

void IndentDetector::ReadLine(const wxString &line, Counts *counts) const {
  const size_t text = line.find_first_not_of(" \t");
  if (text == wxString::npos) {
    return; // Empty, or only spaces
  }
  if (line[0] == '\t') {
    ++counts->tabLines;
    return;
  }
  // A line of a block comment (" * text") is not a step of the code.
  const int spaces = static_cast<int>(line.find_first_not_of(' '));
  if (spaces > 0 && line[text] != '*') {
    ++counts->spaceLines;
    const int step = spaces - counts->lastSpaces;
    if (counts->lastSpaces >= 0 && (step == 2 || step == 4 || step == 8)) {
      ++counts->steps[step];
    }
  }
  if (line[text] != '*') {
    counts->lastSpaces = spaces;
  }
}

int IndentDetector::GetMostCommonStep(const Counts &counts) const {
  int best = 0;
  int seen = 0;
  // The map is in the order of the steps: the smallest wins a tie.
  for (const auto &[step, times] : counts.steps) {
    if (times > seen) {
      best = step;
      seen = times;
    }
  }
  return best;
}
