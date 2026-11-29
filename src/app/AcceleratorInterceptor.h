#pragma once

#include <vector>
#include <wx/event.h>
#include <wx/menu.h>
#include <wx/window.h>

// Gives a window the keys of some items of the menu bar: the window (a
// terminal, an editor) would get these keys before the menu does. The key of
// an item is read from the menu bar, so it is defined in one place only, and an
// item is used only while its wxEVT_UPDATE_UI says it is enabled.
class AcceleratorInterceptor {
public:
  AcceleratorInterceptor(wxWindow *ctrl);
  ~AcceleratorInterceptor();

protected:
  void OnCharHook(wxKeyEvent &keyEvent);

private:
  // The ids of the menu items (XRCID) whose keys are handled here.
  void AddFileMenuIds();
  void AddSearchMenuIds();
  void AddViewAndEditMenuIds();
  // The first of the items that has this key and is enabled; wxID_NONE if
  // there is none.
  int FindMenuIdFrom(const wxKeyEvent &keyEvent) const;
  // Whether the key of the item (its text after the tab) is the key pressed.
  bool IsKeyOfMenuItem(const wxMenuItem &item,
                       const wxKeyEvent &keyEvent) const;
  // The wxMOD_* of a wxACCEL_* combination.
  int GetModifiersFrom(int accelFlags) const;
  // What the wxEVT_UPDATE_UI handler of the item says; an item without one
  // keeps its own state.
  bool IsMenuItemEnabled(const wxMenuItem &item) const;

  wxWindow *m_ctrl{nullptr};
  std::vector<int> m_menuIds;
};
