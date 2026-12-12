#include "app/TreeBook.hpp"

#include "app/DataViewUtils.hpp"
#include "app/PopupStyle.hpp"
#include "core/UiPrefs.h"

#include <wx/bmpbndl.h>
#include <wx/bookctrl.h>
#include <wx/utils.h>
#include <wx/wupdlock.h>

#include <algorithm>

#ifdef __WXMSW__
#include "app/ThemeManager.h"
#include <wx/dc.h>
#include <wx/msw/wrapwin.h>
#include <wx/renderer.h>
#endif

wxDEFINE_EVENT(wxEVT_BOOK_TREE_SASH_CHANGED, wxCommandEvent);
wxDEFINE_EVENT(wxEVT_BOOK_PAGE_CLICKED, wxCommandEvent);

namespace {
constexpr int kTreeIndent = 16;
// Group icon colours, handed out in this order.
const char *const kGroupColours[] = {
    "#E5484D", "#F76B15", "#FFB224", "#46A758", "#12A594", "#0091FF",
    "#3E63DD", "#8E4EC6", "#D6409F", "#978365", "#00A2C7", "#AB6400"};
} // namespace

#ifdef __WXMSW__
class TreeBook::SelectionRenderer final : public wxDelegateRendererNative {
public:
  SelectionRenderer() : wxDelegateRendererNative(GetDefault()) {}

  void DrawItemSelectionRect(wxWindow *window, wxDC &dc, const wxRect &rect,
                             int flags) override {
    const auto colours = GetSelectionColours(window, flags);
    if (!colours) {
      m_rendererNative.DrawItemSelectionRect(window, dc, rect, flags);
      return;
    }
    const bool focused = (flags & wxCONTROL_FOCUSED) != 0;
    const wxColour fill =
        focused ? colours->background : GetUnfocusedFill(*colours);
    wxDCBrushChanger brush(dc, wxBrush(fill));
    wxDCPenChanger pen(dc, *wxTRANSPARENT_PEN);
    dc.DrawRectangle(rect);
    if (focused && (flags & wxCONTROL_CURRENT)) {
      m_rendererNative.DrawFocusRect(window, dc, rect, flags);
    }
  }

  void DrawItemText(wxWindow *window, wxDC &dc, const wxString &text,
                    const wxRect &rect, int align, int flags,
                    wxEllipsizeMode ellipsize) override {
    if (const auto colours = GetSelectionColours(window, flags)) {
      wxDCTextColourChanger foreground(dc, colours->text);
      // The native renderer reads the DC colour when its selection flag is clear.
      m_rendererNative.DrawItemText(window, dc, text, rect, align,
                                    flags & ~wxCONTROL_SELECTED, ellipsize);
    } else {
      m_rendererNative.DrawItemText(window, dc, text, rect, align, flags,
                                    ellipsize);
    }
  }

private:
  struct SelectionColours {
    wxColour background;
    wxColour text;
  };

  std::optional<SelectionColours> GetSelectionColours(wxWindow *window,
                                                      int flags) const {
    if (!(flags & wxCONTROL_SELECTED) || !IsTreeBookView(window) ||
        IsHighContrastEnabled()) {
      return std::nullopt;
    }
    if (const auto theme = ThemeManager::Get().ActiveTheme()) {
      return SelectionColours{theme->selectionBg, theme->selectionFg};
    }
    return std::nullopt;
  }

  bool IsTreeBookView(wxWindow *window) const {
    if (window == nullptr) {
      return false;
    }
    // The generic data view passes its client window for the row background
    // and the outer control for its label.
    auto *tree = dynamic_cast<wxDataViewTreeCtrl *>(window);
    if (tree == nullptr) {
      tree = dynamic_cast<wxDataViewTreeCtrl *>(window->GetParent());
      if (tree == nullptr || tree->GetMainWindow() != window) {
        return false;
      }
    }
    for (wxWindow *parent = tree->GetParent(); parent;
         parent = parent->GetParent()) {
      if (auto *book = dynamic_cast<TreeBook *>(parent)) {
        return book->m_pageTree == tree;
      }
    }
    return false;
  }

  wxColour GetUnfocusedFill(const SelectionColours &colours) const {
    // Move away from the label colour to retain contrast.
    return colours.background.ChangeLightness(
        colours.text.GetLuminance() < 0.5 ? 118 : 82);
  }

  bool IsHighContrastEnabled() const {
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    return ::SystemParametersInfoW(SPI_GETHIGHCONTRAST, contrast.cbSize,
                                   &contrast, 0) &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON);
  }
};

wxRendererNative *TreeBook::CreateSelectionRenderer() {
  return new SelectionRenderer;
}
#endif

TreeBook::TreeBook(wxWindow *parent, const UiPrefs &prefs)
    : TreeBookBase(parent) {
  AlignTreeTextLeft();
  ApplyGlassToTreePane();
  ApplyAppearance(prefs);
  dv::StylePageView(m_pageTree);
}

void TreeBook::AlignTreeTextLeft() {
  wxDataViewColumn *column = m_pageTree->GetColumn(0);
  if (column != nullptr && column->GetRenderer() != nullptr) {
    column->GetRenderer()->SetAlignment(wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL);
  }
}

void TreeBook::ApplyGlassToTreePane() {
#if 0
  SetGlassBackground(m_treePane);
#else
  m_pageTree->SetIndent(FromDIP(kTreeIndent));
  m_pageTree->Refresh();
#endif
}

wxWindow *TreeBook::GetWindow() { return this; }

wxWindow *TreeBook::GetPageParent() { return m_pages; }

bool TreeBook::AddPage(wxWindow *page, const wxString &title) {
  if (page == nullptr || FindPage(page) != wxNOT_FOUND) {
    return false;
  }
  if (page->GetParent() != m_pages && !page->Reparent(m_pages)) {
    return false;
  }
  wxEventBlocker blockBook(m_pages, wxEVT_BOOKCTRL_PAGE_CHANGING);
  blockBook.Block(wxEVT_BOOKCTRL_PAGE_CHANGED);
  if (!m_pages->AddPage(page, title, false)) {
    return false;
  }
  m_pageTree->AppendItem({}, title, wxWithImages::NO_IMAGE, new PageData(page));
  SyncTreeSelection();
  return true;
}

bool TreeBook::DeletePage(size_t index) {
  const wxDataViewItem item = GetItemAt(index);
  const int bookIndex = m_pages->FindPage(GetPageFromItem(item));
  if (bookIndex == wxNOT_FOUND) {
    return false;
  }
  const bool wasSelected = bookIndex == m_pages->GetSelection();
  wxEventBlocker blockTree(m_pageTree, wxEVT_DATAVIEW_SELECTION_CHANGED);
  const bool removed = DeleteBookPage(bookIndex, index);
  if (removed) {
    RemoveRow(item);
  }
  SyncTreeSelection();
  if (removed && wasSelected) {
    SendSelectionChanged(FindPage(GetCurrentPage()), wxNOT_FOUND);
  }
  return removed;
}

void TreeBook::SelectNeighbourBeforeRemoval(size_t index) {
  const size_t count = GetPageCount();
  if (count > 1) {
    const size_t neighbour = index + 1 < count ? index + 1 : index - 1;
    m_pages->ChangeSelection(m_pages->FindPage(GetPage(neighbour)));
  }
}

bool TreeBook::DeleteBookPage(int bookIndex, size_t treeIndex) {
  wxEventBlocker blockBook(m_pages, wxEVT_BOOKCTRL_PAGE_CHANGING);
  blockBook.Block(wxEVT_BOOKCTRL_PAGE_CHANGED);
  const bool wasSelected = bookIndex == m_pages->GetSelection();
  if (wasSelected) {
    SelectNeighbourBeforeRemoval(treeIndex);
  }
  const bool removed = m_pages->DeletePage(bookIndex);
  if (!removed && wasSelected) {
    m_pages->ChangeSelection(bookIndex);
  }
  return removed;
}

void TreeBook::RemoveRow(const wxDataViewItem &item) {
  const wxDataViewItem group = m_pageTree->GetItemParent(item);
  m_pageTree->DeleteItem(item);
  DeleteEmptyGroup(group);
}

bool TreeBook::DeleteAllPages() {
  wxEventBlocker blockTree(m_pageTree, wxEVT_DATAVIEW_SELECTION_CHANGED);
  wxEventBlocker blockBook(m_pages, wxEVT_BOOKCTRL_PAGE_CHANGING);
  blockBook.Block(wxEVT_BOOKCTRL_PAGE_CHANGED);
  m_pageTree->DeleteAllItems();
  return m_pages->DeleteAllPages();
}

size_t TreeBook::GetPageCount() const { return m_pages->GetPageCount(); }

wxDataViewItem TreeBook::GetItemAt(size_t index) const {
  for (int i = 0, count = m_pageTree->GetChildCount({}); i < count; ++i) {
    const wxDataViewItem item = m_pageTree->GetNthChild({}, i);
    if (m_pageTree->IsContainer(item)) {
      const size_t children = m_pageTree->GetChildCount(item);
      if (index < children) {
        return m_pageTree->GetNthChild(item, index);
      }
      index -= children;
    } else {
      if (index == 0) {
        return item;
      }
      --index;
    }
  }
  return {};
}

wxWindow *TreeBook::GetPageFromItem(const wxDataViewItem &item) const {
  if (!item.IsOk() || m_pageTree->IsContainer(item)) {
    return nullptr;
  }
  const auto *data =
      static_cast<const PageData *>(m_pageTree->GetItemData(item));
  return data ? data->page : nullptr;
}

wxWindow *TreeBook::GetPage(size_t index) const {
  return GetPageFromItem(GetItemAt(index));
}

wxDataViewItemArray TreeBook::GetPageItems() const {
  wxDataViewItemArray roots;
  m_pageTree->GetStore()->GetChildren({}, roots);
  wxDataViewItemArray pages;
  pages.reserve(GetPageCount());
  for (const auto &item : roots) {
    if (m_pageTree->IsContainer(item)) {
      wxDataViewItemArray children;
      m_pageTree->GetStore()->GetChildren(item, children);
      for (const auto &child : children) {
        pages.push_back(child);
      }
    } else {
      pages.push_back(item);
    }
  }
  return pages;
}

std::vector<wxWindow *> TreeBook::GetPageWindows() const {
  std::vector<wxWindow *> pages;
  pages.reserve(GetPageCount());
  for (const auto &item : GetPageItems()) {
    pages.push_back(GetPageFromItem(item));
  }
  return pages;
}

wxWindow *TreeBook::GetCurrentPage() const { return m_pages->GetCurrentPage(); }

int TreeBook::FindPage(const wxWindow *page) const {
  if (page == nullptr) {
    return wxNOT_FOUND;
  }
  int index = 0;
  for (const auto &item : GetPageItems()) {
    if (GetPageFromItem(item) == page) {
      return index;
    }
    ++index;
  }
  return wxNOT_FOUND;
}

int TreeBook::ChangeSelection(size_t page) {
  wxWindowUpdateLocker locker{this};
  const int previous = FindPage(GetCurrentPage());
  const int index = m_pages->FindPage(GetPage(page));
  if (index != wxNOT_FOUND) {
    m_pages->ChangeSelection(index);
    if (static_cast<int>(page) != previous) {
      ExpandParent(GetItemAt(page));
    }
    SyncTreeSelection();
  }
  return previous;
}

void TreeBook::SyncTreeSelection() {
  wxEventBlocker blockTree(m_pageTree, wxEVT_DATAVIEW_SELECTION_CHANGED);
  const int index = FindPage(GetCurrentPage());
  if (index == wxNOT_FOUND) {
    m_pageTree->UnselectAll();
    return;
  }
  const wxDataViewItem item = GetItemAt(index);
  const wxDataViewItem parent = m_pageTree->GetItemParent(item);
  if (parent.IsOk() && !m_pageTree->IsExpanded(parent)) {
    return; // The active page is inside a collapsed group: leave it hidden.
  }
  if (m_pageTree->GetSelection() != item) {
    m_pageTree->Select(item);
  }
}

void TreeBook::ExpandParent(const wxDataViewItem &item) {
  const wxDataViewItem parent = m_pageTree->GetItemParent(item);
  if (parent.IsOk() && !m_pageTree->IsExpanded(parent)) {
    m_pageTree->Expand(parent);
  }
}

wxDataViewItem TreeBook::GetNextSibling(const wxDataViewItem &item) const {
  const wxDataViewItem parent = m_pageTree->GetItemParent(item);
  const int count = m_pageTree->GetChildCount(parent);
  for (int index = 0; index + 1 < count; ++index) {
    if (m_pageTree->GetNthChild(parent, index) == item) {
      return m_pageTree->GetNthChild(parent, index + 1);
    }
  }
  return {};
}

void TreeBook::MoveRow(const wxDataViewItem &item, const wxDataViewItem &parent,
                       const wxDataViewItem &before) {
  auto *data = new PageData(GetPageFromItem(item));
  const wxDataViewIconText row = GetRow(item);
  const auto added = before.IsOk()
                         ? m_pageTree->InsertItem(parent, before, row.GetText(),
                                                  wxWithImages::NO_IMAGE, data)
                         : m_pageTree->AppendItem(parent, row.GetText(),
                                                  wxWithImages::NO_IMAGE, data);
  m_pageTree->SetItemIcon(added, row.GetBitmapBundle());
  m_pageTree->DeleteItem(item);
}

wxDataViewIconText TreeBook::GetRow(const wxDataViewItem &item) const {
  wxVariant value;
  m_pageTree->GetStore()->GetValue(value, item, 0);
  wxDataViewIconText row;
  row << value;
  return row;
}

void TreeBook::DeleteEmptyGroup(const wxDataViewItem &group) {
  if (group.IsOk() && m_pageTree->GetChildCount(group) == 0) {
    m_pageTree->DeleteItem(group);
  }
}

void TreeBook::MovePage(size_t index, size_t position) {
  const wxDataViewItem item = GetItemAt(index);
  const wxDataViewItem target = GetItemAt(position);
  if (!item.IsOk() || !target.IsOk() || index == position) {
    return;
  }
  wxEventBlocker blockTree(m_pageTree, wxEVT_DATAVIEW_SELECTION_CHANGED);
  const wxDataViewItem oldParent = m_pageTree->GetItemParent(item);
  const wxDataViewItem before =
      index < position ? GetNextSibling(target) : target;
  MoveRow(item, m_pageTree->GetItemParent(target), before);
  DeleteEmptyGroup(oldParent);
  SyncTreeSelection();
}

wxString TreeBook::GetPageText(size_t index) const {
  const wxDataViewItem item = GetItemAt(index);
  return item.IsOk() ? m_pageTree->GetItemText(item) : wxString{};
}

bool TreeBook::SetPageText(size_t index, const wxString &text) {
  const wxDataViewItem item = GetItemAt(index);
  if (!item.IsOk()) {
    return false;
  }
  m_pageTree->SetItemText(item, text);
  return true;
}

wxBitmap TreeBook::GetPageBitmap(size_t index) const {
  const wxDataViewItem item = GetItemAt(index);
  return item.IsOk() ? GetRow(item).GetBitmapBundle().GetBitmapFor(this)
                     : wxBitmap{};
}

bool TreeBook::SetPageBitmap(size_t index, const wxBitmapBundle &bitmap) {
  const wxDataViewItem item = GetItemAt(index);
  if (!item.IsOk()) {
    return false;
  }
  m_pageTree->SetItemIcon(item, bitmap);
  return true;
}

int TreeBook::AddPageToNewGroup(size_t page, const wxString &name) {
  const wxDataViewItem item = GetItemAt(page);
  if (!item.IsOk()) {
    return wxNOT_FOUND;
  }
  const wxDataViewItem parent = m_pageTree->GetItemParent(item);
  const int id = m_nextGroupId++;
  const int noImage = wxWithImages::NO_IMAGE;
  const size_t colour = GetLeastUsedGroupColour();
  const wxDataViewItem group =
      m_pageTree->InsertContainer({}, parent.IsOk() ? parent : item, name,
                                  noImage, noImage, new GroupData(id, colour));
  m_pageTree->SetItemIcon(group, CreateGroupIcon(colour));
  AddPageToGroup(page, id);
  m_pageTree->Expand(group);
  return id;
}

bool TreeBook::AddPageToGroup(size_t page, int id) {
  const wxDataViewItem item = GetItemAt(page);
  const wxDataViewItem group = GetGroupItem(id);
  if (!item.IsOk() || !group.IsOk()) {
    return false;
  }
  const wxDataViewItem parent = m_pageTree->GetItemParent(item);
  if (parent != group) {
    wxEventBlocker blockTree(m_pageTree, wxEVT_DATAVIEW_SELECTION_CHANGED);
    const bool isCurrent = GetPageFromItem(item) == GetCurrentPage();
    MoveRow(item, group);
    DeleteEmptyGroup(parent);
    if (isCurrent) {
      m_pageTree->Expand(group);
    }
    SyncTreeSelection();
  }
  return true;
}

void TreeBook::Ungroup(int id) {
  const wxDataViewItem group = GetGroupItem(id);
  if (!group.IsOk()) {
    return;
  }
  wxEventBlocker blockTree(m_pageTree, wxEVT_DATAVIEW_SELECTION_CHANGED);
  while (m_pageTree->GetChildCount(group) != 0) {
    MoveRow(m_pageTree->GetNthChild(group, 0), {}, group);
  }
  m_pageTree->DeleteItem(group);
  SyncTreeSelection();
}

int TreeBook::GetGroupId(const wxDataViewItem &item) const {
  if (!item.IsOk() || !m_pageTree->IsContainer(item)) {
    return wxNOT_FOUND;
  }
  return static_cast<const GroupData *>(m_pageTree->GetItemData(item))->id;
}

size_t TreeBook::GetGroupColour(const wxDataViewItem &item) const {
  return static_cast<const GroupData *>(m_pageTree->GetItemData(item))->colour;
}

// The first colour that the fewest groups use: no colour repeats until every
// colour is taken.
size_t TreeBook::GetLeastUsedGroupColour() const {
  std::vector<int> uses(std::size(kGroupColours), 0);
  for (const int id : GetGroups()) {
    ++uses[GetGroupColour(GetGroupItem(id))];
  }
  return std::min_element(uses.begin(), uses.end()) - uses.begin();
}

wxBitmapBundle TreeBook::CreateGroupIcon(size_t colour) const {
  const int sizeDip =
      std::max(1, m_pageTree->ToDIP(m_pageTree->GetCharHeight()));
  constexpr char folderSvg[] =
      R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">
        <path d="M13.5 13.5H2.5a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1H6l2 2.5h5.5a1 1 0 0 1 1 1v6a1 1 0 0 1-1 1Z"
              fill="none" stroke="%s" stroke-width="1.75" stroke-linejoin="round"/>
      </svg>)";
  const wxString svg = wxString::Format(folderSvg, kGroupColours[colour]);
  return wxBitmapBundle::FromSVG(svg.utf8_str().data(),
                                 wxSize(sizeDip, sizeDip));
}

wxDataViewItem TreeBook::GetGroupItem(int id) const {
  if (id != wxNOT_FOUND) {
    for (int index = 0, count = m_pageTree->GetChildCount({}); index < count;
         ++index) {
      const wxDataViewItem item = m_pageTree->GetNthChild({}, index);
      if (GetGroupId(item) == id) {
        return item;
      }
    }
  }
  return {};
}

std::vector<int> TreeBook::GetGroups() const {
  std::vector<int> ids;
  for (int index = 0, count = m_pageTree->GetChildCount({}); index < count;
       ++index) {
    const int id = GetGroupId(m_pageTree->GetNthChild({}, index));
    if (id != wxNOT_FOUND) {
      ids.push_back(id);
    }
  }
  return ids;
}

wxString TreeBook::GetGroupName(int id) const {
  const wxDataViewItem group = GetGroupItem(id);
  return group.IsOk() ? m_pageTree->GetItemText(group) : wxString{};
}

void TreeBook::SetGroupName(int id, const wxString &name) {
  const wxDataViewItem group = GetGroupItem(id);
  if (group.IsOk()) {
    m_pageTree->SetItemText(group, name);
  }
}

bool TreeBook::IsGroupCollapsed(int id) const {
  const wxDataViewItem group = GetGroupItem(id);
  return group.IsOk() && !m_pageTree->IsExpanded(group);
}

wxDataViewItem TreeBook::GetSelectedGroup() const {
  const int page = FindPage(GetCurrentPage());
  return page == wxNOT_FOUND ? wxDataViewItem{}
                             : m_pageTree->GetItemParent(GetItemAt(page));
}

bool TreeBook::IsSelectedInGroup(int id) const {
  return id != wxNOT_FOUND && GetGroupId(GetSelectedGroup()) == id;
}

bool TreeBook::SetGroupCollapsed(int id, bool collapsed) {
  const wxDataViewItem group = GetGroupItem(id);
  if (!group.IsOk() || collapsed == !m_pageTree->IsExpanded(group)) {
    return false;
  }
  if (collapsed) {
    m_pageTree->Collapse(group);
  } else {
    m_pageTree->Expand(group);
  }
  return collapsed == !m_pageTree->IsExpanded(group);
}

void TreeBook::OnGroupCollapsing(wxDataViewEvent &event) { event.Skip(); }

void TreeBook::OnTreeSelection(wxDataViewEvent &event) {
  SelectPageFromItem(event.GetItem());
}

void TreeBook::SendPageClickedWhenReleased() {
  // The native control handles the click until the mouse is released, and takes
  // the focus on its way: wait for the release.
  if (wxGetMouseState().LeftIsDown()) {
    CallAfter(&TreeBook::SendPageClickedWhenReleased);
    return;
  }
  wxCommandEvent clicked(wxEVT_BOOK_PAGE_CLICKED, GetId());
  clicked.SetEventObject(this);
  ProcessWindowEvent(clicked);
}

bool TreeBook::SelectPageFromItem(const wxDataViewItem &item) {
  // Group rows stay selectable so keyboard navigation can pass through them.
  const int index = FindPage(GetPageFromItem(item));
  if (index == wxNOT_FOUND) {
    return false;
  }
  SendSelectionChanged(index, ChangeSelection(index));
  return true;
}

void TreeBook::SendSelectionChanged(int selection, int previous) {
  if (selection == wxNOT_FOUND || selection == previous) {
    return;
  }
  wxBookCtrlEvent changed(wxEVT_BOOKCTRL_PAGE_CHANGED, GetId(), selection,
                          previous);
  changed.SetEventObject(this);
  ProcessWindowEvent(changed);
}

void TreeBook::OnTreeContextMenu(wxDataViewEvent &event) {
  // Select the row first: the rows do not show which one has the menu. The
  // menu opens where the click was, not where the pointer is by then.
  const wxPoint position = GetMenuScreenPosition(event);
  wxWindow *page = GetPageFromItem(event.GetItem());
  if (page != nullptr) {
    SelectPageFromItem(event.GetItem());
    CallAfter(&TreeBook::SendTabContextMenu, page, position);
    return;
  }
  SelectGroupRow(event.GetItem());
  CallAfter(&TreeBook::SendContextMenu, static_cast<int>(wxNOT_FOUND),
            position);
}

void TreeBook::SelectGroupRow(const wxDataViewItem &item) {
  if (item.IsOk() && m_pageTree->IsContainer(item)) {
    wxEventBlocker blockTree(m_pageTree, wxEVT_DATAVIEW_SELECTION_CHANGED);
    m_pageTree->Select(item);
  }
}

wxPoint TreeBook::GetMenuScreenPosition(const wxDataViewEvent &event) const {
  // The click, when the port gives it (GTK); the macOS port does not: the
  // pointer is where the click was, as the menu event is sent at once.
  const wxPoint click = event.GetPosition();
  return click == wxDefaultPosition ? wxGetMousePosition()
                                    : m_pageTree->ClientToScreen(click);
}

void TreeBook::SendTabContextMenu(wxWindow *page, const wxPoint &position) {
  if (const int index = FindPage(page); index != wxNOT_FOUND) {
    SendContextMenu(index, position);
  }
}

void TreeBook::SendContextMenu(int index, const wxPoint &position) {
  BookContextMenuEvent menu(index == wxNOT_FOUND ? wxEVT_BOOK_BAR_CONTEXT_MENU
                                                 : wxEVT_BOOK_TAB_CONTEXT_MENU,
                            GetId(), position);
  menu.SetInt(index);
  menu.SetEventObject(this);
  menu.StopPropagation();
  ProcessWindowEvent(menu);
}

bool TreeBook::SupportsTabPosition(wxDirection position) const {
  return position == wxLEFT;
}

void TreeBook::ApplyTabPosition(const UiPrefs &prefs) {
  // The tree is always on the left: only its width is applied.
  m_pageSplitter->SetSashPosition(prefs.treeBookSashPosition);
}

void TreeBook::OnSashChanged(wxSplitterEvent &event) {
  event.Skip();
  const int sash = event.GetSashPosition();
  if (sash < m_pageSplitter->GetMinimumPaneSize()) {
    return; // A layout side effect (a tiny window), not a position the user
            // chose.
  }
  wxCommandEvent changed(wxEVT_BOOK_TREE_SASH_CHANGED, GetId());
  changed.SetEventObject(this);
  changed.SetInt(sash);
  ProcessWindowEvent(changed);
}

void TreeBook::SendSizeEvent() { TreeBookBase::SendSizeEvent(); }

void TreeBook::ApplyAppearance(const UiPrefs &prefs) {
  ApplyTabPosition(prefs);
#ifdef __WXMSW__
  m_pageTree->GetMainWindow()->Refresh();
#endif
}
