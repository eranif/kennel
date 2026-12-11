#pragma once

#include "core/Account.h"
#include "core/FilePageUID.h"
#include "core/lsp/LspEvent.h"
#include "core/lsp/LspLanguage.h"
#include "core/lsp/LspServerKey.h"

#include <cstdint>
#include <optional>
#include <wx/string.h>

class ISession;

// What the core classes (the LspManager) know of an editor: a text of a file of
// an account. The page that shows the file implements it, and the core never
// sees the page or its controls. GUI-free.
class IEditor {
public:
  virtual ~IEditor() = default;

  // Whose file it is: this machine, a WSL distribution or a remote host.
  virtual Account GetAccount() const = 0;
  // The path of the file in the notation of GetAccount() (a Linux path for a
  // WSL file).
  virtual wxString GetFilePath() const = 0;
  // The language of the file, or LspLanguage::kNone when the editor has no file
  // that a language server can have (a diff, an untitled page, another
  // language).
  virtual LspLanguage GetLanguageId() const = 0;
  // The text of the editor as it is now.
  virtual wxString GetText() const = 0;
  // Tells this editor from every other one, for as long as it lives: it is
  // given when the editor is made, goes up with each editor and is never used
  // twice.
  virtual FilePageUID GetEditorUID() const = 0;
  // The language server of the file ended (its process died): what the editor
  // was told by it, or was waiting for, is gone. The editor registers again
  // when a server is ready (wxEVT_LSP_SERVER_READY).
  virtual void NotifyLspTerminated() = 0;
  // Counts the changes of the text (an insert or a delete). It goes up at each
  // change and never goes back, not even when the file is loaded again: whoever
  // keeps a number can tell by it that the text is not the one it knows.
  virtual uint64_t GetChangeCounter() const = 0;

  // The session that the file is a page of: the editor is in its tab bar, so
  // nothing is kept. Null only while the editor is not in a session yet.
  virtual ISession *GetSession() const = 0;

  // The language server of the file, made from the account of GetSession() and
  // from GetLanguageId()
  std::optional<LspServerKey> GeLspServerKey() const;

  // The Edit menu acts on the editor that is showing. Whether the text of the
  // editor has the keyboard (the text boxes of the page, like the search bar,
  // keep their keys then).
  virtual bool EditorHasFocus() const = 0;
  virtual bool CanUndo() const = 0;
  virtual bool CanRedo() const = 0;
  // Whether the file has a bookmark: Next, Previous and Clear All need one.
  virtual bool HasBookmarks() const = 0;
  // Whether the language needs tabs (a Makefile): the choice of tab or spaces
  // is not applied to it. The size of a step is.
  virtual bool IsIndentFixed() const = 0;
  // Whether the text can be changed: the Editor Converter needs it.
  virtual bool CanConvert() const = 0;
  // The Editor Converter: a dialog that changes the line endings and the
  // indentation of the text.
  virtual void ShowConverter() = 0;
  // Loads the file again (asks first when there are unsaved changes).
  virtual void Reload() = 0;
  virtual void Undo() = 0;
  virtual void Redo() = 0;
  virtual void Copy() = 0;
  virtual void Paste() = 0;
  virtual void SelectAll() = 0;
  virtual void DeleteLine() = 0;
  // Duplicates the selection, or the line of the caret without one.
  virtual void Duplicate() = 0;
  // Whether the language server of the file is ready for a request (none for
  // an untitled file or a language without one, or the user declined to install
  // it). Does not start a server.
  bool IsLanguageServerReady() const;
  // Whether CompleteCode() can ask: the server is ready and the text can
  // change.
  virtual bool CanCompleteCode() const = 0;
  // Asks the language server for the completions at the caret (Ctrl+Space).
  virtual void CompleteCode() = 0;
  // Asks the language server for the signature of the call at the caret
  // (Ctrl+Shift+Space). Needs a server: IsLanguageServerReady().
  virtual void ShowSignatureHelp() = 0;
  // The bookmark of the line of the caret goes on or off.
  virtual void ToggleBookmark() = 0;
  // From the line of the caret, wrapping around.
  virtual void GotoBookmark(bool forward) = 0;
  virtual void ClearBookmarks() = 0;
  // The selected text, or nullopt when nothing is selected.
  virtual std::optional<wxString> GetSelection() const = 0;

private:
  // The server that serves the language of the file, if there is one.
  std::optional<LspKind> GetServerKind() const;
};
