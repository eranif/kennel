#include "app/EditMenu.hpp"

#include "app/Editor.h"
#include "app/FilePage.hpp"
#include "core/AppManager.h"
#include "core/EventNotifier.hpp"
#include "core/Globals.hpp"
#include "core/IManager.h"
#include "core/Logger.h"

#include <utility>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/xrc/xmlres.h>

namespace {
// The items of the options that are on or off, and the option of the
// preferences that each one sets.
const std::pair<const char *, bool UiPrefs::*> kOptions[] = {
    {"edit-wrap-lines", &UiPrefs::wrapLines},
    {"edit-line-numbers", &UiPrefs::showLineNumbers},
    {"edit-highlight-word", &UiPrefs::highlightWord},
    {"edit-highlight-braces", &UiPrefs::highlightBraces},
    {"edit-highlight-indent", &UiPrefs::highlightIndentLines},
    {"edit-indent-whitespace", &UiPrefs::showIndentWhitespace},
};
} // namespace

EditMenu::EditMenu(wxFrame *frame) : m_frame{frame} {}

EditMenu::~EditMenu() {
  // Not in the bar: nobody else owns it.
  if (!m_inBar) {
    wxDELETE(m_menu);
  }
}

void EditMenu::AddTo(wxMenuBar *menuBar) {
  m_menuBar = menuBar;
  m_position = menuBar->GetMenuCount();
  m_menu = new wxMenu();
  AppendFileItems(m_menu);
  m_menu->AppendSeparator();
  AppendEditItems(m_menu);
  m_menu->AppendSeparator();
  AppendBookmarksMenu(m_menu);
  m_menu->AppendSeparator();
  AppendIndentMenu(m_menu);
  m_menu->AppendSeparator();
  AppendOptionItems(m_menu);

  // No file is showing yet: the menu stays out of the bar until one is.
  m_frame->Bind(wxEVT_IDLE, &EditMenu::OnIdle, this);
}

void EditMenu::AppendFileItems(wxMenu *menu) {
  menu->Append(XRCID("edit-close-editor"), _("Close Editor\tCtrl+W"),
               _("Close the file that is showing"));
  menu->AppendSeparator();
  menu->Append(XRCID("edit-reload-file"), _("Reload File\tCtrl+R"),
               _("Load the file that is showing again"));
  BindActions({"edit-close-editor", "edit-reload-file"});
}

void EditMenu::AppendEditItems(wxMenu *menu) {
  menu->Append(XRCID("edit-undo"), _("Undo\tCtrl+Z"));
  menu->Append(XRCID("edit-redo"), _("Redo\tCtrl+Y"));
  menu->AppendSeparator();
  menu->Append(XRCID("edit-copy"), _("Copy\tCtrl+C"));
  menu->Append(XRCID("edit-paste"), _("Paste\tCtrl+V"));
  menu->Append(XRCID("edit-select-all"), _("Select All\tCtrl+A"));
  menu->Append(XRCID("edit-delete-line"), _("Delete Line\tCtrl+L"));
  menu->Append(XRCID("edit-duplicate-line"), _("Duplicate Line\tCtrl+D"));
  BindActions({"edit-undo", "edit-redo", "edit-copy", "edit-paste",
               "edit-select-all", "edit-delete-line", "edit-duplicate-line"});
}

void EditMenu::AppendBookmarksMenu(wxMenu *menu) {
  auto *bookmarks = new wxMenu();
  bookmarks->Append(XRCID("edit-bookmark-toggle"),
                    _("Toggle Bookmark\tCtrl+F2"));
  bookmarks->Append(XRCID("edit-bookmark-next"), _("Next Bookmark\tF2"));
  bookmarks->Append(XRCID("edit-bookmark-previous"),
                    _("Previous Bookmark\tShift+F2"));
  bookmarks->Append(XRCID("edit-bookmark-clear"),
                    _("Clear All\tCtrl+Shift+F2"));
  menu->AppendSubMenu(bookmarks, _("Bookmarks"));
  BindActions({"edit-bookmark-toggle", "edit-bookmark-next",
               "edit-bookmark-previous", "edit-bookmark-clear"});
}

void EditMenu::BindActions(std::initializer_list<const char *> names) {
  for (const char *name : names) {
    m_frame->Bind(wxEVT_MENU, &EditMenu::OnAction, this, XRCID(name));
    m_frame->Bind(wxEVT_UPDATE_UI, &EditMenu::OnActionUI, this, XRCID(name));
  }
}

void EditMenu::AppendOptionItems(wxMenu *menu) {
  menu->AppendCheckItem(XRCID("edit-wrap-lines"), _("Wrap Lines"));
  menu->AppendCheckItem(XRCID("edit-line-numbers"), _("Show Line Numbers"));
  menu->AppendCheckItem(XRCID("edit-highlight-word"), _("Highlight Word"));
  menu->AppendCheckItem(XRCID("edit-highlight-braces"), _("Highlight Braces"));
  menu->AppendCheckItem(XRCID("edit-highlight-indent"),
                        _("Highlight Indent Lines"));
  menu->AppendCheckItem(XRCID("edit-indent-whitespace"),
                        _("Show Indentation Whitespace"));
  for (const auto &option : kOptions) {
    m_frame->Bind(wxEVT_MENU, &EditMenu::OnOption, this, XRCID(option.first));
    m_frame->Bind(wxEVT_UPDATE_UI, &EditMenu::OnOptionUI, this,
                  XRCID(option.first));
  }
}

void EditMenu::AppendIndentMenu(wxMenu *menu) {
  auto *indent = new wxMenu();
  // Check items: no size is checked while the language chooses it.
  indent->AppendCheckItem(XRCID("edit-indent-tab"), _("Tab"));
  indent->AppendCheckItem(XRCID("edit-indent-spaces"), _("Spaces"));
  indent->AppendSeparator();
  indent->AppendCheckItem(XRCID("edit-indent-size-2"), _("2 Columns"));
  indent->AppendCheckItem(XRCID("edit-indent-size-4"), _("4 Columns"));
  indent->AppendCheckItem(XRCID("edit-indent-size-8"), _("8 Columns"));
  menu->AppendSubMenu(indent, _("Default Indentation"));
  BindIndentItems();
  menu->Append(XRCID("edit-convert"), _("Editor Converter..."),
               _("Convert the line endings and the indentation"));
  BindActions({"edit-convert"});
}

void EditMenu::BindIndentItems() {
  for (const char *name : {"edit-indent-tab", "edit-indent-spaces"}) {
    m_frame->Bind(wxEVT_MENU, &EditMenu::OnIndent, this, XRCID(name));
    m_frame->Bind(wxEVT_UPDATE_UI, &EditMenu::OnIndentUI, this, XRCID(name));
  }
  for (const int size : {2, 4, 8}) {
    const int id = XRCID(wxString::Format("edit-indent-size-%d", size));
    m_frame->Bind(wxEVT_MENU, &EditMenu::OnIndentSize, this, id);
    m_frame->Bind(wxEVT_UPDATE_UI, &EditMenu::OnIndentSizeUI, this, id);
  }
}

void EditMenu::OnIdle(wxIdleEvent &event) {
  event.Skip();
  const bool wanted = IsWanted();
  if (wanted == m_inBar) {
    return;
  }
  if (wanted) {
    m_menuBar->Insert(m_position, m_menu, _("&Edit"));
  } else {
    m_menuBar->Remove(m_position);
  }
  m_inBar = wanted;
}

bool EditMenu::IsWanted() const {
  const IManager *manager = GetKennelManager();
  if (manager == nullptr || manager->GetActiveEditor() == nullptr) {
    return false;
  }
  // No window of the application has the focus (another one is active): where
  // it was is not known, so the bar stays as it is.
  if (wxWindow::FindFocus() == nullptr) {
    return m_inBar;
  }
  return !manager->IsTerminalPaneFocused();
}

IEditor *EditMenu::GetActiveEditor() const {
  IManager *manager = GetKennelManager();
  return manager ? manager->GetActiveEditor() : nullptr;
}

std::optional<EditMenu::Action> EditMenu::FindActionFromId(int id) {
  if (id == XRCID("edit-close-editor")) {
    return Action::kClose;
  }
  if (id == XRCID("edit-reload-file")) {
    return Action::kReload;
  }
  if (id == XRCID("edit-undo")) {
    return Action::kUndo;
  }
  if (id == XRCID("edit-redo")) {
    return Action::kRedo;
  }
  if (id == XRCID("edit-copy")) {
    return Action::kCopy;
  }
  if (id == XRCID("edit-paste")) {
    return Action::kPaste;
  }
  if (id == XRCID("edit-select-all")) {
    return Action::kSelectAll;
  }
  if (id == XRCID("edit-delete-line")) {
    return Action::kDeleteLine;
  }
  if (id == XRCID("edit-duplicate-line")) {
    return Action::kDuplicateLine;
  }
  if (id == XRCID("edit-bookmark-toggle")) {
    return Action::kToggleBookmark;
  }
  if (id == XRCID("edit-bookmark-next")) {
    return Action::kNextBookmark;
  }
  if (id == XRCID("edit-bookmark-previous")) {
    return Action::kPreviousBookmark;
  }
  if (id == XRCID("edit-bookmark-clear")) {
    return Action::kClearBookmarks;
  }
  if (id == XRCID("edit-convert")) {
    return Action::kConvert;
  }
  return std::nullopt;
}

bool EditMenu::CanDo(Action action) const {
  const IEditor *editor = GetActiveEditor();
  if (editor == nullptr) {
    return false;
  }
  if (action == Action::kReload || action == Action::kClose) {
    return true;
  }
  if (action == Action::kConvert) {
    return editor->CanConvert();
  }
  // The rest only while the editor has the focus: the text boxes of the page
  // (the search bar) keep Ctrl+C, Ctrl+V...
  if (!editor->EditorHasFocus()) {
    return false;
  }
  switch (action) {
  case Action::kUndo:
    return editor->CanUndo();
  case Action::kRedo:
    return editor->CanRedo();
  case Action::kNextBookmark:
  case Action::kPreviousBookmark:
  case Action::kClearBookmarks:
    return editor->HasBookmarks();
  default:
    return true;
  }
}

void EditMenu::Do(Action action) {
  IEditor *editor = GetActiveEditor();
  if (editor == nullptr) {
    return;
  }
  switch (action) {
  case Action::kClose:
    // After this event: the page is destroyed, and it may ask a question.
    GetKennelManager()->ScheduleEditorClose(editor->GetEditorUID());
    break;
  case Action::kReload:
    editor->Reload();
    break;
  case Action::kUndo:
    editor->Undo();
    break;
  case Action::kRedo:
    editor->Redo();
    break;
  case Action::kCopy:
    editor->Copy();
    break;
  case Action::kPaste:
    editor->Paste();
    break;
  case Action::kSelectAll:
    editor->SelectAll();
    break;
  case Action::kDeleteLine:
    editor->DeleteLine();
    break;
  case Action::kDuplicateLine:
    editor->DuplicateLine();
    break;
  case Action::kToggleBookmark:
    editor->ToggleBookmark();
    break;
  case Action::kNextBookmark:
    editor->GotoBookmark(/*forward=*/true);
    break;
  case Action::kPreviousBookmark:
    editor->GotoBookmark(/*forward=*/false);
    break;
  case Action::kClearBookmarks:
    editor->ClearBookmarks();
    break;
  case Action::kConvert:
    editor->ShowConverter();
    break;
  }
}

void EditMenu::OnAction(wxCommandEvent &event) {
  if (auto action = FindActionFromId(event.GetId())) {
    Do(*action);
  }
}

void EditMenu::OnActionUI(wxUpdateUIEvent &event) {
  const auto action = FindActionFromId(event.GetId());
  event.Enable(action.has_value() && CanDo(*action));
}

void EditMenu::OnOption(wxCommandEvent &event) {
  bool *option = FindOptionFromId(event.GetId());
  if (option == nullptr) {
    return;
  }
  *option = !*option;
  // The file pages follow; for Wrap Lines, the tool of their toolbar too.
  const bool wrap = event.GetId() == XRCID("edit-wrap-lines");
  EventNotifier::Get()->AddPendingEvent(wxCommandEvent(
      wrap ? wxEVT_WRAP_LINES_CHANGED : wxEVT_EDITOR_OPTIONS_CHANGED));
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not save the editor option: " << st.message();
  }
}

void EditMenu::OnOptionUI(wxUpdateUIEvent &event) {
  const bool *option = FindOptionFromId(event.GetId());
  event.Check(option != nullptr && *option);
}

bool *EditMenu::FindOptionFromId(int id) const {
  UiPrefs &prefs = AppManager::Get().GetPrefs();
  for (const auto &[name, member] : kOptions) {
    if (id == XRCID(name)) {
      return &(prefs.*member);
    }
  }
  return nullptr;
}

void EditMenu::OnIndent(wxCommandEvent &event) {
  AppManager::Get().GetPrefs().indentWithTabs =
      event.GetId() == XRCID("edit-indent-tab");
  EventNotifier::Get()->AddPendingEvent(
      wxCommandEvent(wxEVT_EDITOR_OPTIONS_CHANGED));
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not save the indentation: " << st.message();
  }
}

void EditMenu::OnIndentUI(wxUpdateUIEvent &event) {
  // The default; a Makefile has tabs, and the choice is not for it.
  const IEditor *editor = GetActiveEditor();
  const bool fixed = editor != nullptr && editor->IsIndentFixed();
  event.Enable(!fixed);
  const bool tabs = fixed || AppManager::Get().GetPrefs().indentWithTabs;
  event.Check(event.GetId() == XRCID("edit-indent-tab") ? tabs : !tabs);
}

int EditMenu::GetIndentSizeFromId(int id) {
  for (const int size : {2, 4, 8}) {
    if (id == XRCID(wxString::Format("edit-indent-size-%d", size))) {
      return size;
    }
  }
  return 0;
}

void EditMenu::OnIndentSize(wxCommandEvent &event) {
  AppManager::Get().GetPrefs().indentSize = GetIndentSizeFromId(event.GetId());
  EventNotifier::Get()->AddPendingEvent(
      wxCommandEvent(wxEVT_EDITOR_OPTIONS_CHANGED));
  if (Status st = AppManager::Get().SavePrefs(); !st.ok()) {
    KLOG_WARN() << "Could not save the indentation: " << st.message();
  }
}

void EditMenu::OnIndentSizeUI(wxUpdateUIEvent &event) {
  // The default; none while the language chooses it (0).
  event.Check(AppManager::Get().GetPrefs().indentSize ==
              GetIndentSizeFromId(event.GetId()));
}
