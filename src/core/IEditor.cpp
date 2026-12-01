#include "core/IEditor.h"

#include "core/ISession.h"

std::optional<LspServerKey> IEditor::GetServerKey() const {
  const ISession *session = GetSession();
  const std::optional<LspKind> kind = GetServerKind();
  if (session == nullptr || !kind) {
    return std::nullopt;
  }
  // A file of another machine, or outside the folder of the session, gets no
  // server: the server would be started on the wrong machine, or in the wrong
  // root.
  const Account account = session->GetAccount();
  if (account.GetId() != GetAccount().GetId() ||
      !account.IsInRootDir(GetFilePath())) {
    return std::nullopt;
  }
  return LspServerKey{account, *kind};
}

std::optional<LspKind> IEditor::GetServerKind() const {
  switch (GetLanguageId()) {
  case LspLanguage::kNone:
    return std::nullopt;
  case LspLanguage::kC:
  case LspLanguage::kCpp:
  case LspLanguage::kObjectiveC:
  case LspLanguage::kObjectiveCpp:
    return LspKind::kClangd;
  case LspLanguage::kGo:
    return LspKind::kGopls;
  case LspLanguage::kRust:
    return LspKind::kRustAnalyzer;
  case LspLanguage::kPython:
    return LspKind::kPyright;
  case LspLanguage::kPhp:
    return LspKind::kPhpantom;
  }
  return std::nullopt;
}
