#include "core/IEditor.h"

#include "core/ISession.h"
#include "core/Logger.h"
#include "core/lsp/LspManager.h"

bool IEditor::IsLanguageServerReady() const {
  // Checked first: GeLspServerKey() logs when there is no key.
  return GetSession() != nullptr && GetServerKind().has_value() &&
         LspManager::Get().IsServerReady(*this);
}

std::optional<LspServerKey> IEditor::GeLspServerKey() const {
  const ISession *session = GetSession();
  const std::optional<LspKind> kind = GetServerKind();
  if (session == nullptr || !kind) {
    KLOG_DEBUG() << "Could not build LSP Key, null session or none: LspKind";
    return std::nullopt;
  }
  const Account account = session->GetAccount();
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
