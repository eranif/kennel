#pragma once

#include "core/IBook.h"

class GlyphBook;
class GlyphBookEvent;
class wxColour;

// Adapts the app's main book. The parent window owns the underlying control.
class GlyphBookAdapter final : public IBook {
public:
  GlyphBookAdapter(wxWindow *parent, bool transparentTabBar);
  ~GlyphBookAdapter() override;

  wxWindow *GetWindow() const override;
  bool AddPage(wxWindow *page, const wxString &title) override;
  bool DeletePage(size_t page) override;
  bool DeleteAllPages() override;
  size_t GetPageCount() const override;
  wxWindow *GetPage(size_t page) const override;
  wxWindow *GetCurrentPage() const override;
  int FindPage(const wxWindow *page) const override;
  int ChangeSelection(size_t page) override;
  void MovePage(size_t page, size_t position) override;
  wxString GetPageText(size_t page) const override;
  bool SetPageText(size_t page, const wxString &text) override;
  bool SetPageToolTip(size_t page, const wxString &text) override;
  wxBitmap GetPageBitmap(size_t page) const override;
  bool SetPageBitmap(size_t page, const wxBitmapBundle &bitmap) override;
  int AddPageToNewGroup(size_t page, const wxString &name) override;
  bool AddPageToGroup(size_t page, int group) override;
  void Ungroup(int group) override;
  std::vector<int> GetGroups() const override;
  wxString GetGroupName(int group) const override;
  void SetGroupName(int group, const wxString &name) override;
  bool AreGroupsShown() const override;
  bool IsGroupCollapsed(int group) const override;
  bool IsSelectedInGroup(int group) const override;
  bool SetGroupCollapsed(int group, bool collapsed) override;
  void SetTabPosition(wxDirection position) override;
  void SendSizeEvent() override;
  void SetTabHeight(TabHeight height) override;
  void ApplyAppearance(const UiPrefs &prefs) override;

private:
  void BindEvents();
  void OnPageClose(GlyphBookEvent &event);
  void OnTabContextMenu(GlyphBookEvent &event);
  void OnBarContextMenu(GlyphBookEvent &event);
  wxColour GetFreeGroupColour() const;
  void SetCloseButtons(bool show);

  GlyphBook *m_book;
};
