#pragma once

#include <cstddef>
#include <vector>
#include <wx/event.h>
#include <wx/string.h>

class wxBitmap;
class wxBitmapBundle;
class wxWindow;
enum class TabHeight;
struct UiPrefs;

// Bind these events on IBook::GetWindow(). The app provides their definitions.
// Close requested: GetInt() is the tab index. Veto() keeps the page open.
wxDECLARE_EVENT(wxEVT_BOOK_TAB_CLOSE_REQUESTED, wxNotifyEvent);
// Tab context menu: GetInt() is the tab index under the pointer.
wxDECLARE_EVENT(wxEVT_BOOK_TAB_CONTEXT_MENU, wxCommandEvent);
// Empty bar context menu: GetInt() is wxNOT_FOUND.
wxDECLARE_EVENT(wxEVT_BOOK_BAR_CONTEXT_MENU, wxCommandEvent);

class IBook {
public:
  virtual ~IBook() = default;

  // The app owns this window. It is also the event source for this book.
  virtual wxWindow *GetWindow() const = 0;
  virtual bool AddPage(wxWindow *page, const wxString &title) = 0;
  virtual bool DeletePage(size_t page) = 0;
  virtual bool DeleteAllPages() = 0;
  virtual size_t GetPageCount() const = 0;
  virtual wxWindow *GetPage(size_t page) const = 0;
  virtual wxWindow *GetCurrentPage() const = 0;
  virtual int FindPage(const wxWindow *page) const = 0;
  virtual int ChangeSelection(size_t page) = 0;
  virtual void MovePage(size_t page, size_t position) = 0;
  virtual wxString GetPageText(size_t page) const = 0;
  virtual bool SetPageText(size_t page, const wxString &text) = 0;
  virtual bool SetPageToolTip(size_t page, const wxString &text) = 0;
  virtual wxBitmap GetPageBitmap(size_t page) const = 0;
  virtual bool SetPageBitmap(size_t page, const wxBitmapBundle &bitmap) = 0;
  virtual int AddPageToNewGroup(size_t page, const wxString &name) = 0;
  virtual bool AddPageToGroup(size_t page, int group) = 0;
  virtual void Ungroup(int group) = 0;
  virtual std::vector<int> GetGroups() const = 0;
  virtual wxString GetGroupName(int group) const = 0;
  virtual void SetGroupName(int group, const wxString &name) = 0;
  virtual bool AreGroupsShown() const = 0;
  virtual bool IsGroupCollapsed(int group) const = 0;
  virtual bool IsSelectedInGroup(int group) const = 0;
  virtual bool SetGroupCollapsed(int group, bool collapsed) = 0;
  virtual void SetTabPosition(wxDirection position) = 0;
  virtual void SendSizeEvent() = 0;
  virtual void SetTabHeight(TabHeight height) = 0;
  virtual void ApplyAppearance(const UiPrefs &prefs) = 0;
};
