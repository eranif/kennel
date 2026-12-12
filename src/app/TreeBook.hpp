#pragma once

#include "UI.hpp"
#include "core/IBook.h"

class wxRendererNative;

class TreeBook : public TreeBookBase, public IBook {
public:
  TreeBook(wxWindow *parent, const UiPrefs &prefs);

#ifdef __WXMSW__
  static wxRendererNative *CreateSelectionRenderer();
#endif

  wxWindow *GetWindow() override;
  wxWindow *GetPageParent() override;
  bool AddPage(wxWindow *page, const wxString &title) override;
  bool DeletePage(size_t page) override;
  bool DeleteAllPages() override;
  size_t GetPageCount() const override;
  wxWindow *GetPage(size_t page) const override;
  std::vector<wxWindow *> GetPageWindows() const override;
  wxWindow *GetCurrentPage() const override;
  int FindPage(const wxWindow *page) const override;
  int ChangeSelection(size_t page) override;
  void MovePage(size_t page, size_t position) override;
  wxString GetPageText(size_t page) const override;
  bool SetPageText(size_t page, const wxString &text) override;
  wxBitmap GetPageBitmap(size_t page) const override;
  bool SetPageBitmap(size_t page, const wxBitmapBundle &bitmap) override;

  // Optional features this book leaves out.
  bool SetPageToolTip(size_t, const wxString &) override { return false; }
  bool SupportsTabCloseButtons() const override { return false; }
  bool SupportsTabHeight() const override { return false; }
  void SetTabHeight(TabHeight) override {}

  int AddPageToNewGroup(size_t page, const wxString &name) override;
  bool AddPageToGroup(size_t page, int group) override;
  void Ungroup(int group) override;
  std::vector<int> GetGroups() const override;
  wxString GetGroupName(int group) const override;
  void SetGroupName(int group, const wxString &name) override;
  bool AreGroupsShown() const override { return true; }
  bool IsGroupCollapsed(int group) const override;
  bool IsSelectedInGroup(int group) const override;
  bool SetGroupCollapsed(int group, bool collapsed) override;

  bool SupportsTabPosition(wxDirection position) const override;
  void ApplyTabPosition(const UiPrefs &prefs) override;
  void SendSizeEvent() override;
  void ApplyAppearance(const UiPrefs &prefs) override;

private:
#ifdef __WXMSW__
  class SelectionRenderer;
#endif

  // The tree owns the visible order. A row links to the matching simplebook
  // page.
  class PageData final : public wxClientData {
  public:
    explicit PageData(wxWindow *window) : page(window) {}
    wxWindow *const page;
  };

  class GroupData final : public wxClientData {
  public:
    GroupData(int group, size_t colourIndex) : id(group), colour(colourIndex) {}
    const int id;
    const size_t colour;
  };

  void AlignTreeTextLeft();
  void ExpandParent(const wxDataViewItem &item);
  void ApplyGlassToTreePane();
  wxDataViewItem GetItemAt(size_t index) const;
  wxDataViewItemArray GetPageItems() const;
  wxDataViewItem GetNextSibling(const wxDataViewItem &item) const;
  wxDataViewItem GetGroupItem(int group) const;
  int GetGroupId(const wxDataViewItem &item) const;
  size_t GetGroupColour(const wxDataViewItem &item) const;
  size_t GetLeastUsedGroupColour() const;
  wxBitmapBundle CreateGroupIcon(size_t colour) const;
  wxDataViewItem GetSelectedGroup() const;
  wxWindow *GetPageFromItem(const wxDataViewItem &item) const;
  wxDataViewIconText GetRow(const wxDataViewItem &item) const;
  void MoveRow(const wxDataViewItem &item, const wxDataViewItem &parent,
               const wxDataViewItem &before = {});
  void DeleteEmptyGroup(const wxDataViewItem &group);
  void RemoveRow(const wxDataViewItem &item);
  bool DeleteBookPage(int bookIndex, size_t treeIndex);
  void SelectNeighbourBeforeRemoval(size_t index);
  void OnSashChanged(wxSplitterEvent &event) override;
  void SyncTreeSelection();
  void SendSelectionChanged(int selection, int previous);
  void OnTreeSelection(wxDataViewEvent &event) override;
  bool SelectPageFromItem(const wxDataViewItem &item);
  void SendPageClickedWhenReleased();
  wxPoint GetMenuScreenPosition(const wxDataViewEvent &event) const;
  void SendTabContextMenu(wxWindow *page, const wxPoint &position);
  void SelectGroupRow(const wxDataViewItem &item);
  void SendContextMenu(int index, const wxPoint &position);
  void OnTreeContextMenu(wxDataViewEvent &event) override;
  void OnGroupCollapsing(wxDataViewEvent &event) override;

  int m_nextGroupId = 0;
};
