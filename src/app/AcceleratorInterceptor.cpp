#include "app/AcceleratorInterceptor.h"
#include "app/MainFrame.h"
#include "app/ReviewBuddyMenu.hpp"
#include "wx/accel.h"
#include "wx/xrc/xmlres.h"
#include <memory>

AcceleratorInterceptor::AcceleratorInterceptor(wxWindow *win) : m_ctrl{win} {
  AddFileMenuIds();
  AddSearchMenuIds();
  AddViewAndEditMenuIds();
#if defined(__WXMSW__) || defined(__WXGTK__)
  // On Windows / GTK, we need another hook for wxEVT_CHAR_HOOK so we can
  // handle keyboard shortcuts. On macOS they are all menu accelerators.
  m_ctrl->Bind(wxEVT_CHAR_HOOK, &AcceleratorInterceptor::OnCharHook, this);
#endif
}

AcceleratorInterceptor::~AcceleratorInterceptor() {}

void AcceleratorInterceptor::AddFileMenuIds() {
  m_menuIds.insert(m_menuIds.end(),
                   {XRCID("new-file"), XRCID("start-agent"),
                    XRCID("start-terminal"), XRCID("session-terminal"),
                    wxID_REFRESH, XRCID("refresh-all-sessions"),
                    XRCID("broadcast-prompt"), XRCID("rename-selection"),
                    XRCID("archived-sessions")});
}

void AcceleratorInterceptor::AddSearchMenuIds() {
  m_menuIds.insert(m_menuIds.end(),
                   {wxID_FORWARD, wxID_BACKWARD, XRCID("goto-anything"),
                    wxID_FIND, XRCID("find-next"), XRCID("find-previous"),
                    XRCID("find-in-files"), XRCID("goto-line"),
                    XRCID("find-replace"), XRCID("document-outline"),
                    XRCID("open-resource")});
}

void AcceleratorInterceptor::AddViewAndEditMenuIds() {
  // The bookmarks come before "rename-selection": F2 renames a session only
  // where there is no file, and these items are enabled only for a file.
  m_menuIds.insert(m_menuIds.end(),
                   {XRCID("show-sidebar"), XRCID("show-output-view"),
                    XRCID(ReviewBuddyMenu::kStartId),
                    XRCID("edit-bookmark-toggle"), XRCID("edit-bookmark-next"),
                    XRCID("edit-bookmark-previous"),
                    XRCID("edit-bookmark-clear")});
}

int AcceleratorInterceptor::GetModifiersFrom(int accelFlags) const {
  int modifiers = wxMOD_NONE;
  if ((accelFlags & wxACCEL_ALT) != 0) {
    modifiers |= wxMOD_ALT;
  }
  if ((accelFlags & wxACCEL_SHIFT) != 0) {
    modifiers |= wxMOD_SHIFT;
  }
  if ((accelFlags & wxACCEL_CTRL) != 0) {
    modifiers |= wxMOD_CONTROL;
  }
  if ((accelFlags & wxACCEL_RAW_CTRL) != 0) {
    modifiers |= wxMOD_RAW_CONTROL;
  }
  return modifiers;
}

bool AcceleratorInterceptor::IsKeyOfMenuItem(const wxMenuItem &item,
                                             const wxKeyEvent &keyEvent) const {
  const std::unique_ptr<wxAcceleratorEntry> accel{item.GetAccel()};
  if (accel == nullptr) {
    return false;
  }
  // A letter is matched by its character, the other keys by their code.
  const int key = accel->GetKeyCode();
  const bool sameKey = keyEvent.GetKeyCode() == key ||
                       static_cast<int>(keyEvent.GetUnicodeKey()) == key;
  return sameKey &&
         keyEvent.GetModifiers() == GetModifiersFrom(accel->GetFlags());
}

bool AcceleratorInterceptor::IsMenuItemEnabled(const wxMenuItem &item) const {
  // The state of an item is updated when its menu opens: ask now.
  MainFrame *frame = GetMainFrame();
  wxUpdateUIEvent updateEvent{item.GetId()};
  updateEvent.SetEventObject(frame);
  frame->GetEventHandler()->ProcessEvent(updateEvent);
  return updateEvent.GetSetEnabled() ? updateEvent.GetEnabled()
                                     : item.IsEnabled();
}

int AcceleratorInterceptor::FindMenuIdFrom(const wxKeyEvent &keyEvent) const {
  const wxMenuBar *menuBar = GetMainFrame()->GetMenuBar();
  if (menuBar == nullptr) {
    return wxID_NONE;
  }
  for (const int id : m_menuIds) {
    // An item of a menu that is not in the bar now (Edit, Review Buddy) is not
    // found.
    const wxMenuItem *item = menuBar->FindItem(id);
    if (item != nullptr && IsKeyOfMenuItem(*item, keyEvent) &&
        IsMenuItemEnabled(*item)) {
      return id;
    }
  }
  return wxID_NONE;
}

void AcceleratorInterceptor::OnCharHook(wxKeyEvent &keyEvent) {
  const int id = FindMenuIdFrom(keyEvent);
  if (id == wxID_NONE) {
    keyEvent.Skip();
    return;
  }
  wxCommandEvent menuEvent{wxEVT_MENU, id};
  GetMainFrame()->GetEventHandler()->AddPendingEvent(menuEvent);
}
