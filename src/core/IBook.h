#pragma once

#include <cstddef>
#include <vector>
#include <wx/event.h>
#include <wx/gdicmn.h>
#include <wx/string.h>

class wxBitmap;
class wxBitmapBundle;
class wxWindow;
enum class TabHeight;
struct UiPrefs;

// Bind these events on IBook::GetWindow(). The app provides their definitions.
// Close requested: GetInt() is the tab index. Veto() keeps the page open.
wxDECLARE_EVENT(wxEVT_BOOK_TAB_CLOSE_REQUESTED, wxNotifyEvent);
// The two context menu events below may be a BookContextMenuEvent: where the
// click was, for a book that shows the menu after the click (the pointer may
// have moved). Without it, the menu opens at the pointer.
class BookContextMenuEvent : public wxCommandEvent {
public:
  BookContextMenuEvent(wxEventType type, int id, const wxPoint &screenPosition)
      : wxCommandEvent(type, id), m_screenPosition(screenPosition) {}
  wxEvent *Clone() const override { return new BookContextMenuEvent(*this); }
  const wxPoint &GetScreenPosition() const { return m_screenPosition; }

private:
  wxPoint m_screenPosition;
};
// Tab context menu: GetInt() is the tab index under the pointer.
wxDECLARE_EVENT(wxEVT_BOOK_TAB_CONTEXT_MENU, wxCommandEvent);
// Empty bar context menu: GetInt() is wxNOT_FOUND.
wxDECLARE_EVENT(wxEVT_BOOK_BAR_CONTEXT_MENU, wxCommandEvent);
// The sash of the tree pane moved: GetInt() is its position.
wxDECLARE_EVENT(wxEVT_BOOK_TREE_SASH_CHANGED, wxCommandEvent);
// A click on a page's tab is over (the mouse is released) and the page is the
// current one: the book's own control may have taken the focus, so the page
// can take it back now.
wxDECLARE_EVENT(wxEVT_BOOK_PAGE_CLICKED, wxCommandEvent);

class IBook {
public:
  virtual ~IBook() = default;

  // The app owns this window. It is also the event source for this book.
  virtual wxWindow *GetWindow() = 0;
  // The window to use as the parent when creating a page.
  virtual wxWindow *GetPageParent() { return GetWindow(); }
  virtual bool AddPage(wxWindow *page, const wxString &title) = 0;
  virtual bool DeletePage(size_t page) = 0;
  virtual bool DeleteAllPages() = 0;
  virtual size_t GetPageCount() const = 0;
  virtual wxWindow *GetPage(size_t page) const = 0;
  virtual std::vector<wxWindow *> GetPageWindows() const {
    const size_t count = GetPageCount();
    std::vector<wxWindow *> pages;
    pages.reserve(count);
    for (size_t index = 0; index < count; ++index) {
      pages.push_back(GetPage(index));
    }
    return pages;
  }
  virtual wxWindow *GetCurrentPage() const = 0;
  virtual int FindPage(const wxWindow *page) const = 0;
  virtual int ChangeSelection(size_t page) = 0;
  virtual void MovePage(size_t page, size_t position) = 0;
  virtual wxString GetPageText(size_t page) const = 0;
  virtual bool SetPageText(size_t page, const wxString &text) = 0;
  virtual bool SetPageToolTip(size_t page, const wxString &text) = 0;
  virtual wxBitmap GetPageBitmap(size_t page) const = 0;
  virtual bool SetPageBitmap(size_t page, const wxBitmapBundle &bitmap) = 0;
  virtual bool SupportsTabGroups() const { return true; }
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

  // The group containing the selected tab stays open.
  bool CanCollapseAnyGroup() const {
    if (!AreGroupsShown()) {
      return false;
    }
    for (const int group : GetGroups()) {
      if (!IsGroupCollapsed(group) && !IsSelectedInGroup(group)) {
        return true;
      }
    }
    return false;
  }

  bool CanExpandAnyGroup() const {
    if (!AreGroupsShown()) {
      return false;
    }
    for (const int group : GetGroups()) {
      if (IsGroupCollapsed(group)) {
        return true;
      }
    }
    return false;
  }

  void SetAllGroupsCollapsed(bool collapsed) {
    for (const int group : GetGroups()) {
      SetGroupCollapsed(group, collapsed);
    }
  }

  virtual bool SupportsTabPosition(wxDirection) const { return true; }
  virtual void ApplyTabPosition(const UiPrefs &prefs) = 0;
  virtual void SendSizeEvent() = 0;
  virtual bool SupportsTabCloseButtons() const { return true; }
  virtual bool SupportsTabHeight() const { return true; }
  virtual void SetTabHeight(TabHeight height) = 0;
  virtual void ApplyAppearance(const UiPrefs &prefs) = 0;
};
