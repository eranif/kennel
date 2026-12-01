// Copied from CodeLite (Plugin/DataViewTypeHelper.cpp).
#include "app/DataViewTypeHelper.h"

#include "core/Logger.h"

#include <wx/dvrenderers.h>

namespace {
constexpr int SEARCH_RESET_TIMEOUT_MS = 1200;
}

DataViewTypeHelper::DataViewTypeHelper(wxDataViewCtrl *ctrl,
                                       SearchMethod searchMethod, int column)
    : m_ctrl(ctrl), m_timer(this), m_searchMethod(searchMethod),
      m_column(GetValidColumn(column)) {
  m_ctrl->Bind(wxEVT_KEY_DOWN, &DataViewTypeHelper::OnKeyDown, this);
  Bind(wxEVT_TIMER, &DataViewTypeHelper::OnTimer, this, m_timer.GetId());
}

DataViewTypeHelper::~DataViewTypeHelper() {
  m_timer.Stop();
  Unbind(wxEVT_TIMER, &DataViewTypeHelper::OnTimer, this, m_timer.GetId());
  m_ctrl->Unbind(wxEVT_KEY_DOWN, &DataViewTypeHelper::OnKeyDown, this);
}

void DataViewTypeHelper::OnKeyDown(wxKeyEvent &event) {
  wxChar ch = event.GetUnicodeKey();
  if (ch == WXK_NONE || event.HasModifiers() || wxIscntrl(ch)) {
    m_searchBuffer.clear();
    event.Skip();
    return;
  }

  m_searchBuffer << ch;
  SelectMatch(m_searchBuffer);
  m_timer.StartOnce(SEARCH_RESET_TIMEOUT_MS);
}

void DataViewTypeHelper::OnTimer(wxTimerEvent &WXUNUSED(event)) {
  m_searchBuffer.clear();
}

wxString DataViewTypeHelper::GetRowText(const wxDataViewItem &item) const {
  const wxDataViewModel *model = m_ctrl->GetModel();
  if (!model) {
    return wxEmptyString;
  }

  if (m_column != kAllColumns) {
    return GetCellText(*model, item, static_cast<unsigned int>(m_column));
  }
  wxString text;
  for (unsigned int col = 0; col < m_ctrl->GetColumnCount(); ++col) {
    const wxString cell = GetCellText(*model, item, col);
    if (!cell.empty()) {
      text << (text.empty() ? "" : " ") << cell;
    }
  }
  return text;
}

wxString DataViewTypeHelper::GetCellText(const wxDataViewModel &model,
                                         const wxDataViewItem &item,
                                         unsigned int column) const {
  wxVariant value;
  model.GetValue(value, item, column);
  const wxString variantType = value.GetType();
  if (variantType == "string") {
    return value.GetString();
  }
  if (variantType == "wxDataViewIconText") {
    wxDataViewIconText iconText;
    iconText << value;
    return iconText.GetText();
  }
  return wxEmptyString;
}

int DataViewTypeHelper::GetValidColumn(int column) const {
  if (column == kAllColumns ||
      (column >= 0 &&
       static_cast<unsigned int>(column) < m_ctrl->GetColumnCount())) {
    return column;
  }
  KLOG_WARN() << "DataViewTypeHelper: no column " << column
              << " (the control has " << m_ctrl->GetColumnCount()
              << "), searching the first one";
  return 0;
}

void DataViewTypeHelper::CollectVisibleItems(const wxDataViewItem &parent,
                                             wxDataViewItemArray &items) const {
  const wxDataViewModel *model = m_ctrl->GetModel();
  wxDataViewItemArray children;
  model->GetChildren(parent, children);
  for (const wxDataViewItem &child : children) {
    items.push_back(child);
    if (model->IsContainer(child) && m_ctrl->IsExpanded(child)) {
      CollectVisibleItems(child, items);
    }
  }
}

void DataViewTypeHelper::SelectMatch(const wxString &searchText) {
  if (!m_ctrl->GetModel()) {
    return;
  }

  wxDataViewItemArray items;
  CollectVisibleItems(wxDataViewItem(), items);
  if (items.empty()) {
    return;
  }

  // Start searching at the current selection (if any) and wrap around. If
  // the current selection still matches the (possibly longer) search text,
  // it is found first and stays selected; otherwise the search advances
  // forward from it, rather than always jumping back to the first match.
  size_t startIndex = 0;
  wxDataViewItem current = m_ctrl->GetSelection();
  if (current.IsOk()) {
    int idx = items.Index(current);
    if (idx != wxNOT_FOUND) {
      startIndex = static_cast<size_t>(idx);
    }
  }

  for (size_t i = 0; i < items.size(); ++i) {
    const wxDataViewItem &item = items[(startIndex + i) % items.size()];
    wxString text = GetRowText(item);
    bool isMatch{false};
    switch (m_searchMethod) {
    case SearchMethod::kStartsWith:
      isMatch = text.Lower().StartsWith(searchText.Lower());
      break;
    case SearchMethod::kContains:
      isMatch = text.Lower().Contains(searchText.Lower());
      break;
    }

    if (isMatch) {
      m_ctrl->UnselectAll();
      m_ctrl->Select(item);
      m_ctrl->SetCurrentItem(item);
      m_ctrl->EnsureVisible(item);
      wxDataViewEvent evt(wxEVT_DATAVIEW_SELECTION_CHANGED, m_ctrl, item);
      m_ctrl->ProcessWindowEvent(evt);
      return;
    }
  }
}
