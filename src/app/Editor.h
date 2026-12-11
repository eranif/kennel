#pragma once

#include "core/IndentDetector.h"
#include "core/lsp/LspSemanticTokens.h"
#include "terminal_theme.h"
#include <optional>
#include <vector>
#include <wx/panel.h>
#include <wx/stc/stc.h>
#include <wx/timer.h>

enum class EditorLang {
  kText,
  kJson,
  kCxx,
  kJava,
  kCMake,
  kBash,
  kMarkdown,
  kXml,
  kRuby,
  kTypeScript,
  kJavaScript,
  kPython,
  kMakefile,
  kRust,
  kDiff,
  kGo,
  kPhp,
  kHtml,
  kCss,
};

struct EditableLocker {
  wxStyledTextCtrl *m_ctrl{nullptr};
  bool m_oldState{true};
  EditableLocker(wxStyledTextCtrl *ctrl)
      : m_ctrl{ctrl}, m_oldState{ctrl->IsEditable()} {
    m_ctrl->SetEditable(true);
  }
  ~EditableLocker() { m_ctrl->SetEditable(m_oldState); }
};

// The line endings and the indentation of a text (see Editor::Convert()).
struct EditorFormat {
  int eolMode{wxSTC_EOL_LF}; // wxSTC_EOL_LF, wxSTC_EOL_CRLF or wxSTC_EOL_CR
  IndentStyle indent;

  // The format as the token of an undo action of the editor (see
  // Editor::Convert()), and back.
  int ToUndoToken() const;
  static EditorFormat FromUndoToken(int token);
};

// Sent on the EventNotifier when an editor option of the preferences changed
// (highlight braces, highlight indent lines): every editor applies it.
wxDECLARE_EVENT(wxEVT_EDITOR_OPTIONS_CHANGED, wxCommandEvent);

class Editor : public wxPanel {
public:
  Editor(wxWindow *parent, EditorLang lang = EditorLang::kText,
         const wxTerminalTheme &theme = wxTerminalTheme::MakeDarkTheme());
  ~Editor() override;

  void SetEditorLanguage(EditorLang lang);
  EditorLang GetEditorLanguage() const { return m_lang; }
  // Whether the indentation is a tab and not spaces.
  bool UsesTabs() const { return m_ctrl->GetUseTabs(); }
  // The width of an indentation step, in columns.
  int GetIndentSize() const { return m_ctrl->GetIndent(); }
  // A Makefile needs tabs: the choice of tab or spaces does not apply to it.
  bool IsIndentFixed() const { return m_lang == EditorLang::kMakefile; }
  // The line endings of the text (those of its first line) and its
  // indentation.
  EditorFormat GetFormat() const;
  // Gives the text the line endings and the indentation of `format`, as one
  // undo action: each line keeps its level of indentation (IndentConverter).
  // The editor makes them from then on. A Makefile keeps its tabs.
  void Convert(const EditorFormat &format);
  // Puts the caret at `line` and `column`, both from 1 (the column in bytes).
  // Out of range goes to the nearest place that exists. Unfolds the line. With
  // a `length` (more than 0) that many characters from the column are selected
  // (not past the end of the line), and then the column and the length count
  // characters, not bytes.
  void GotoLine(int line, int column = 1, int length = 0);
  // Selects the word at the caret (nothing when the caret is not in a word).
  void SelectWordAtCaret();
  // Shows the word at the position `pos` as a link: it is underlined and the
  // mouse is a hand. Nothing is shown when `pos` is not in a word. One link at
  // a time; HideLink() takes it away.
  void ShowLink(int pos);
  void HideLink();
  void SetTheme(const wxTerminalTheme &theme);
  // Wraps the long lines, or lets them run off to the right.
  void SetWrapLines(bool wrap);

  // Bookmarks: a marked line shows a mark in the margin at the left of the line
  // numbers. They are not kept when the file is closed.
  // Marks the line of the caret, or takes the mark off.
  void ToggleBookmark();
  // Moves the caret to the start of the next (or previous) marked line, from
  // the line of the caret, and wraps around. False if no line is marked.
  bool GotoBookmark(bool forward);
  void ClearBookmarks();
  bool HasBookmarks() const;
  // The marked lines (from 0), first to last.
  std::vector<int> GetBookmarks() const;
  // Replaces the bookmarks with these lines; a line that does not exist is
  // dropped.
  void SetBookmarks(const std::vector<int> &lines);

  wxStyledTextCtrl *GetCtrl() { return m_ctrl; }
  bool IsEditable() const { return m_ctrl->IsEditable(); }
  void SetEditable(bool editable) { m_ctrl->SetEditable(editable); }
  bool LoadFile(const wxString &filePath) {
    EditableLocker editable{m_ctrl};
    if (!m_ctrl->LoadFile(filePath)) {
      return false;
    }
    m_ctrl->SetSavePoint();
    m_ctrl->SetModified(false);
    m_ctrl->EmptyUndoBuffer(); // Undo must not go back to an empty file
    m_filepath = filePath;
    AdoptTextFormat();
    return true;
  }

  void SetText(const wxString &text) {
    EditableLocker editable{m_ctrl};
    m_ctrl->SetText(text);
    m_ctrl->EmptyUndoBuffer();
    m_ctrl->SetModified(false);
    m_ctrl->SetSavePoint();
    AdoptTextFormat();
  }

  bool IsModified() const { return m_ctrl->IsModified(); }
  wxString GetText() const { return m_ctrl->GetText(); }
  // The words that a language server named in the text, by their kind: the
  // lexer colours them (C++ only for now). Kept, and put in again when the
  // lexer is made again (the theme or the language changed).
  void SetSemanticWords(const LspSemanticWords &words);
  // Goes up with each insert or delete in the text (a style change does not
  // count), and never goes back (see IEditor::GetChangeCounter()).
  uint64_t GetChangeCounter() const { return m_changeCounter; }
  bool CanSave() const {
    return m_filepath.has_value() && m_ctrl->IsEditable();
  }

  bool Save() {
    if (!CanSave())
      return false;
    if (m_ctrl->SaveFile(*m_filepath)) {
      m_ctrl->SetSavePoint();
      m_ctrl->SetModified(false);
      return true;
    }
    return false;
  }

  // Writes the text to `path`, and makes it the file of the editor. On failure
  // the editor keeps the file it had.
  bool SaveAs(const wxString &path) {
    if (!m_ctrl->IsEditable() || !m_ctrl->SaveFile(path)) {
      return false;
    }
    m_ctrl->SetSavePoint();
    m_ctrl->SetModified(false);
    m_filepath = path;
    return true;
  }

  wxString GetFile() const {
    if (m_filepath)
      return *m_filepath;
    return wxEmptyString;
  }

  // Gives `ctrl` the look of an editor: margins, caret, the colours of `theme`
  // and the highlighting of `lang`. For any wxStyledTextCtrl, not only the one
  // of an Editor.
  static void InitEditor(wxStyledTextCtrl *ctrl, EditorLang lang,
                         const wxTerminalTheme &theme);

private:
  // The margins of the editor, left to right, and the marker of the bookmarks.
  static constexpr int kBookmarkMargin = 0;
  static constexpr int kLineNumberMargin = 1;
  static constexpr int kSeparatorMargin = 2;
  static constexpr int kBookmarkMarker = 1; // 25 and up are for folding
  // The indicator of the highlighted word (0 to 7 are for the lexers).
  static constexpr int kWordIndicator = 9;
  // The indicator of the word that is shown as a link (see ShowLink()).
  static constexpr int kLinkIndicator = 10;
  // The hand: the value of `cursorHand` of Scintilla, which wxSTC has no name
  // for (wxSTC_CURSORNORMAL, _ARROW, _WAIT and _REVERSEARROW are all it has).
  static constexpr int kHandCursor = 8;
  // A longer selection is not a word; the most places marked in one pass.
  static constexpr size_t kMaxHighlightedWord = 256;
  static constexpr int kMaxHighlights = 2000;

  // Puts m_semanticWords in the lexer of the language of the editor, and
  // colours them. What the lexer has for it is different for each language: see
  // the methods below.
  void ApplySemanticWords();
  // The words of a kind of m_semanticWords as one text, separated by spaces: a
  // keyword set of the lexer.
  wxString GetSemanticWordsText(LspSemanticType type) const;
  // The C++ lexer (C, C++ and Go): the functions are keyword set 1 (WORD2), the
  // classes set 3 (GLOBALCLASS), the variables are a substyle of the
  // identifiers, as CodeLite does.
  void ApplySemanticWordsCppLexer();
  // Rust: the classes are keyword set 3 (WORD4), the functions set 4 (WORD5),
  // the variables set 5 (WORD6).
  void ApplySemanticWordsRust();
  // Python: a substyle of the identifiers for each of the functions, the
  // classes and the variables.
  void ApplySemanticWordsPython();
  // PHP: a substyle of the keywords for each of the functions and the classes
  // (the variables have a style of their own, from the lexer).
  void ApplySemanticWordsPhp();

  void InitEditor() {
    InitEditor(m_ctrl, m_lang, m_theme);
    // The lexer was made again: the words of the language server go back in.
    ApplySemanticWords();
    InitBookmarks();
    InitWordHighlight();
    InitLink();
    InitMultipleCarets();
    UpdateLineNumbers();
  }
  // How Backspace, Shift+Tab and Ctrl+Shift+Up/Down edit the text.
  void ApplyEditingKeys();
  // The look of the mark of the highlighted word, in the colours of the theme.
  void InitWordHighlight();
  // The look of the underline of a link, in the colours of the theme.
  void InitLink();
  // Turns on editing with many carets and selections: Ctrl+click adds a caret,
  // Ctrl+drag a selection, Alt+Shift+arrows (or Alt+Shift+drag) a rectangular
  // one. What is typed, deleted or pasted goes to every one of them.
  void InitMultipleCarets();
  // Marks, with an indicator, the other places of the selected word in the
  // lines that are shown (Highlight Word): the same text, as a whole word, the
  // case counts. Done when the application is idle after the selection, the
  // text or the scroll changed, so that typing and scrolling stay fast.
  void OnIdle(wxIdleEvent &event);
  void HighlightWords();
  // The margin and the mark of the bookmarks, in the colours of the theme.
  void InitBookmarks();
  // Shows the line numbers, or hides them when Show Line Numbers is off. Only a
  // file editor has that option: the other editors (the commit message) always
  // show them (see the static UpdateLineNumberMargin()).
  void UpdateLineNumbers();

  static void AddProperty(wxStyledTextCtrl *ctrl, int style, const wxColour &bg,
                          const wxColour &fg);
  // The colour of the line numbers: the text colour, dimmed towards the
  // background (the theme's "bright black" can be close to the background).
  static wxColour LineNumberColour(const wxTerminalTheme &theme);
  // The colour of every kind of comment: a muted green that suits a dark or a
  // light background. Both colours keep a minimum contrast with the background.
  static wxColour CommentColour(const wxTerminalTheme &theme);
  static void InitJsonStyle(wxStyledTextCtrl *ctrl,
                            const wxTerminalTheme &theme);
  static void InitTextStyle(wxStyledTextCtrl *ctrl,
                            const wxTerminalTheme &theme);
  static void InitCppLikeStyle(wxStyledTextCtrl *ctrl,
                               const wxTerminalTheme &theme,
                               const char *keywords);
  static void InitCxxStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme);
  static void InitJavaStyle(wxStyledTextCtrl *ctrl,
                            const wxTerminalTheme &theme);
  static void InitCMakeStyle(wxStyledTextCtrl *ctrl,
                             const wxTerminalTheme &theme);
  static void InitBashStyle(wxStyledTextCtrl *ctrl,
                            const wxTerminalTheme &theme);
  static void InitMarkdownStyle(wxStyledTextCtrl *ctrl,
                                const wxTerminalTheme &theme);
  static void InitXmlStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme);
  // The colours of the tags, the attributes and the values (XML and HTML).
  static void InitMarkupColours(wxStyledTextCtrl *ctrl,
                                const wxTerminalTheme &theme);
  // The values, the comments and the rest of InitMarkupColours().
  static void InitMarkupValueColours(wxStyledTextCtrl *ctrl,
                                     const wxTerminalTheme &theme);
  static void InitHtmlStyle(wxStyledTextCtrl *ctrl,
                            const wxTerminalTheme &theme);
  // The colours of the JavaScript inside a script tag of an HTML file.
  static void InitHtmlScriptColours(wxStyledTextCtrl *ctrl,
                                    const wxTerminalTheme &theme);
  static void InitCssStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme);
  // The selectors; the rest of the style sheet is in InitCssValueColours().
  static void InitCssColours(wxStyledTextCtrl *ctrl,
                             const wxTerminalTheme &theme);
  static void InitCssValueColours(wxStyledTextCtrl *ctrl,
                                  const wxTerminalTheme &theme);
  static void InitRubyStyle(wxStyledTextCtrl *ctrl,
                            const wxTerminalTheme &theme);
  static void InitTypeScriptStyle(wxStyledTextCtrl *ctrl,
                                  const wxTerminalTheme &theme);
  static void InitJavaScriptStyle(wxStyledTextCtrl *ctrl,
                                  const wxTerminalTheme &theme);
  static void InitPythonStyle(wxStyledTextCtrl *ctrl,
                              const wxTerminalTheme &theme);
  static void InitMakefileStyle(wxStyledTextCtrl *ctrl,
                                const wxTerminalTheme &theme);
  static void InitRustStyle(wxStyledTextCtrl *ctrl,
                            const wxTerminalTheme &theme);
  static void InitDiffStyle(wxStyledTextCtrl *ctrl,
                            const wxTerminalTheme &theme);
  static void InitGoStyle(wxStyledTextCtrl *ctrl, const wxTerminalTheme &theme);
  static void InitPhpStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme);
  // Sizes the line-number margin to fit the current number of lines.
  static void UpdateLineNumberMargin(wxStyledTextCtrl *ctrl);
  void OnModified(wxStyledTextEvent &event);
  // The undo or the redo of a conversion (Convert()) passed a mark of the
  // format of one side of it, `token`: once the undo or the redo is done, the
  // editor makes that format again.
  void OnFormatMark(int token);
  // The line endings and the indentation that the editor makes.
  void ApplyFormat(const EditorFormat &format);
  void SetIndentStyle(const IndentStyle &indent);
  // Enter: the new line and its indentation (OnCharAdded()) are one undo
  // action.
  void OnKeyDown(wxKeyEvent &event);
  void OnUpdateUI(wxStyledTextEvent &event);
  // The caret has been still for kBraceDelayMs: matches the braces.
  void OnBraceTimer(wxTimerEvent &event);
  // "Ln, Col" of the caret at `pos` (and the size of the selection) in the
  // status bar.
  void UpdateStatusText(int pos);
  // A new line (Enter) is indented (IndentNewLine()), and a brace that is typed
  // first on its line is put in its column (UnindentClosingBrace(),
  // AlignOpeningBrace()).
  void OnCharAdded(wxStyledTextEvent &event);
  // Gives the line of the caret the indentation of the line above it, and puts
  // the caret after it. One step more when that line opens a block
  // (OpensBlock()); in C++, when it ends with `)`, a step more than the line of
  // its `(`.
  void IndentNewLine();
  // IndentNewLine() after a line that opens a block. Enter between `{` and `}`
  // puts the `}` on a line of its own, at the indentation of the `{`.
  void IndentBlock(int line);
  // IndentNewLine() after a line that ends with the `)` of the `(` at `paren`.
  void IndentAfterParen(int line, int paren);
  // C++: the `{` just typed, when it is the first of its line and the code
  // before it ends with `)`, takes the indentation of the line of that `(`.
  void AlignOpeningBrace();
  // The line before `line` that has code (not blank, not only a comment of
  // C++); -1 when there is none.
  int FindPreviousCodeLine(int line);
  // The indentation of the line of the position `pos`.
  int GetIndentationAt(int pos) const;
  // Whether `line` is of a directive of the preprocessor: its first line, or
  // one that continues it.
  bool IsInDirective(int line) const;
  // Whether `line` goes on in the next one: it ends with `\`.
  bool IsContinued(int line) const;
  // The `}` just typed, when it is the first of its line, takes the
  // indentation of the line of its `{`.
  void UnindentClosingBrace();
  // The position of the brace that matches the one at `pos`; -1 when there is
  // none.
  int FindMatchingBrace(int pos);
  // C++: the position of the `(` of the `)` that ends `line`; -1 when it does
  // not end so, and for a line of a directive of the preprocessor.
  int FindOpenParenOfLineEnd(int line);
  // Gives `line` an indentation of `columns`, and puts the caret after it.
  void SetIndentAndCaret(int line, int columns);
  // The columns of a step: the width of a tab when the indent is not set (0).
  int GetIndentStep() const;
  // Whether `line` opens a block: its text (without the spaces at its end, and
  // in C++ without a comment there) ends with `{`, or with `:` in Python (not
  // in a comment).
  bool OpensBlock(int line);
  // The position of the last character of `line` that is not a space, a tab or
  // in a comment of C++; -1 when there is none.
  int GetLastCxxCodePosition(int line);
  // Whether the character at `pos` is in a comment of C++.
  bool IsCxxComment(int pos);
  // Has the lexer style the text up to `pos`, if it did not yet.
  void StyleThrough(int pos);
  // Whether the text of `line` (after its indentation) starts with `}`.
  bool ClosesBlock(int line) const;
  // The position of the last character of `line` that is not a space or a tab;
  // -1 when there is none.
  int GetLastCharPosition(int line) const;
  // Whether the character at `pos` is in a comment of Python.
  bool IsPythonComment(int pos);
  // The end of a line, as the editor makes it (GetEOLMode()).
  wxString GetEolText() const;
  // The line endings of the first line of the text; those that the editor
  // makes when the text has a single line.
  int GetEolModeFromText() const;
  // After a load: the editor makes the line endings (a new line, a paste) and
  // the indentation of the text.
  void AdoptTextFormat() {
    m_ctrl->SetEOLMode(GetEolModeFromText());
    ApplyIndent(m_ctrl, m_lang);
  }
  // Gives each line the indentation of `to`, at the same level, and makes the
  // editor indent with it.
  void Reindent(const IndentStyle &to);
  // The indentation of each line, in columns.
  std::vector<int> GetIndentColumns() const;
  // Puts `indent` in place of the whitespace at the start of `line`, when it is
  // not the same.
  void ReplaceIndent(int line, const wxString &indent);
  void OnOptionsChanged(wxCommandEvent &event);
  // Applies the editor options of the preferences (the indent lines, the
  // whitespace of the indentation), and the default indentation when the text
  // does not tell its own (a text indented in a way of its own, or converted,
  // keeps it).
  static void ApplyOptions(wxStyledTextCtrl *ctrl);
  // Tab or spaces, and the width of a step: what the text of `ctrl` does
  // (IndentDetector), else what the preferences say, else the width of the
  // language (GetDefaultIndentSize()). A Makefile always has tabs.
  static void ApplyIndent(wxStyledTextCtrl *ctrl, EditorLang lang);
  // The lines of the start of the text that IndentDetector reads.
  static wxString GetIndentSample(wxStyledTextCtrl *ctrl);
  // The width of a step that the language has until the user chooses one: 4
  // for Python, 8 for a Makefile, 2 for the others.
  static int GetDefaultIndentSize(EditorLang lang);
  // Highlights the brace at the caret (or before it) and its pair, like
  // CodeLite does. A brace without a pair is marked as bad.
  void DoBraceMatching();
  void ClearBraceHighlight();

  // How long the caret is still before the braces are matched.
  static constexpr int kBraceDelayMs = 50;

  wxStyledTextCtrl *m_ctrl{nullptr};
  wxTimer m_braceTimer{this};
  EditorLang m_lang = EditorLang::kText;
  wxTerminalTheme m_theme;
  std::optional<wxString> m_filepath{std::nullopt};
  long m_lastUpdatePosition{wxNOT_FOUND};
  bool m_hasBraceHighlight{false};  // A good or a bad one is shown
  bool m_wordsDirty{false};         // HighlightWords() has to run
  uint64_t m_changeCounter{0};      // See GetChangeCounter()
  LspSemanticWords m_semanticWords; // See SetSemanticWords()
};
