#pragma once

#include <initializer_list>
#include <optional>
#include <wx/event.h>

class IEditor;
class wxFrame;
class wxMenu;
class wxMenuBar;

// The Edit menu:
//
//   Close Editor
//   Reload File
//   Undo, Redo
//   Copy, Paste, Select All, Delete Line, Duplicate
//   Code Complete (Ctrl+Space), Show Function Signature Help
//   (Ctrl+Shift+Space): Cmd on macOS. Cmd+Space is Spotlight's shortcut by
//   default: it needs to be changed in the system settings
//   Bookmarks: Toggle Bookmark (Ctrl+F2), Next Bookmark (F2),
//              Previous Bookmark (Shift+F2), Clear All (Ctrl+Shift+F2)
//   Default Indentation: [x] Tab, [ ] Spaces; 2, 4 or 8 columns. The default,
//   for the files whose text does not tell (a new file); the indentation of
//   the file that is showing is changed with the Editor Converter. With a
//   Makefile showing, Tab is checked and the choice is disabled.
//   Editor Converter...: converts the line endings and the indentation of the
//   text (IEditor::ShowConverter()).
//   [x] Wrap Lines, [x] Show Line Numbers, [x] Highlight Word,
//   [x] Highlight Braces,
//   [x] Highlight Indent Lines, [x] Show Indentation Whitespace
//
// The menu is in the menu bar only while a file is showing and the focus is not
// in the terminal pane below it, so its keys (Ctrl+W, Ctrl+R, Ctrl+Z, Ctrl+C,
// Ctrl+D...) are free for a terminal the rest of the time. The actions act on
// the editor of that file and need its focus (the text boxes of the page keep
// their keys); Close Editor and Reload File do not. The options are in the
// preferences; a change is saved and sent to the open editors. The editor is
// found through the manager (IManager::GetActiveEditor()) and acted on through
// IEditor.
class EditMenu : public wxEvtHandler {
public:
  // `frame` gets the events of the items. It must stay alive as long as this
  // object.
  explicit EditMenu(wxFrame *frame);
  ~EditMenu() override;

  // Makes the menu and remembers where it goes: at the end of `menuBar` now.
  // It is added to the bar and taken out again as the page changes.
  void AddTo(wxMenuBar *menuBar);

private:
  enum class Action {
    kClose,
    kReload,
    kUndo,
    kRedo,
    kCopy,
    kPaste,
    kSelectAll,
    kDeleteLine,
    kDuplicate,
    kCompleteCode,
    kShowSignatureHelp,
    kToggleBookmark,
    kNextBookmark,
    kPreviousBookmark,
    kClearBookmarks,
    kConvert
  };
  // The action of the item with `id`; none for another item.
  std::optional<Action> FindActionFromId(int id) const;
  std::optional<Action> FindFileAction(int id) const;
  std::optional<Action> FindEditingAction(int id) const;
  std::optional<Action> FindBookmarkAction(int id) const;
  // The size (2, 4 or 8) of the item of the Default Indentation menu with `id`;
  // 0 for another item.
  static int GetIndentSizeFromId(int id);
  // The parts of the menu, in the order they are shown. Each one binds the
  // events of its items.
  void AppendFileItems(wxMenu *menu);
  void AppendEditItems(wxMenu *menu);
  void AppendCodeItems(wxMenu *menu);
  void AppendBookmarksMenu(wxMenu *menu);
  // The Default Indentation menu: Tab or Spaces, and 2, 4 or 8 columns; and
  // Editor Converter.
  void AppendIndentMenu(wxMenu *menu);
  void BindIndentItems();
  // The options that are on or off (Wrap Lines...).
  void AppendOptionItems(wxMenu *menu);
  // Binds the events of the items with these names to OnAction().
  void BindActions(std::initializer_list<const char *> names);
  // The editor that is showing (IManager::GetActiveEditor()), or null.
  IEditor *GetActiveEditor() const;
  bool CanDo(Action action) const;
  void Do(Action action);
  bool DoFileAction(Action action, IEditor *editor);
  bool DoEditingAction(Action action, IEditor *editor);
  void DoBookmarkAction(Action action, IEditor *editor);

  void OnAction(wxCommandEvent &event);
  void OnActionUI(wxUpdateUIEvent &event);
  void OnOption(wxCommandEvent &event);
  void OnOptionUI(wxUpdateUIEvent &event);
  // The option of the preferences that the item with `id` turns on or off;
  // null for another item.
  bool *FindOptionFromId(int id) const;
  // The Tab and Spaces items of the Default Indentation menu.
  void OnIndent(wxCommandEvent &event);
  void OnIndentUI(wxUpdateUIEvent &event);
  // The 2, 4 and 8 columns items of the Default Indentation menu.
  void OnIndentSize(wxCommandEvent &event);
  void OnIndentSizeUI(wxUpdateUIEvent &event);
  // Adds the menu to the bar while it is wanted (IsWanted()), and takes it out
  // otherwise.
  void OnIdle(wxIdleEvent &event);
  // A file is showing, and the focus is not in the terminal pane. While the
  // application has no focus, a file that shows leaves the bar as it is.
  bool IsWanted() const;

  wxFrame *m_frame;
  wxMenuBar *m_menuBar{nullptr};
  wxMenu *m_menu{nullptr}; // The bar owns it while it is in the bar
  size_t m_position{0};    // Where the menu is in the bar
  bool m_inBar{false};
};
