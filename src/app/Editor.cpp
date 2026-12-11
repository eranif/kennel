#include "app/Editor.h"
#include "MainFrame.h"
#include "core/AppManager.h"
#include "core/EventNotifier.hpp"
#include "core/IndentConverter.h"
#include "core/IndentDetector.h"
#include "wx/sizer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

wxDEFINE_EVENT(wxEVT_EDITOR_OPTIONS_CHANGED, wxCommandEvent);

namespace {
// Relative luminance, see https://www.w3.org/TR/WCAG21/#dfn-relative-luminance
double Luminance(const wxColour &colour) {
  auto linear = [](unsigned char channel) {
    const double value = channel / 255.0;
    return value <= 0.03928 ? value / 12.92
                            : std::pow((value + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * linear(colour.Red()) + 0.7152 * linear(colour.Green()) +
         0.0722 * linear(colour.Blue());
}

// Contrast ratio of two colours: 1 (the same) to 21 (black on white).
double Contrast(const wxColour &a, const wxColour &b) {
  const double la = Luminance(a);
  const double lb = Luminance(b);
  return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// `a` moved `t` (0..1) of the way towards `b`.
wxColour Mix(const wxColour &a, const wxColour &b, double t) {
  auto channel = [t](unsigned char from, unsigned char to) {
    return static_cast<unsigned char>(std::lround(from + (to - from) * t));
  };
  return wxColour(channel(a.Red(), b.Red()), channel(a.Green(), b.Green()),
                  channel(a.Blue(), b.Blue()));
}

// Lightens `colour` on a dark background (darkens it on a light one) until it
// has at least `minContrast` with `bg`.
wxColour EnsureContrast(wxColour colour, const wxColour &bg,
                        double minContrast) {
  const bool dark = IsDarkColour(bg);
  for (int i = 0; i < 30 && Contrast(colour, bg) < minContrast; ++i) {
    colour = colour.ChangeLightness(dark ? 108 : 92);
  }
  return colour;
}
} // namespace

wxColour Editor::LineNumberColour(const wxTerminalTheme &theme) {
  return EnsureContrast(Mix(theme.fg, theme.bg, 0.5), theme.bg, 3.0);
}

wxColour Editor::CommentColour(const wxTerminalTheme &theme) {
  const wxColour base = IsDarkColour(theme.bg) ? wxColour(0x6A, 0x99, 0x55)
                                               : wxColour(0x2E, 0x7D, 0x32);
  return EnsureContrast(base, theme.bg, 4.0);
}

Editor::Editor(wxWindow *parent, EditorLang lang, const wxTerminalTheme &theme)
    : wxPanel(parent), m_lang{lang}, m_theme{theme} {
  SetSizer(new wxBoxSizer(wxVERTICAL));
  m_ctrl = new wxStyledTextCtrl(this);
  GetSizer()->Add(m_ctrl, wxSizerFlags(1).Expand());
  GetSizer()->Fit(this);
  Layout();
  m_ctrl->Bind(wxEVT_STC_MODIFIED, &Editor::OnModified, this);
  m_ctrl->Bind(wxEVT_STC_UPDATEUI, &Editor::OnUpdateUI, this);
  m_ctrl->Bind(wxEVT_STC_CHARADDED, &Editor::OnCharAdded, this);
  m_ctrl->Bind(wxEVT_KEY_DOWN, &Editor::OnKeyDown, this);
  m_ctrl->Bind(wxEVT_IDLE, &Editor::OnIdle, this);
  Bind(wxEVT_TIMER, &Editor::OnBraceTimer, this, m_braceTimer.GetId());
  EventNotifier::Get()->Bind(wxEVT_EDITOR_OPTIONS_CHANGED,
                             &Editor::OnOptionsChanged, this);
  InitEditor();
  ApplyEditingKeys();
}

void Editor::ApplyEditingKeys() {
  // Backspace and Shift+Tab in the indentation take a step of it back.
  m_ctrl->SetBackSpaceUnIndents(true);
  m_ctrl->SetTabIndents(true);
  // Ctrl+Shift+Up/Down (Cmd on macOS) move the lines of the selection.
  m_ctrl->CmdKeyAssign(wxSTC_KEY_UP, wxSTC_KEYMOD_CTRL | wxSTC_KEYMOD_SHIFT,
                       wxSTC_CMD_MOVESELECTEDLINESUP);
  m_ctrl->CmdKeyAssign(wxSTC_KEY_DOWN, wxSTC_KEYMOD_CTRL | wxSTC_KEYMOD_SHIFT,
                       wxSTC_CMD_MOVESELECTEDLINESDOWN);
}

Editor::~Editor() {
  EventNotifier::Get()->Unbind(wxEVT_EDITOR_OPTIONS_CHANGED,
                               &Editor::OnOptionsChanged, this);
}

void Editor::AddProperty(wxStyledTextCtrl *ctrl, int style, const wxColour &bg,
                         const wxColour &fg) {
  ctrl->StyleSetForeground(style, fg);
  ctrl->StyleSetBackground(style, bg);
}

void Editor::InitEditor(wxStyledTextCtrl *ctrl, EditorLang lang,
                        const wxTerminalTheme &theme) {
  const auto &prefs = AppManager::Get().GetPrefs();
  ctrl->StyleClearAll();
  ctrl->FoldDisplayTextSetStyle(wxSTC_FOLDDISPLAYTEXT_BOXED);
  ctrl->SetIdleStyling(wxSTC_IDLESTYLING_TOVISIBLE);

  // Find the default style
  for (int i = 0; i < wxSTC_STYLE_MAX; ++i) {
    ctrl->StyleSetBackground(i, theme.bg);
    ctrl->StyleSetForeground(i, theme.fg);
    ctrl->StyleSetFont(i, theme.font);
  }

  // The bookmarks in margin 0 (no width: only an Editor has them, see
  // InitBookmarks()), the line numbers in margin 1, followed by a one-pixel
  // separator line (margin 2) between them and the text.
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  ctrl->SetMarginType(kBookmarkMargin, wxSTC_MARGIN_SYMBOL);
  ctrl->SetMarginWidth(kBookmarkMargin, 0);
  ctrl->SetMarginMask(kBookmarkMargin, 0);
  ctrl->SetMarginType(kLineNumberMargin, wxSTC_MARGIN_NUMBER);
  // No marker in the other margins: a margin shows the markers of its mask (by
  // default all but the folding ones), and a bookmark must be in its own.
  ctrl->SetMarginMask(kLineNumberMargin, 0);
  ctrl->SetMarginMask(kSeparatorMargin, 0);
  ctrl->SetMarginType(kSeparatorMargin, wxSTC_MARGIN_COLOUR);
  ctrl->SetMarginBackground(
      kSeparatorMargin, theme.bg.ChangeLightness(theme.IsDark() ? 120 : 70));
  ctrl->SetMarginLeft(4);
  ctrl->SetMarginRight(4); // Breathing room between the line and the text.
  UpdateLineNumberMargin(ctrl);

  // The line of the caret: the background a little towards the text colour, so
  // it shows on a dark or a light theme and keeps the text readable.
  ctrl->SetCaretLineBackground(Mix(theme.bg, theme.fg, 0.12));
  ctrl->SetCaretLineVisible(true);
  ctrl->SetCaretLineVisibleAlways(true);
  ctrl->SetCaretWidth(ctrl->FromDIP(2));
  // The caret is not drawn with the colour of the text: set it with each theme.
  ctrl->SetCaretForeground(theme.fg);

  // Indentation
  ApplyIndent(ctrl, lang);
  ApplyOptions(ctrl);
  ctrl->FoldDisplayTextSetStyle(wxSTC_FOLDDISPLAYTEXT_BOXED);

#ifdef __WXMSW__
  ctrl->SetBufferedDraw(true);
  ctrl->SetTechnology(wxSTC_TECHNOLOGY_DIRECTWRITE);
#endif
  ctrl->SetWhitespaceForeground(
      true, theme.bg.ChangeLightness(theme.IsDark() ? 130 : 70));

  // The matched braces: only the text colour changes, the background stays
  // (also for the highlighted indent guide, which uses this style). Bright
  // yellow on a dark theme, cyan on a light one.
  ctrl->StyleSetBold(wxSTC_STYLE_BRACELIGHT, true);
  ctrl->StyleSetForeground(wxSTC_STYLE_BRACELIGHT,
                           theme.IsDark() ? theme.brightYellow : theme.cyan);
  // A brace without a pair: red text.
  ctrl->StyleSetBold(wxSTC_STYLE_BRACEBAD, true);
  ctrl->StyleSetForeground(wxSTC_STYLE_BRACEBAD, theme.red);
  ctrl->SetLayoutCache(wxSTC_CACHE_PAGE);
  ctrl->SetWrapMode(prefs.wrapLines ? wxSTC_WRAP_WORD : wxSTC_WRAP_NONE);
  ctrl->SetMultipleSelection(true);
  ctrl->SetMultiPaste(true);
  ctrl->SetEndAtLastLine(false);
  // selection
  ctrl->CmdKeyAssign(wxSTC_KEY_LEFT, wxSTC_KEYMOD_CTRL | wxSTC_KEYMOD_SHIFT,
                     wxSTC_CMD_WORDPARTLEFTEXTEND);
  ctrl->CmdKeyAssign(wxSTC_KEY_RIGHT, wxSTC_KEYMOD_CTRL | wxSTC_KEYMOD_SHIFT,
                     wxSTC_CMD_WORDPARTRIGHTEXTEND);

  // movement
  ctrl->CmdKeyAssign(wxSTC_KEY_LEFT, wxSTC_KEYMOD_CTRL, wxSTC_CMD_WORDPARTLEFT);
  ctrl->CmdKeyAssign(wxSTC_KEY_RIGHT, wxSTC_KEYMOD_CTRL,
                     wxSTC_CMD_WORDPARTRIGHT);
  // Ctrl+L deletes the line (Scintilla cuts it), like the Delete Line item.
  ctrl->CmdKeyAssign('L', wxSTC_KEYMOD_CTRL, wxSTC_CMD_LINEDELETE);

#ifdef __WXMAC__
  ctrl->CmdKeyAssign(wxSTC_KEY_DOWN, wxSTC_KEYMOD_CTRL, wxSTC_CMD_DOCUMENTEND);
  ctrl->CmdKeyAssign(wxSTC_KEY_UP, wxSTC_KEYMOD_CTRL, wxSTC_CMD_DOCUMENTSTART);

  // OSX: wxSTC_KEYMOD_CTRL => CMD key
  ctrl->CmdKeyAssign(wxSTC_KEY_RIGHT, wxSTC_KEYMOD_CTRL, wxSTC_CMD_LINEEND);
  ctrl->CmdKeyAssign(wxSTC_KEY_LEFT, wxSTC_KEYMOD_CTRL, wxSTC_CMD_HOME);

  // OSX: wxSTC_KEYMOD_META => CONTROL key
  ctrl->CmdKeyAssign(wxSTC_KEY_LEFT, wxSTC_KEYMOD_META, wxSTC_CMD_WORDPARTLEFT);
  ctrl->CmdKeyAssign(wxSTC_KEY_RIGHT, wxSTC_KEYMOD_META,
                     wxSTC_CMD_WORDPARTRIGHT);
#endif

  ctrl->SetMultiPaste(1);
  ctrl->SetMultipleSelection(true);

  switch (lang) {
  case EditorLang::kText:
    InitTextStyle(ctrl, theme);
    break;
  case EditorLang::kCxx:
    InitCxxStyle(ctrl, theme);
    break;
  case EditorLang::kJava:
    InitJavaStyle(ctrl, theme);
    break;
  case EditorLang::kCMake:
    InitCMakeStyle(ctrl, theme);
    break;
  case EditorLang::kBash:
    InitBashStyle(ctrl, theme);
    break;
  case EditorLang::kMarkdown:
    InitMarkdownStyle(ctrl, theme);
    break;
  case EditorLang::kXml:
    InitXmlStyle(ctrl, theme);
    break;
  case EditorLang::kRuby:
    InitRubyStyle(ctrl, theme);
    break;
  case EditorLang::kTypeScript:
    InitTypeScriptStyle(ctrl, theme);
    break;
  case EditorLang::kJavaScript:
    InitJavaScriptStyle(ctrl, theme);
    break;
  case EditorLang::kPython:
    InitPythonStyle(ctrl, theme);
    break;
  case EditorLang::kMakefile:
    InitMakefileStyle(ctrl, theme);
    break;
  case EditorLang::kRust:
    InitRustStyle(ctrl, theme);
    break;
  case EditorLang::kDiff:
    InitDiffStyle(ctrl, theme);
    break;
  case EditorLang::kJson:
    InitJsonStyle(ctrl, theme);
    break;
  case EditorLang::kGo:
    InitGoStyle(ctrl, theme);
    break;
  case EditorLang::kPhp:
    InitPhpStyle(ctrl, theme);
    break;
  case EditorLang::kHtml:
    InitHtmlStyle(ctrl, theme);
    break;
  case EditorLang::kCss:
    InitCssStyle(ctrl, theme);
    break;
  }
  // Only the guide of the caret's indent is visible: it is the highlight guide
  // (see OnUpdateUI()), so the other guides take the colour of the background.
  // The language styles set them too, so this comes after them.
  ctrl->StyleSetForeground(wxSTC_STYLE_INDENTGUIDE, theme.bg);
  ctrl->SetModEventMask(wxSTC_MOD_DELETETEXT | wxSTC_MOD_INSERTTEXT |
                        wxSTC_PERFORMED_UNDO | wxSTC_PERFORMED_REDO |
                        wxSTC_MOD_BEFOREDELETE | wxSTC_MOD_CHANGESTYLE |
                        wxSTC_MOD_CONTAINER);
}

void Editor::InitTextStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme) {
  // Plain text: no syntax highlighting, just the default colours.
  ctrl->SetLexer(wxSTC_LEX_NULL);
  AddProperty(ctrl, wxSTC_STYLE_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitCxxStyle(wxStyledTextCtrl *ctrl,
                          const wxTerminalTheme &theme) {
  InitCppLikeStyle(
      ctrl, theme,
      "alignas alignof and and_eq asm auto bitand bitor bool break case "
      "catch char char8_t char16_t char32_t class compl concept const "
      "consteval constexpr constinit const_cast continue co_await co_return "
      "co_yield decltype default delete do double dynamic_cast else enum "
      "explicit export extern false float for friend goto if inline int long "
      "mutable namespace new noexcept not not_eq nullptr operator or or_eq "
      "private protected public register reinterpret_cast requires return "
      "short signed sizeof static static_assert static_cast struct switch "
      "template this thread_local throw true try typedef typeid typename "
      "union unsigned using virtual void volatile wchar_t while xor xor_eq "
      "override final");
}

void Editor::InitJavaStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme) {
  InitCppLikeStyle(
      ctrl, theme,
      "abstract assert boolean break byte case catch char class const "
      "continue default do double else enum extends final finally float for "
      "goto if implements import instanceof int interface long native new "
      "package permits private protected public record return sealed short "
      "static strictfp super switch synchronized this throw throws transient "
      "try var void volatile while yield true false null");
}

namespace {
const char *kJavaScriptKeywords =
    "async await break case catch class const continue debugger default "
    "delete do else export extends false finally for function if import in "
    "instanceof let new null of return static super switch this throw true "
    "try typeof undefined var void while with yield";
} // namespace

void Editor::InitJavaScriptStyle(wxStyledTextCtrl *ctrl,
                                 const wxTerminalTheme &theme) {
  InitCppLikeStyle(ctrl, theme, kJavaScriptKeywords);
}

void Editor::InitTypeScriptStyle(wxStyledTextCtrl *ctrl,
                                 const wxTerminalTheme &theme) {
  // TypeScript is JavaScript plus these.
  static const std::string keywords =
      std::string(kJavaScriptKeywords) +
      " abstract any as asserts bigint boolean constructor declare enum "
      "implements infer interface is keyof module namespace never number "
      "object override private protected public readonly require satisfies "
      "string symbol type unique unknown";
  InitCppLikeStyle(ctrl, theme, keywords.c_str());
}

void Editor::InitCppLikeStyle(wxStyledTextCtrl *ctrl,
                              const wxTerminalTheme &theme,
                              const char *keywords) {
  ctrl->SetLexer(wxSTC_LEX_CPP);
  // The code of a #if that the lexer can not decide (a macro it does not know)
  // is coloured like the rest: with the default it is shown as inactive code,
  // and the styles of that are not set.
  ctrl->SetProperty("lexer.cpp.track.preprocessor", "0");

  // Primary keywords.
  ctrl->SetKeyWords(0, keywords);

  AddProperty(ctrl, wxSTC_C_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_C_COMMENT, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_C_COMMENTLINE, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_C_COMMENTDOC, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_C_COMMENTLINEDOC, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_C_COMMENTDOCKEYWORD, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_C_COMMENTDOCKEYWORDERROR, theme.bg, theme.red);
  AddProperty(ctrl, wxSTC_C_NUMBER, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_C_WORD, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_C_WORD2, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_C_STRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_C_STRINGEOL, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_C_STRINGRAW, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_C_CHARACTER, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_C_HASHQUOTEDSTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_C_VERBATIM, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_C_ESCAPESEQUENCE, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_C_PREPROCESSOR, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_C_PREPROCESSORCOMMENT, theme.bg,
              CommentColour(theme));
  AddProperty(ctrl, wxSTC_C_PREPROCESSORCOMMENTDOC, theme.bg,
              CommentColour(theme));
  AddProperty(ctrl, wxSTC_C_OPERATOR, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_C_IDENTIFIER, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_C_UUID, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_C_REGEX, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_C_USERLITERAL, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_C_TASKMARKER, theme.bg, theme.brightYellow);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitJsonStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_JSON);

  // JSON literal keywords.
  ctrl->SetKeyWords(0, "true false null");

  AddProperty(ctrl, wxSTC_JSON_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_JSON_NUMBER, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_JSON_STRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_JSON_STRINGEOL, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_JSON_PROPERTYNAME, theme.bg, theme.brightBlue);
  AddProperty(ctrl, wxSTC_JSON_ESCAPESEQUENCE, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_JSON_LINECOMMENT, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_JSON_BLOCKCOMMENT, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_JSON_OPERATOR, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_JSON_URI, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_JSON_COMPACTIRI, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_JSON_KEYWORD, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_JSON_LDKEYWORD, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_JSON_ERROR, theme.bg, theme.red);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitCMakeStyle(wxStyledTextCtrl *ctrl,
                            const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_CMAKE);

  // 0: commands, 1: parameters, 2: user-defined commands.
  ctrl->SetKeyWords(
      0, "add_compile_definitions add_compile_options add_custom_command "
         "add_custom_target add_definitions add_dependencies add_executable "
         "add_library add_link_options add_subdirectory add_test "
         "cmake_minimum_required cmake_parse_arguments cmake_policy "
         "configure_file define_property enable_language enable_testing "
         "execute_process export file find_file find_library find_package "
         "find_path find_program function endfunction get_cmake_property "
         "get_directory_property get_filename_component get_property "
         "get_target_property include include_directories include_guard "
         "install link_directories link_libraries list macro endmacro "
         "mark_as_advanced math message option project return "
         "separate_arguments set set_directory_properties set_property "
         "set_target_properties set_tests_properties source_group string "
         "target_compile_definitions target_compile_features "
         "target_compile_options target_include_directories "
         "target_link_directories target_link_libraries target_link_options "
         "target_precompile_headers target_sources try_compile try_run unset");
  ctrl->SetKeyWords(
      1, "PUBLIC PRIVATE INTERFACE REQUIRED COMPONENTS OPTIONAL QUIET EXACT "
         "STATIC SHARED MODULE OBJECT ALIAS IMPORTED GLOBAL FORCE CACHE "
         "STRING BOOL PATH FILEPATH INTERNAL ON OFF TRUE FALSE YES NO NOT AND "
         "OR STREQUAL EQUAL LESS GREATER MATCHES DEFINED EXISTS COMMAND "
         "TARGET POLICY IN_LIST VERSION_LESS VERSION_GREATER VERSION_EQUAL "
         "APPEND PREPEND REMOVE_ITEM REMOVE_DUPLICATES GLOB GLOB_RECURSE "
         "REPLACE REGEX SUBSTRING TOLOWER TOUPPER LENGTH FIND PROPERTY "
         "PROPERTIES DESTINATION TARGETS FILES DIRECTORY RUNTIME LIBRARY "
         "ARCHIVE WORKING_DIRECTORY DEPENDS COMMENT VERBATIM");

  AddProperty(ctrl, wxSTC_CMAKE_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_CMAKE_COMMENT, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_CMAKE_STRINGDQ, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_CMAKE_STRINGLQ, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_CMAKE_STRINGRQ, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_CMAKE_COMMANDS, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_CMAKE_PARAMETERS, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_CMAKE_VARIABLE, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_CMAKE_USERDEFINED, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_CMAKE_WHILEDEF, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_CMAKE_FOREACHDEF, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_CMAKE_IFDEFINEDEF, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_CMAKE_MACRODEF, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_CMAKE_STRINGVAR, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_CMAKE_NUMBER, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitBashStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_BASH);

  ctrl->SetKeyWords(
      0, "if then elif else fi for while until do done case esac in function "
         "select time return exit break continue local export readonly "
         "declare typeset unset shift source alias unalias echo printf read "
         "cd pwd test eval exec set trap wait kill true false let getopts "
         "umask ulimit type command builtin");

  AddProperty(ctrl, wxSTC_SH_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_SH_ERROR, theme.bg, theme.red);
  AddProperty(ctrl, wxSTC_SH_COMMENTLINE, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_SH_NUMBER, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_SH_WORD, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_SH_STRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_SH_CHARACTER, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_SH_OPERATOR, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_SH_IDENTIFIER, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_SH_SCALAR, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_SH_PARAM, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_SH_BACKTICKS, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_SH_HERE_DELIM, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_SH_HERE_Q, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitMarkdownStyle(wxStyledTextCtrl *ctrl,
                               const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_MARKDOWN);

  AddProperty(ctrl, wxSTC_MARKDOWN_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_MARKDOWN_LINE_BEGIN, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_MARKDOWN_PRECHAR, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_MARKDOWN_STRONG1, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_MARKDOWN_STRONG2, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_MARKDOWN_EM1, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_MARKDOWN_EM2, theme.bg, theme.fg);
  for (int style : {wxSTC_MARKDOWN_HEADER1, wxSTC_MARKDOWN_HEADER2,
                    wxSTC_MARKDOWN_HEADER3, wxSTC_MARKDOWN_HEADER4,
                    wxSTC_MARKDOWN_HEADER5, wxSTC_MARKDOWN_HEADER6}) {
    AddProperty(ctrl, style, theme.bg, theme.brightBlue);
    ctrl->StyleSetBold(style, true);
  }
  ctrl->StyleSetBold(wxSTC_MARKDOWN_STRONG1, true);
  ctrl->StyleSetBold(wxSTC_MARKDOWN_STRONG2, true);
  ctrl->StyleSetItalic(wxSTC_MARKDOWN_EM1, true);
  ctrl->StyleSetItalic(wxSTC_MARKDOWN_EM2, true);
  AddProperty(ctrl, wxSTC_MARKDOWN_ULIST_ITEM, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_MARKDOWN_OLIST_ITEM, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_MARKDOWN_BLOCKQUOTE, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_MARKDOWN_STRIKEOUT, theme.bg, theme.brightBlack);
  AddProperty(ctrl, wxSTC_MARKDOWN_HRULE, theme.bg, theme.brightBlack);
  AddProperty(ctrl, wxSTC_MARKDOWN_LINK, theme.bg, theme.blue);
  ctrl->StyleSetUnderline(wxSTC_MARKDOWN_LINK, true);
  AddProperty(ctrl, wxSTC_MARKDOWN_CODE, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_MARKDOWN_CODE2, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_MARKDOWN_CODEBK, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitXmlStyle(wxStyledTextCtrl *ctrl,
                          const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_XML);
  InitMarkupColours(ctrl, theme);
}

void Editor::InitMarkupColours(wxStyledTextCtrl *ctrl,
                               const wxTerminalTheme &theme) {
  AddProperty(ctrl, wxSTC_H_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_H_TAG, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_H_TAGEND, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_H_TAGUNKNOWN, theme.bg, theme.red);
  AddProperty(ctrl, wxSTC_H_ATTRIBUTE, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_H_ATTRIBUTEUNKNOWN, theme.bg, theme.red);
  InitMarkupValueColours(ctrl, theme);
}

void Editor::InitMarkupValueColours(wxStyledTextCtrl *ctrl,
                                    const wxTerminalTheme &theme) {
  AddProperty(ctrl, wxSTC_H_NUMBER, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_H_DOUBLESTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_H_SINGLESTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_H_VALUE, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_H_OTHER, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_H_COMMENT, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_H_ENTITY, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_H_QUESTION, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_H_XMLSTART, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_H_XMLEND, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_H_CDATA, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitHtmlStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_HTML);
  // The tags and the attributes are not listed: every one is known (a custom
  // element is a tag too), so they have the colours of the known ones.
  ctrl->SetKeyWords(1, kJavaScriptKeywords);
  InitMarkupColours(ctrl, theme);
  AddProperty(ctrl, wxSTC_H_TAGUNKNOWN, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_H_ATTRIBUTEUNKNOWN, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_H_SGML_DEFAULT, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_H_SGML_COMMAND, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_H_SGML_1ST_PARAM, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_H_SGML_DOUBLESTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_H_SGML_SIMPLESTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_H_SGML_COMMENT, theme.bg, CommentColour(theme));
  InitHtmlScriptColours(ctrl, theme);
}

void Editor::InitHtmlScriptColours(wxStyledTextCtrl *ctrl,
                                   const wxTerminalTheme &theme) {
  AddProperty(ctrl, wxSTC_HJ_START, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_HJ_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_HJ_COMMENT, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_HJ_COMMENTLINE, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_HJ_COMMENTDOC, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_HJ_NUMBER, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_HJ_WORD, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_HJ_KEYWORD, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_HJ_DOUBLESTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_HJ_SINGLESTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_HJ_SYMBOLS, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_HJ_STRINGEOL, theme.bg, theme.red);
  AddProperty(ctrl, wxSTC_HJ_REGEX, theme.bg, theme.red);
  AddProperty(ctrl, wxSTC_HJ_TEMPLATELITERAL, theme.bg, theme.yellow);
}

namespace {
const char *kCssProperties =
    "align-content align-items align-self animation animation-delay "
    "animation-direction animation-duration animation-fill-mode "
    "animation-iteration-count animation-name animation-play-state "
    "animation-timing-function appearance aspect-ratio backdrop-filter "
    "background background-attachment background-blend-mode "
    "background-clip background-color background-image background-origin "
    "background-position background-repeat background-size border "
    "border-bottom border-bottom-color border-bottom-left-radius "
    "border-bottom-right-radius border-bottom-style border-bottom-width "
    "border-collapse border-color border-image border-left "
    "border-left-color border-left-style border-left-width border-radius "
    "border-right border-right-color border-right-style "
    "border-right-width border-spacing border-style border-top "
    "border-top-color border-top-left-radius border-top-right-radius "
    "border-top-style border-top-width border-width bottom box-shadow "
    "box-sizing caption-side caret-color clear clip clip-path color "
    "column-count column-gap column-rule columns content counter-increment "
    "counter-reset cursor direction display empty-cells filter flex "
    "flex-basis flex-direction flex-flow flex-grow flex-shrink flex-wrap "
    "float font font-family font-feature-settings font-kerning font-size "
    "font-size-adjust font-stretch font-style font-variant font-weight "
    "gap grid grid-area grid-auto-columns grid-auto-flow grid-auto-rows "
    "grid-column grid-column-end grid-column-start grid-gap grid-row "
    "grid-row-end grid-row-start grid-template grid-template-areas "
    "grid-template-columns grid-template-rows height hyphens "
    "image-rendering inset isolation justify-content justify-items "
    "justify-self left letter-spacing line-height list-style "
    "list-style-image list-style-position list-style-type margin "
    "margin-bottom margin-left margin-right margin-top mask max-height "
    "max-width min-height min-width mix-blend-mode object-fit "
    "object-position opacity order orphans outline outline-color "
    "outline-offset outline-style outline-width overflow overflow-wrap "
    "overflow-x overflow-y padding padding-bottom padding-left "
    "padding-right padding-top page-break-after page-break-before "
    "page-break-inside perspective place-content place-items place-self "
    "pointer-events position quotes resize right rotate row-gap scale "
    "scroll-behavior scroll-snap-type table-layout text-align "
    "text-decoration text-decoration-color text-decoration-line "
    "text-decoration-style text-indent text-overflow text-shadow "
    "text-transform top transform transform-origin transition "
    "transition-delay transition-duration transition-property "
    "transition-timing-function translate unicode-bidi user-select "
    "vertical-align visibility white-space widows width will-change "
    "word-break word-spacing word-wrap writing-mode z-index";
const char *kCssPseudoClasses =
    "active any-link checked default disabled empty enabled first "
    "first-child first-of-type focus focus-visible focus-within fullscreen "
    "has host hover in-range indeterminate invalid is lang last-child "
    "last-of-type left link not nth-child nth-last-child "
    "nth-last-of-type nth-of-type only-child only-of-type optional "
    "out-of-range read-only read-write required right root scope target "
    "valid visited where";
const char *kCssPseudoElements =
    "after backdrop before cue first-letter first-line marker "
    "placeholder selection slotted";
} // namespace

void Editor::InitCssStyle(wxStyledTextCtrl *ctrl,
                          const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_CSS);
  // The properties, the pseudo-classes and the pseudo-elements. The ones that
  // are not here are coloured like the known ones (see InitCssColours()).
  ctrl->SetKeyWords(0, kCssProperties);
  ctrl->SetKeyWords(1, kCssPseudoClasses);
  ctrl->SetKeyWords(4, kCssPseudoElements);
  InitCssColours(ctrl, theme);
}

void Editor::InitCssColours(wxStyledTextCtrl *ctrl,
                            const wxTerminalTheme &theme) {
  AddProperty(ctrl, wxSTC_CSS_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_CSS_TAG, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_CSS_CLASS, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_CSS_ID, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_CSS_PSEUDOCLASS, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_CSS_UNKNOWN_PSEUDOCLASS, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_CSS_PSEUDOELEMENT, theme.bg, theme.cyan);
  InitCssValueColours(ctrl, theme);
}

void Editor::InitCssValueColours(wxStyledTextCtrl *ctrl,
                                 const wxTerminalTheme &theme) {
  AddProperty(ctrl, wxSTC_CSS_OPERATOR, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_CSS_IDENTIFIER, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_CSS_UNKNOWN_IDENTIFIER, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_CSS_VALUE, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_CSS_COMMENT, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_CSS_IMPORTANT, theme.bg, theme.red);
  AddProperty(ctrl, wxSTC_CSS_DIRECTIVE, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_CSS_DOUBLESTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_CSS_SINGLESTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_CSS_ATTRIBUTE, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_CSS_VARIABLE, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_CSS_GROUP_RULE, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_STYLE_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitRubyStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_RUBY);

  ctrl->SetKeyWords(
      0, "BEGIN END __FILE__ __LINE__ alias and attr_accessor attr_reader "
         "attr_writer begin break case class def defined? do else elsif end "
         "ensure extend false for if in include lambda module next nil not or "
         "private protected proc public raise redo require require_relative "
         "rescue retry return self super then true undef unless until when "
         "while yield");

  AddProperty(ctrl, wxSTC_RB_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_RB_ERROR, theme.bg, theme.red);
  AddProperty(ctrl, wxSTC_RB_COMMENTLINE, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_RB_POD, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_RB_DATASECTION, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_RB_NUMBER, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_RB_WORD, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_RB_WORD_DEMOTED, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_RB_CLASSNAME, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_RB_MODULE_NAME, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_RB_DEFNAME, theme.bg, theme.brightBlue);
  AddProperty(ctrl, wxSTC_RB_OPERATOR, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_RB_IDENTIFIER, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_RB_GLOBAL, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_RB_SYMBOL, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_RB_INSTANCE_VAR, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_RB_CLASS_VAR, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_RB_STDIN, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_RB_STDOUT, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_RB_STDERR, theme.bg, theme.cyan);
  for (int style : {wxSTC_RB_STRING, wxSTC_RB_CHARACTER, wxSTC_RB_REGEX,
                    wxSTC_RB_BACKTICKS, wxSTC_RB_HERE_DELIM, wxSTC_RB_HERE_Q,
                    wxSTC_RB_HERE_QQ, wxSTC_RB_HERE_QX, wxSTC_RB_STRING_Q,
                    wxSTC_RB_STRING_QQ, wxSTC_RB_STRING_QX, wxSTC_RB_STRING_QR,
                    wxSTC_RB_STRING_QW, wxSTC_RB_STRING_W, wxSTC_RB_STRING_I,
                    wxSTC_RB_STRING_QI, wxSTC_RB_STRING_QS}) {
    AddProperty(ctrl, style, theme.bg, theme.yellow);
  }
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitPythonStyle(wxStyledTextCtrl *ctrl,
                             const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_PYTHON);

  // 0: keywords, 1: builtins / highlighted identifiers.
  ctrl->SetKeyWords(
      0, "False None True and as assert async await break class continue def "
         "del elif else except finally for from global if import in is "
         "lambda nonlocal not or pass raise return try while with yield "
         "match case");
  ctrl->SetKeyWords(
      1, "abs all any bool bytes callable chr dict dir enumerate filter float "
         "format frozenset getattr hasattr hash id input int isinstance "
         "issubclass iter len list map max min next object open ord print "
         "range repr reversed round set setattr sorted str sum super tuple "
         "type vars zip self cls Exception ValueError TypeError KeyError");

  AddProperty(ctrl, wxSTC_P_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_P_COMMENTLINE, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_P_COMMENTBLOCK, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_P_NUMBER, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_P_WORD, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_P_WORD2, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_P_CLASSNAME, theme.bg, theme.brightBlue);
  AddProperty(ctrl, wxSTC_P_DEFNAME, theme.bg, theme.brightBlue);
  AddProperty(ctrl, wxSTC_P_DECORATOR, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_P_ATTRIBUTE, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_P_OPERATOR, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_P_IDENTIFIER, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_P_STRINGEOL, theme.bg, theme.red);
  for (int style : {wxSTC_P_STRING, wxSTC_P_CHARACTER, wxSTC_P_TRIPLE,
                    wxSTC_P_TRIPLEDOUBLE, wxSTC_P_FSTRING, wxSTC_P_FCHARACTER,
                    wxSTC_P_FTRIPLE, wxSTC_P_FTRIPLEDOUBLE}) {
    AddProperty(ctrl, style, theme.bg, theme.yellow);
  }
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitMakefileStyle(wxStyledTextCtrl *ctrl,
                               const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_MAKEFILE);

  // Recipe lines must start with a tab, so Tab inserts a real one here.
  ctrl->SetUseTabs(true);

  AddProperty(ctrl, wxSTC_MAKE_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_MAKE_COMMENT, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_MAKE_PREPROCESSOR, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_MAKE_IDENTIFIER, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_MAKE_OPERATOR, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_MAKE_TARGET, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_MAKE_IDEOL, theme.bg, theme.red);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::GotoLine(int line, int column, int length) {
  const int lastLine = std::max(m_ctrl->GetLineCount() - 1, 0);
  const int row = std::clamp(line - 1, 0, lastLine);
  const int start = m_ctrl->PositionFromLine(row);
  const int end = m_ctrl->GetLineEndPosition(row);
  m_ctrl->EnsureVisible(row);
  if (length > 0) {
    // A match: the characters of the line are counted, not its bytes.
    const int from =
        std::min(m_ctrl->PositionRelative(start, std::max(column - 1, 0)), end);
    const int to = std::min(m_ctrl->PositionRelative(from, length), end);
    m_ctrl->SetSelection(from, to);
  } else {
    m_ctrl->GotoPos(std::min(start + std::max(column - 1, 0), end));
  }
  m_ctrl->ChooseCaretX();
  m_ctrl->VerticalCentreCaret();
}

void Editor::SelectWordAtCaret() {
  const int pos = m_ctrl->GetCurrentPos();
  m_ctrl->SetSelection(
      m_ctrl->WordStartPosition(pos, /*onlyWordCharacters=*/true),
      m_ctrl->WordEndPosition(pos, /*onlyWordCharacters=*/true));
}

void Editor::InitBookmarks() {
  m_ctrl->SetMarginMask(kBookmarkMargin, 1 << kBookmarkMarker);
  m_ctrl->SetMarginWidth(kBookmarkMargin, m_ctrl->FromDIP(14));
  m_ctrl->MarkerDefine(kBookmarkMarker, wxSTC_MARK_BOOKMARK);
  m_ctrl->MarkerSetForeground(kBookmarkMarker, m_theme.bg);
  m_ctrl->MarkerSetBackground(kBookmarkMarker, IsDarkColour(m_theme.bg)
                                                   ? m_theme.brightMagenta
                                                   : m_theme.magenta);
}

void Editor::UpdateLineNumberMargin(wxStyledTextCtrl *ctrl) {
  ctrl->SetMarginWidth(kSeparatorMargin, 1);
  // Wide enough for the largest line number, with a minimum so the margin does
  // not jitter while a small file is edited.
  const int digits = std::max<int>(
      3, static_cast<int>(std::to_string(ctrl->GetLineCount()).length()));
  ctrl->SetMarginWidth(kLineNumberMargin,
                       ctrl->TextWidth(wxSTC_STYLE_LINENUMBER,
                                       wxString(wxUniChar('9'), digits + 1)));
}

void Editor::ToggleBookmark() {
  const int line = m_ctrl->LineFromPosition(m_ctrl->GetCurrentPos());
  if (m_ctrl->MarkerGet(line) & (1 << kBookmarkMarker)) {
    m_ctrl->MarkerDelete(line, kBookmarkMarker);
  } else {
    m_ctrl->MarkerAdd(line, kBookmarkMarker);
  }
}

bool Editor::GotoBookmark(bool forward) {
  const int mask = 1 << kBookmarkMarker;
  const int lines = m_ctrl->GetLineCount();
  const int line = m_ctrl->LineFromPosition(m_ctrl->GetCurrentPos());
  int found = wxNOT_FOUND;
  if (forward) {
    found = m_ctrl->MarkerNext(line + 1, mask);
    if (found == wxNOT_FOUND) {
      found = m_ctrl->MarkerNext(0, mask); // Wrap around
    }
  } else {
    found = line > 0 ? m_ctrl->MarkerPrevious(line - 1, mask) : wxNOT_FOUND;
    if (found == wxNOT_FOUND) {
      found = m_ctrl->MarkerPrevious(lines - 1, mask); // Wrap around
    }
  }
  if (found == wxNOT_FOUND) {
    return false;
  }
  m_ctrl->EnsureVisible(found); // Unfold it
  m_ctrl->GotoLine(found);
  m_ctrl->ChooseCaretX();
  m_ctrl->VerticalCentreCaret();
  return true;
}

void Editor::ClearBookmarks() { m_ctrl->MarkerDeleteAll(kBookmarkMarker); }

bool Editor::HasBookmarks() const {
  return m_ctrl->MarkerNext(0, 1 << kBookmarkMarker) != wxNOT_FOUND;
}

std::vector<int> Editor::GetBookmarks() const {
  std::vector<int> lines;
  const int mask = 1 << kBookmarkMarker;
  for (int line = m_ctrl->MarkerNext(0, mask); line != wxNOT_FOUND;
       line = m_ctrl->MarkerNext(line + 1, mask)) {
    lines.push_back(line);
  }
  return lines;
}

void Editor::SetBookmarks(const std::vector<int> &lines) {
  ClearBookmarks();
  const int count = m_ctrl->GetLineCount();
  for (const int line : lines) {
    if (line >= 0 && line < count) {
      m_ctrl->MarkerAdd(line, kBookmarkMarker);
    }
  }
}

void Editor::UpdateLineNumbers() {
  if (AppManager::Get().GetPrefs().showLineNumbers) {
    UpdateLineNumberMargin(m_ctrl);
  } else {
    m_ctrl->SetMarginWidth(kLineNumberMargin, 0);
    m_ctrl->SetMarginWidth(kSeparatorMargin, 1);
  }
}

void Editor::SetSemanticWords(const LspSemanticWords &words) {
  m_semanticWords = words;
  ApplySemanticWords();
}

void Editor::ApplySemanticWords() {
  switch (m_lang) {
  case EditorLang::kCxx:
  case EditorLang::kGo:
    ApplySemanticWordsCppLexer();
    break;
  case EditorLang::kRust:
    ApplySemanticWordsRust();
    break;
  case EditorLang::kPython:
    ApplySemanticWordsPython();
    break;
  case EditorLang::kPhp:
    ApplySemanticWordsPhp();
    break;
  default:
    break;
  }
}

wxString Editor::GetSemanticWordsText(LspSemanticType type) const {
  wxString joined;
  if (const auto it = m_semanticWords.find(type); it != m_semanticWords.end()) {
    for (const wxString &word : it->second) {
      joined << word << " ";
    }
  }
  return joined;
}

namespace {
wxColour GetClassColour(const wxTerminalTheme &theme) {
  return theme.IsDark() ? theme.yellow : theme.yellow.ChangeLightness(80);
}
wxColour GetVariableColour(const wxTerminalTheme &theme) { return theme.red; }
wxColour GetFunctionColour(const wxTerminalTheme &theme) { return theme.blue; }
} // namespace

void Editor::ApplySemanticWordsCppLexer() {
  // The sets of the C++ lexer: 1 is "secondary" (wxSTC_C_WORD2, already
  // styled), 3 is the global classes.
  m_ctrl->SetKeyWords(1, GetSemanticWordsText(LspSemanticType::kFunction));
  m_ctrl->SetKeyWords(3, GetSemanticWordsText(LspSemanticType::kClass));
  AddProperty(m_ctrl, wxSTC_C_WORD2, m_theme.bg, GetFunctionColour(m_theme));
  AddProperty(m_ctrl, wxSTC_C_GLOBALCLASS, m_theme.bg, GetClassColour(m_theme));

  // The variables: a style of their own, under the identifiers.
  m_ctrl->FreeSubStyles();
  const int variables = m_ctrl->AllocateSubStyles(wxSTC_C_IDENTIFIER, 1);
  if (variables >= 0) {
    m_ctrl->SetIdentifiers(variables,
                           GetSemanticWordsText(LspSemanticType::kVariable));
    AddProperty(m_ctrl, variables, m_theme.bg, GetVariableColour(m_theme));
  }
  // The lexer reads the words again.
  m_ctrl->Colourise(0, -1);
}

void Editor::ApplySemanticWordsRust() {
  // The sets 0 to 2 are the keywords and the types that the editor has (see
  // InitRustStyle()); 3 to 5 are for the words of the language server.
  m_ctrl->SetKeyWords(3, GetSemanticWordsText(LspSemanticType::kClass));
  m_ctrl->SetKeyWords(4, GetSemanticWordsText(LspSemanticType::kFunction));
  m_ctrl->SetKeyWords(5, GetSemanticWordsText(LspSemanticType::kVariable));
  AddProperty(m_ctrl, wxSTC_RUST_WORD4, m_theme.bg, GetClassColour(m_theme));
  AddProperty(m_ctrl, wxSTC_RUST_WORD5, m_theme.bg, GetFunctionColour(m_theme));
  AddProperty(m_ctrl, wxSTC_RUST_WORD6, m_theme.bg, GetVariableColour(m_theme));
  m_ctrl->Colourise(0, -1);
}

void Editor::ApplySemanticWordsPython() {
  // A substyle of the identifiers for each kind (the keywords and the
  // builtins of InitPythonStyle() come first).
  m_ctrl->FreeSubStyles();
  const int first = m_ctrl->AllocateSubStyles(wxSTC_P_IDENTIFIER, 3);
  if (first >= 0) {
    m_ctrl->SetIdentifiers(first,
                           GetSemanticWordsText(LspSemanticType::kFunction));
    m_ctrl->SetIdentifiers(first + 1,
                           GetSemanticWordsText(LspSemanticType::kClass));
    m_ctrl->SetIdentifiers(first + 2,
                           GetSemanticWordsText(LspSemanticType::kVariable));
    AddProperty(m_ctrl, first, m_theme.bg, GetFunctionColour(m_theme));
    AddProperty(m_ctrl, first + 1, m_theme.bg, GetClassColour(m_theme));
    AddProperty(m_ctrl, first + 2, m_theme.bg, GetVariableColour(m_theme));
  }
  m_ctrl->Colourise(0, -1);
}

void Editor::ApplySemanticWordsPhp() {
  // A substyle of the keywords for each kind: a word that is not a keyword
  // takes it (the variables, `$name`, have their own style in the lexer).
  m_ctrl->FreeSubStyles();
  const int first = m_ctrl->AllocateSubStyles(wxSTC_HPHP_WORD, 2);
  if (first >= 0) {
    // The lexer looks a word up in lower case (PHP names are case insensitive),
    // so the words are given in lower case.
    m_ctrl->SetIdentifiers(
        first, GetSemanticWordsText(LspSemanticType::kFunction).Lower());
    m_ctrl->SetIdentifiers(
        first + 1, GetSemanticWordsText(LspSemanticType::kClass).Lower());
    AddProperty(m_ctrl, first, m_theme.bg, GetFunctionColour(m_theme));
    AddProperty(m_ctrl, first + 1, m_theme.bg, GetClassColour(m_theme));
  }
  m_ctrl->Colourise(0, -1);
}

void Editor::OnModified(wxStyledTextEvent &event) {
  event.Skip();
  // Only the text: a style that is set (the colours of a language server) is a
  // modification too, and must not count.
  if ((event.GetModificationType() &
       (wxSTC_MOD_INSERTTEXT | wxSTC_MOD_DELETETEXT)) != 0) {
    ++m_changeCounter;
  }
  // Only a change in the number of lines can change the margin width.
  if (event.GetLinesAdded() != 0) {
    UpdateLineNumbers();
  }
  if ((event.GetModificationType() & wxSTC_MOD_CONTAINER) != 0) {
    OnFormatMark(event.GetToken());
  }
}

void Editor::OnUpdateUI(wxStyledTextEvent &event) {
  event.Skip();
  // The selection, the text or the lines that are shown changed: the words are
  // marked again when the application is idle (see OnIdle()).
  m_wordsDirty = true;
  // The event also comes when nothing moved (an idle editor gets it too).
  const int pos = m_ctrl->GetCurrentPos();
  if (m_lastUpdatePosition != pos) {
    m_lastUpdatePosition = pos;
    UpdateStatusText(pos);
    // Not matched now: a caret that moves fast (a key held down) would match
    // the braces for each line it passes. The timer starts again at each move,
    // so the braces are matched once the caret has been still for
    // kBraceDelayMs.
    m_braceTimer.Stop();
    m_braceTimer.StartOnce(kBraceDelayMs);
  }
}

void Editor::OnBraceTimer(wxTimerEvent &) { DoBraceMatching(); }

void Editor::UpdateStatusText(int pos) {
  wxString text =
      wxString::Format(_("Ln %d, Col %d"), m_ctrl->LineFromPosition(pos) + 1,
                       m_ctrl->GetColumn(pos) + 1);
  const int from = m_ctrl->GetSelectionStart();
  const int to = m_ctrl->GetSelectionEnd();
  if (from != to) {
    // Characters, not bytes: the text is UTF-8.
    text << wxString::Format(_(" (%d selected)"),
                             m_ctrl->CountCharacters(from, to));
  }
  // Use "CallAfter" to avoid latency lags
  GetMainFrame()->CallAfter(&MainFrame::SetEditorStatus, text);
}

void Editor::SetWrapLines(bool wrap) {
  m_ctrl->SetWrapMode(wrap ? wxSTC_WRAP_WORD : wxSTC_WRAP_NONE);
}

void Editor::SetTheme(const wxTerminalTheme &theme) {
  m_theme = theme;
  // The indentation stays as it is (it may have been converted).
  const IndentStyle indent{UsesTabs(), GetIndentSize()};
  InitEditor();
  SetIndentStyle(indent);
}

void Editor::SetEditorLanguage(EditorLang lang) {
  m_lang = lang;
  InitEditor();
}

void Editor::InitRustStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_RUST);

  // Keywords, then the primitive types, then the common std types.
  ctrl->SetKeyWords(
      0, "as async await break const continue crate dyn else enum extern "
         "false fn for if impl in let loop match mod move mut pub ref return "
         "self Self static struct super trait true type union unsafe use "
         "where while abstract become box do final macro override priv "
         "try typeof unsized virtual yield");
  ctrl->SetKeyWords(
      1, "bool char str i8 i16 i32 i64 i128 isize u8 u16 u32 u64 u128 usize "
         "f32 f64");
  ctrl->SetKeyWords(
      2, "Option Some None Result Ok Err Vec String Box Rc Arc RefCell Cell "
         "HashMap HashSet BTreeMap BTreeSet VecDeque Cow Mutex RwLock");

  AddProperty(ctrl, wxSTC_RUST_DEFAULT, theme.bg, theme.fg);
  for (int style : {wxSTC_RUST_COMMENTBLOCK, wxSTC_RUST_COMMENTLINE,
                    wxSTC_RUST_COMMENTBLOCKDOC, wxSTC_RUST_COMMENTLINEDOC}) {
    AddProperty(ctrl, style, theme.bg, CommentColour(theme));
  }
  AddProperty(ctrl, wxSTC_RUST_NUMBER, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_RUST_WORD, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_RUST_WORD2, theme.bg, theme.blue);
  AddProperty(ctrl, wxSTC_RUST_WORD3, theme.bg, theme.blue);
  for (int style :
       {wxSTC_RUST_STRING, wxSTC_RUST_STRINGR, wxSTC_RUST_CHARACTER,
        wxSTC_RUST_BYTESTRING, wxSTC_RUST_BYTESTRINGR, wxSTC_RUST_BYTECHARACTER,
        wxSTC_RUST_CSTRING, wxSTC_RUST_CSTRINGR}) {
    AddProperty(ctrl, style, theme.bg, theme.yellow);
  }
  AddProperty(ctrl, wxSTC_RUST_OPERATOR, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_RUST_IDENTIFIER, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_RUST_LIFETIME, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_RUST_MACRO, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_RUST_LEXERROR, theme.bg, theme.red);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitGoStyle(wxStyledTextCtrl *ctrl, const wxTerminalTheme &theme) {
  // The C++ lexer has what Go needs (comments, strings, raw strings with
  // backticks): the keywords, the predeclared types and the constants.
  InitCppLikeStyle(
      ctrl, theme,
      "break case chan const continue default defer else fallthrough for func "
      "go goto if import interface map package range return select struct "
      "switch type var true false nil iota any bool byte comparable complex64 "
      "complex128 error float32 float64 int int8 int16 int32 int64 rune string "
      "uint uint8 uint16 uint32 uint64 uintptr");
  // A string in backticks (raw, over several lines) is a string of its own.
  ctrl->SetProperty("lexer.cpp.backquoted.strings", "1");
}

void Editor::InitPhpStyle(wxStyledTextCtrl *ctrl,
                          const wxTerminalTheme &theme) {
  // The lexer of a file that is PHP from its first character (no HTML around
  // it, `<?php` is understood too).
  ctrl->SetLexer(wxSTC_LEX_PHPSCRIPT);

  // The only set that this lexer reads is the fifth (the ones before it are
  // for the other languages of an HTML page).
  ctrl->SetKeyWords(
      4,
      "abstract and array as break callable case catch class clone const "
      "continue declare default do echo else elseif empty enddeclare endfor "
      "endforeach endif endswitch endwhile enum extends final finally fn for "
      "foreach function global goto if implements include include_once "
      "instanceof insteadof interface isset list match namespace new or "
      "print private protected public readonly require require_once return "
      "static switch throw trait try unset use var while xor yield true "
      "false null self parent");

  AddProperty(ctrl, wxSTC_HPHP_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_HPHP_HSTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_HPHP_SIMPLESTRING, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_HPHP_WORD, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_HPHP_NUMBER, theme.bg, theme.green);
  AddProperty(ctrl, wxSTC_HPHP_VARIABLE, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_HPHP_COMMENT, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_HPHP_COMMENTLINE, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_HPHP_HSTRING_VARIABLE, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_HPHP_OPERATOR, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_HPHP_COMPLEX_VARIABLE, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::InitDiffStyle(wxStyledTextCtrl *ctrl,
                           const wxTerminalTheme &theme) {
  ctrl->SetLexer(wxSTC_LEX_DIFF);

  // A line that was added or deleted has a light background that covers the
  // whole line (up to the right edge), and a text of the same colour. The
  // background is the colour of the theme mixed into its background, so that
  // it fits a dark and a light theme.
  const wxColour addedBg = Mix(theme.bg, theme.green, 0.22);
  const wxColour deletedBg = Mix(theme.bg, theme.red, 0.22);
  const wxColour addedFg = EnsureContrast(theme.green, addedBg, 4.0);
  const wxColour deletedFg = EnsureContrast(theme.red, deletedBg, 4.0);
  // The lexer looks at the first two characters of a line, for a diff of a
  // diff: "++", "+-", "-+" and "--" have styles of their own. Here the first
  // character is the mark of git, and the second one is the text of the line
  // ("+- [x] item" is an added line that starts with "-"). So the first
  // character decides the colour.
  for (int style :
       {wxSTC_DIFF_ADDED, wxSTC_DIFF_PATCH_ADD, wxSTC_DIFF_PATCH_DELETE}) {
    AddProperty(ctrl, style, addedBg, addedFg);
    ctrl->StyleSetEOLFilled(style, true);
  }
  for (int style : {wxSTC_DIFF_DELETED, wxSTC_DIFF_REMOVED_PATCH_ADD,
                    wxSTC_DIFF_REMOVED_PATCH_DELETE}) {
    AddProperty(ctrl, style, deletedBg, deletedFg);
    ctrl->StyleSetEOLFilled(style, true);
  }

  AddProperty(ctrl, wxSTC_DIFF_DEFAULT, theme.bg, theme.fg);
  AddProperty(ctrl, wxSTC_DIFF_COMMENT, theme.bg, CommentColour(theme));
  AddProperty(ctrl, wxSTC_DIFF_COMMAND, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_DIFF_HEADER, theme.bg, theme.cyan);
  AddProperty(ctrl, wxSTC_DIFF_POSITION, theme.bg, theme.magenta);
  AddProperty(ctrl, wxSTC_DIFF_CHANGED, theme.bg, theme.yellow);
  AddProperty(ctrl, wxSTC_STYLE_LINENUMBER, theme.bg, LineNumberColour(theme));
  AddProperty(ctrl, wxSTC_STYLE_INDENTGUIDE, theme.bg, theme.black);
}

void Editor::ApplyOptions(wxStyledTextCtrl *ctrl) {
  const auto &prefs = AppManager::Get().GetPrefs();
  // The guides are drawn only when the option is on. All of them have the
  // colour of the background, but the highlighted one (see DoBraceMatching()).
  ctrl->SetIndentationGuides(prefs.highlightIndentLines ? wxSTC_IV_LOOKBOTH
                                                        : wxSTC_IV_NONE);
  // The whitespace of the indentation only: not the spaces between words.
  ctrl->SetViewWhiteSpace(prefs.showIndentWhitespace
                              ? wxSTC_WS_VISIBLEONLYININDENT
                              : wxSTC_WS_INVISIBLE);
}

int Editor::GetDefaultIndentSize(EditorLang lang) {
  switch (lang) {
  case EditorLang::kPython:
    return 4; // PEP 8
  case EditorLang::kMakefile:
    return 8; // The width that a tab has in a terminal
  default:
    return 2;
  }
}

void Editor::ApplyIndent(wxStyledTextCtrl *ctrl, EditorLang lang) {
  // What the text does; the preferences when it says nothing (a new file, a
  // file without an indented line, the width of a tab).
  const auto detected = IndentDetector().Detect(GetIndentSample(ctrl));
  const auto &prefs = AppManager::Get().GetPrefs();
  int size = detected ? detected->size : 0;
  if (size == 0) {
    // No size chosen yet (0): the one of the language.
    size =
        prefs.indentSize != 0 ? prefs.indentSize : GetDefaultIndentSize(lang);
  }
  // Recipe lines of a Makefile must start with a tab.
  ctrl->SetUseTabs(lang == EditorLang::kMakefile ||
                   (detected ? detected->useTabs : prefs.indentWithTabs));
  ctrl->SetTabWidth(size);
  ctrl->SetIndent(size);
}

wxString Editor::GetIndentSample(wxStyledTextCtrl *ctrl) {
  // The start of the file tells enough, and a big file is not read whole.
  constexpr int kSampleLines = 2000;
  const int lines = std::min(ctrl->GetLineCount(), kSampleLines);
  return ctrl->GetTextRange(0, ctrl->PositionFromLine(lines));
}

void Editor::OnOptionsChanged(wxCommandEvent &event) {
  event.Skip();
  ApplyOptions(m_ctrl);
  if (!IndentDetector().Detect(GetIndentSample(m_ctrl))) {
    ApplyIndent(m_ctrl, m_lang); // The default indentation changed
  }
  UpdateLineNumbers(); // Show Line Numbers
  m_wordsDirty = true; // Highlight Word
  // Show the highlights again, or take them off.
  ClearBraceHighlight();
  DoBraceMatching();
}

void Editor::ClearBraceHighlight() {
  if (m_hasBraceHighlight) {
    m_hasBraceHighlight = false;
    m_ctrl->BraceHighlight(wxSTC_INVALID_POSITION, wxSTC_INVALID_POSITION);
    m_ctrl->SetHighlightGuide(0); // The indent guide that was highlighted
  }
}

void Editor::DoBraceMatching() {
  // No highlight when the option is off, or while text is selected.
  if (!AppManager::Get().GetPrefs().highlightBraces ||
      m_ctrl->GetSelectionStart() != m_ctrl->GetSelectionEnd()) {
    ClearBraceHighlight();
    return;
  }

  // The brace at the caret, or else the one before it.
  const auto isBrace = [](int ch) {
    return ch > 0 && std::strchr("<>{}()[]", ch) != nullptr;
  };
  int pos = m_ctrl->GetCurrentPos();
  if (!isBrace(m_ctrl->GetCharAt(pos))) {
    if (pos == 0) {
      ClearBraceHighlight();
      return;
    }
    pos = m_ctrl->PositionBefore(pos);
    if (!isBrace(m_ctrl->GetCharAt(pos))) {
      ClearBraceHighlight();
      return;
    }
  }

  m_hasBraceHighlight = true; // A good or a bad highlight
  int indentCol = 0;
  const int endPos = m_ctrl->BraceMatch(pos);
  if (endPos != wxSTC_INVALID_POSITION) {
    m_ctrl->BraceHighlight(pos, endPos);
    if (m_ctrl->GetIndentationGuides() != 0 && m_ctrl->GetIndent() > 0) {
      // The indent guide of the block, rounded down to a guide column.
      indentCol = std::min(
          m_ctrl->GetLineIndentation(m_ctrl->LineFromPosition(pos)),
          m_ctrl->GetLineIndentation(m_ctrl->LineFromPosition(endPos)));
      indentCol = indentCol / m_ctrl->GetIndent() * m_ctrl->GetIndent();
    }
  } else {
    m_ctrl->BraceBadLight(pos);
  }
  m_ctrl->SetHighlightGuide(indentCol);
}

void Editor::InitMultipleCarets() {
  m_ctrl->SetMultipleSelection(true);
  m_ctrl->SetAdditionalSelectionTyping(true);
  m_ctrl->SetMultiPaste(wxSTC_MULTIPASTE_EACH);
  m_ctrl->SetVirtualSpaceOptions(wxSTC_VS_RECTANGULARSELECTION);
  // The other carets are drawn like the main one, and blink with it.
  m_ctrl->SetAdditionalCaretsVisible(true);
  m_ctrl->SetAdditionalCaretsBlink(true);
  m_ctrl->SetAdditionalCaretForeground(m_theme.fg);
  m_ctrl->SetAdditionalSelAlpha(wxSTC_ALPHA_NOALPHA);
}

void Editor::InitWordHighlight() {
  // A box under the text, in a colour that shows on a dark and a light theme.
  m_ctrl->IndicatorSetStyle(kWordIndicator, wxSTC_INDIC_STRAIGHTBOX);
  m_ctrl->IndicatorSetForeground(kWordIndicator, IsDarkColour(m_theme.bg)
                                                     ? m_theme.brightYellow
                                                     : m_theme.yellow);
  m_ctrl->IndicatorSetAlpha(kWordIndicator, 70);
  m_ctrl->IndicatorSetOutlineAlpha(kWordIndicator, 0);
  m_ctrl->IndicatorSetUnder(kWordIndicator, true);
}

void Editor::InitLink() {
  m_ctrl->IndicatorSetStyle(kLinkIndicator, wxSTC_INDIC_PLAIN);
  m_ctrl->IndicatorSetForeground(kLinkIndicator, IsDarkColour(m_theme.bg)
                                                     ? m_theme.brightBlue
                                                     : m_theme.blue);
}

void Editor::ShowLink(int pos) {
  const int from = m_ctrl->WordStartPosition(pos, /*onlyWordCharacters=*/true);
  const int to = m_ctrl->WordEndPosition(pos, /*onlyWordCharacters=*/true);
  // The mouse moves a lot over the same word: nothing to do then.
  if (from != to && m_ctrl->IndicatorValueAt(kLinkIndicator, from) != 0 &&
      m_ctrl->IndicatorStart(kLinkIndicator, from) == from &&
      m_ctrl->IndicatorEnd(kLinkIndicator, from) == to) {
    return;
  }
  HideLink();
  if (from == to) {
    return;
  }
  m_ctrl->SetIndicatorCurrent(kLinkIndicator);
  m_ctrl->IndicatorFillRange(from, to - from);
  m_ctrl->SetSTCCursor(kHandCursor);
}

void Editor::HideLink() {
  // The cursor tells whether a link is shown (see ShowLink()).
  if (m_ctrl->GetSTCCursor() != kHandCursor) {
    return;
  }
  m_ctrl->SetIndicatorCurrent(kLinkIndicator);
  m_ctrl->IndicatorClearRange(0, m_ctrl->GetLength());
  m_ctrl->SetSTCCursor(wxSTC_CURSORNORMAL);
}

void Editor::OnIdle(wxIdleEvent &event) {
  event.Skip();
  if (m_wordsDirty) {
    m_wordsDirty = false;
    HighlightWords();
  }
}

void Editor::HighlightWords() {
  m_ctrl->SetIndicatorCurrent(kWordIndicator);
  m_ctrl->IndicatorClearRange(0, m_ctrl->GetLength());
  if (!AppManager::Get().GetPrefs().highlightWord) {
    return;
  }

  // The selected text is what to look for: in one line, and not only spaces.
  // Not with many selections (the text of all of them is one string then).
  // The match is exact (the case counts) and a whole word: "and" is not found
  // in "Command".
  if (m_ctrl->GetSelections() != 1) {
    return;
  }
  const wxString word = m_ctrl->GetSelectedText();
  if (word.empty() || word.length() > kMaxHighlightedWord ||
      word.find_first_of("\r\n") != wxString::npos ||
      word.find_first_not_of(" \t") == wxString::npos) {
    return;
  }
  const wxScopedCharBuffer utf8 = word.utf8_str();
  const int length = static_cast<int>(utf8.length());
  const int selectionStart = m_ctrl->GetSelectionStart();

  // Only the lines that are shown: the others are done when they scroll in.
  const int firstLine =
      m_ctrl->DocLineFromVisible(m_ctrl->GetFirstVisibleLine());
  const int lastLine =
      std::min(m_ctrl->DocLineFromVisible(m_ctrl->GetFirstVisibleLine() +
                                          m_ctrl->LinesOnScreen()),
               m_ctrl->GetLineCount() - 1);
  const int end = m_ctrl->GetLineEndPosition(lastLine);

  m_ctrl->SetSearchFlags(wxSTC_FIND_MATCHCASE | wxSTC_FIND_WHOLEWORD);
  int from = m_ctrl->PositionFromLine(firstLine);
  for (int count = 0; count < kMaxHighlights && from < end; ++count) {
    m_ctrl->SetTargetStart(from);
    m_ctrl->SetTargetEnd(end);
    const int found = m_ctrl->SearchInTarget(word);
    if (found == wxNOT_FOUND) {
      break;
    }
    // The selection itself keeps the look of a selection
    if (found != selectionStart) {
      m_ctrl->IndicatorFillRange(found, length);
    }
    from = found + length;
  }
}

void Editor::OnCharAdded(wxStyledTextEvent &event) {
  event.Skip();
  // Enter adds "\n", or "\r" alone when the lines end with CR only.
  const int ch = event.GetKey();
  if (ch == '\n' || (ch == '\r' && m_ctrl->GetEOLMode() == wxSTC_EOL_CR)) {
    IndentNewLine();
  } else if (ch == '}') {
    UnindentClosingBrace();
  } else if (ch == '{') {
    AlignOpeningBrace();
  }
}

void Editor::OnKeyDown(wxKeyEvent &event) {
  const int key = event.GetKeyCode();
  if ((key != WXK_RETURN && key != WXK_NUMPAD_ENTER) ||
      event.HasAnyModifiers() || !m_ctrl->IsEditable() ||
      m_ctrl->AutoCompActive()) {
    event.Skip();
    return;
  }
  // Scintilla adds the new line, and tells it (CHARADDED) before it returns.
  m_ctrl->BeginUndoAction();
  m_ctrl->NewLine();
  m_ctrl->EndUndoAction();
}

void Editor::IndentNewLine() {
  const int line = m_ctrl->GetCurrentLine();
  if (line == 0) {
    return;
  }
  if (OpensBlock(line - 1)) {
    IndentBlock(line);
    return;
  }
  if (const int paren = FindOpenParenOfLineEnd(line - 1); paren >= 0) {
    IndentAfterParen(line, paren);
    return;
  }
  SetIndentAndCaret(line, m_ctrl->GetLineIndentation(line - 1));
}

void Editor::IndentBlock(int line) {
  const int indent = m_ctrl->GetLineIndentation(line - 1);
  if (ClosesBlock(line)) {
    m_ctrl->InsertText(m_ctrl->GetLineIndentPosition(line), GetEolText());
    m_ctrl->SetLineIndentation(line + 1, indent);
  }
  SetIndentAndCaret(line, indent + GetIndentStep());
}

void Editor::IndentAfterParen(int line, int paren) {
  // A step from the line of the `(` (the `if` of a condition of many lines). A
  // `{` that the new line starts with stays in the column of that line.
  const bool brace =
      m_ctrl->GetCharAt(m_ctrl->GetLineIndentPosition(line)) == '{';
  SetIndentAndCaret(line,
                    GetIndentationAt(paren) + (brace ? 0 : GetIndentStep()));
}

void Editor::AlignOpeningBrace() {
  const int pos = m_ctrl->GetCurrentPos() - 1; // The `{` that was typed
  const int line = m_ctrl->LineFromPosition(pos);
  if (m_lang != EditorLang::kCxx ||
      pos != m_ctrl->GetLineIndentPosition(line)) {
    return; // Not the first of its line
  }
  const int previous = FindPreviousCodeLine(line);
  const int paren = previous >= 0 ? FindOpenParenOfLineEnd(previous) : -1;
  if (paren >= 0) {
    m_ctrl->SetLineIndentation(line, GetIndentationAt(paren));
  }
}

int Editor::FindPreviousCodeLine(int line) {
  for (int previous = line - 1; previous >= 0; --previous) {
    if (GetLastCxxCodePosition(previous) >= 0) {
      return previous;
    }
  }
  return -1;
}

int Editor::GetIndentationAt(int pos) const {
  return m_ctrl->GetLineIndentation(m_ctrl->LineFromPosition(pos));
}

bool Editor::IsInDirective(int line) const {
  // A directive goes on while its lines end with `\`.
  while (line > 0 && IsContinued(line - 1)) {
    --line;
  }
  return m_ctrl->GetCharAt(m_ctrl->GetLineIndentPosition(line)) == '#';
}

bool Editor::IsContinued(int line) const {
  const int pos = GetLastCharPosition(line);
  return pos >= 0 && m_ctrl->GetCharAt(pos) == '\\';
}

void Editor::UnindentClosingBrace() {
  const int pos = m_ctrl->GetCurrentPos() - 1; // The `}` that was typed
  const int line = m_ctrl->LineFromPosition(pos);
  if (pos != m_ctrl->GetLineIndentPosition(line)) {
    return; // Not the first of its line
  }
  const int open = FindMatchingBrace(pos);
  if (open >= 0) {
    m_ctrl->SetLineIndentation(line, GetIndentationAt(open));
  }
}

int Editor::FindMatchingBrace(int pos) {
  // Braces match only with the same style (not one of a comment or a string).
  StyleThrough(pos);
  return m_ctrl->BraceMatch(pos);
}

int Editor::FindOpenParenOfLineEnd(int line) {
  // Not `#if defined(X)`, also on a line that continues one.
  if (m_lang != EditorLang::kCxx || IsInDirective(line)) {
    return -1;
  }
  const int pos = GetLastCxxCodePosition(line);
  return pos >= 0 && m_ctrl->GetCharAt(pos) == ')' ? FindMatchingBrace(pos)
                                                   : -1;
}

void Editor::SetIndentAndCaret(int line, int columns) {
  m_ctrl->SetLineIndentation(line, columns);
  m_ctrl->GotoPos(m_ctrl->GetLineIndentPosition(line));
}

int Editor::GetIndentStep() const {
  const int step = m_ctrl->GetIndent();
  return step > 0 ? step : m_ctrl->GetTabWidth();
}

bool Editor::OpensBlock(int line) {
  const int pos = m_lang == EditorLang::kCxx ? GetLastCxxCodePosition(line)
                                             : GetLastCharPosition(line);
  if (pos < 0) {
    return false;
  }
  const int ch = m_ctrl->GetCharAt(pos);
  // A block of Python starts after `:` (def, if, for, class...).
  if (m_lang == EditorLang::kPython && ch == ':') {
    return !IsPythonComment(pos); // Not `# TODO:`
  }
  return ch == '{';
}

int Editor::GetLastCxxCodePosition(int line) {
  const int start = m_ctrl->PositionFromLine(line);
  for (int pos = GetLastCharPosition(line); pos >= start; --pos) {
    const int ch = m_ctrl->GetCharAt(pos);
    if (ch != ' ' && ch != '\t' && !IsCxxComment(pos)) {
      return pos;
    }
  }
  return -1;
}

bool Editor::IsCxxComment(int pos) {
  StyleThrough(pos);
  switch (m_ctrl->GetStyleAt(pos)) {
  case wxSTC_C_COMMENT:
  case wxSTC_C_COMMENTLINE:
  case wxSTC_C_COMMENTDOC:
  case wxSTC_C_COMMENTLINEDOC:
  case wxSTC_C_COMMENTDOCKEYWORD:
  case wxSTC_C_COMMENTDOCKEYWORDERROR:
    return true;
  default:
    return false;
  }
}

bool Editor::ClosesBlock(int line) const {
  return m_ctrl->GetCharAt(m_ctrl->GetLineIndentPosition(line)) == '}';
}

int Editor::GetLastCharPosition(int line) const {
  const int start = m_ctrl->PositionFromLine(line);
  int pos = m_ctrl->GetLineEndPosition(line);
  while (pos > start && (m_ctrl->GetCharAt(pos - 1) == ' ' ||
                         m_ctrl->GetCharAt(pos - 1) == '\t')) {
    --pos;
  }
  return pos > start ? pos - 1 : -1;
}

void Editor::StyleThrough(int pos) {
  // The lexer styles the text that is shown, when the editor is idle.
  if (m_ctrl->GetEndStyled() <= pos) {
    m_ctrl->Colourise(m_ctrl->GetEndStyled(), pos + 1);
  }
}

bool Editor::IsPythonComment(int pos) {
  StyleThrough(pos);
  const int style = m_ctrl->GetStyleAt(pos);
  return style == wxSTC_P_COMMENTLINE || style == wxSTC_P_COMMENTBLOCK;
}

wxString Editor::GetEolText() const {
  switch (m_ctrl->GetEOLMode()) {
  case wxSTC_EOL_CRLF:
    return "\r\n";
  case wxSTC_EOL_CR:
    return "\r";
  default:
    return "\n";
  }
}

EditorFormat Editor::GetFormat() const {
  return {GetEolModeFromText(), {UsesTabs(), GetIndentSize()}};
}

int Editor::GetEolModeFromText() const {
  if (m_ctrl->GetLineCount() < 2) {
    return m_ctrl->GetEOLMode();
  }
  const int end = m_ctrl->GetLineEndPosition(0);
  if (m_ctrl->GetCharAt(end) == '\n') {
    return wxSTC_EOL_LF;
  }
  return m_ctrl->GetCharAt(end + 1) == '\n' ? wxSTC_EOL_CRLF : wxSTC_EOL_CR;
}

void Editor::Convert(const EditorFormat &format) {
  EditorFormat to = format;
  to.indent.useTabs = to.indent.useTabs || IsIndentFixed();
  const EditorFormat from = GetFormat();
  // A mark of the format of each side (see OnFormatMark()): an undo passes the
  // first one last, a redo the second one.
  m_ctrl->BeginUndoAction();
  m_ctrl->AddUndoAction(from.ToUndoToken(), 0);
  m_ctrl->ConvertEOLs(to.eolMode);
  m_ctrl->SetEOLMode(to.eolMode);
  Reindent(to.indent);
  m_ctrl->AddUndoAction(to.ToUndoToken(), 0);
  m_ctrl->EndUndoAction();
}

void Editor::Reindent(const IndentStyle &to) {
  // The columns as the text is now: with the width of a tab of now.
  const std::vector<int> columns = GetIndentColumns();
  const IndentConverter converter(m_ctrl->GetIndent(), to);
  SetIndentStyle(to);
  for (size_t line = 0; line < columns.size(); ++line) {
    ReplaceIndent(static_cast<int>(line), converter.MakeIndent(columns[line]));
  }
}

std::vector<int> Editor::GetIndentColumns() const {
  std::vector<int> columns;
  const int lines = m_ctrl->GetLineCount();
  columns.reserve(lines);
  for (int line = 0; line < lines; ++line) {
    columns.push_back(m_ctrl->GetLineIndentation(line));
  }
  return columns;
}

void Editor::ReplaceIndent(int line, const wxString &indent) {
  const int start = m_ctrl->PositionFromLine(line);
  const int end = m_ctrl->GetLineIndentPosition(line);
  if (m_ctrl->GetTextRange(start, end) == indent) {
    return;
  }
  m_ctrl->SetTargetRange(start, end);
  m_ctrl->ReplaceTarget(indent);
}

void Editor::OnFormatMark(int token) {
  // In the middle of the undo: the text is not all back yet.
  const EditorFormat format = EditorFormat::FromUndoToken(token);
  CallAfter([this, format] { ApplyFormat(format); });
}

void Editor::ApplyFormat(const EditorFormat &format) {
  m_ctrl->SetEOLMode(format.eolMode);
  SetIndentStyle(format.indent);
}

void Editor::SetIndentStyle(const IndentStyle &indent) {
  m_ctrl->SetUseTabs(indent.useTabs || IsIndentFixed());
  m_ctrl->SetTabWidth(indent.size);
  m_ctrl->SetIndent(indent.size);
}

int EditorFormat::ToUndoToken() const {
  // The mode in bits 0-1, tabs in bit 2, the size from bit 3.
  return eolMode | (indent.useTabs ? 4 : 0) | (indent.size << 3);
}

EditorFormat EditorFormat::FromUndoToken(int token) {
  EditorFormat format;
  format.eolMode = token & 3;
  format.indent.useTabs = (token & 4) != 0;
  format.indent.size = token >> 3;
  return format;
}
