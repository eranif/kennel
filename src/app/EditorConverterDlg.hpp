#pragma once

#include "UI.hpp"
#include "app/Editor.h"

// The Editor Converter: the line endings (LF or CRLF), the indentation (tabs
// or spaces) and the step of the indentation (2, 4 or 8 columns) that the text
// of a file editor is converted to (Editor::Convert()).
class EditorConverterDlg : public EditorConverterDlgBase {
public:
  // Shows `format`, the one of the text now. `indentFixed`: the text needs tabs
  // (a Makefile): Tabs is chosen, and the choice is disabled.
  EditorConverterDlg(wxWindow *parent, const EditorFormat &format,
                     bool indentFixed);
  ~EditorConverterDlg() override;

  // What the user chose.
  EditorFormat GetFormat() const;

private:
  // The sizes of the steps, in the order of the step choice.
  static constexpr int kStepSizes[] = {2, 4, 8};
  // The row of the step choice of `size`; the one of 4 for another size.
  int GetStepRow(int size) const;
};
