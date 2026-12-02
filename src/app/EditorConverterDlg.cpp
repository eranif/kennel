#include "EditorConverterDlg.hpp"

EditorConverterDlg::EditorConverterDlg(wxWindow *parent,
                                       const EditorFormat &format,
                                       bool indentFixed)
    : EditorConverterDlgBase(parent) {
  m_choiceEol->SetSelection(format.eolMode == wxSTC_EOL_CRLF ? 1 : 0);
  m_choiceIndent->SetSelection(format.indent.useTabs || indentFixed ? 0 : 1);
  m_choiceIndent->Enable(!indentFixed);
  m_choiceStep->SetSelection(GetStepRow(format.indent.size));
  GetSizer()->Fit(this);
  CentreOnParent();
}

EditorConverterDlg::~EditorConverterDlg() {}

EditorFormat EditorConverterDlg::GetFormat() const {
  EditorFormat format;
  format.eolMode =
      m_choiceEol->GetSelection() == 1 ? wxSTC_EOL_CRLF : wxSTC_EOL_LF;
  format.indent.useTabs = m_choiceIndent->GetSelection() == 0;
  format.indent.size = kStepSizes[m_choiceStep->GetSelection()];
  return format;
}

int EditorConverterDlg::GetStepRow(int size) const {
  for (int row = 0; row < 3; ++row) {
    if (kStepSizes[row] == size) {
      return row;
    }
  }
  return 1;
}
