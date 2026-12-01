// Copied from CodeLite (Plugin/DataViewTypeHelper.h).
#pragma once

#include <wx/dataview.h>
#include <wx/event.h>
#include <wx/timer.h>

/// Adds type-ahead (incremental search) support to a wxDataViewCtrl: typing
/// while the control has focus accumulates a search buffer and selects the
/// next row (starting just after the current selection, wrapping around)
/// whose visible text starts with it. The buffer resets after a short period
/// of inactivity, or immediately on a non-matching keystroke.
///
/// The options: how the text is compared (starts with, or contains), and which
/// column is compared (all of them, or one).
class DataViewTypeHelper : public wxEvtHandler {
public:
  enum class SearchMethod {
    kStartsWith,
    kContains,
  };
  /// The value of `column` that searches the text of every column.
  static constexpr int kAllColumns = -1;

  /// `column` is kAllColumns, or the number of the column to search. A number
  /// that the control has no column for logs a warning, and the first column
  /// (0) is searched.
  explicit DataViewTypeHelper(
      wxDataViewCtrl *ctrl,
      SearchMethod searchMethod = SearchMethod::kStartsWith,
      int column = kAllColumns);
  ~DataViewTypeHelper() override;

  DataViewTypeHelper(const DataViewTypeHelper &) = delete;
  DataViewTypeHelper &operator=(const DataViewTypeHelper &) = delete;

private:
  void OnKeyDown(wxKeyEvent &event);
  void OnTimer(wxTimerEvent &event);
  /**
   * Retrieves the text that the search looks at in a row: the text of the
   * column that is searched, or the text of all the columns joined by spaces
   * (see m_column).
   *
   * @param item The wxDataViewItem representing the specific row to extract
   * text from.
   * @return A wxString containing the text, or an empty string if no model
   * exists or no text is found.
   */
  wxString GetRowText(const wxDataViewItem &item) const;
  /// The text of one cell: a string or the text of an icon-text; empty for
  /// another type.
  wxString GetCellText(const wxDataViewModel &model, const wxDataViewItem &item,
                       unsigned int column) const;
  /// `column` when the control has it, or kAllColumns; otherwise 0 and a
  /// warning.
  int GetValidColumn(int column) const;
  void SelectMatch(const wxString &searchText);
  void CollectVisibleItems(const wxDataViewItem &parent,
                           wxDataViewItemArray &items) const;

  wxDataViewCtrl *m_ctrl = nullptr;
  wxTimer m_timer;
  wxString m_searchBuffer;
  SearchMethod m_searchMethod{SearchMethod::kStartsWith};
  // The column that is searched, or kAllColumns (checked in the constructor).
  int m_column{kAllColumns};
};
