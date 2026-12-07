#include "core/lsp/LspSignatureHelp.h"

#include "core/json.hpp"

using json = nlohmann::json;

wxDEFINE_EVENT(wxEVT_LSP_SIGNATURE_HELP, LspSignatureHelpEvent);

namespace {
// Reads a SignatureHelp. The answer is parsed once; json.hpp stays out of the
// header.
class SignatureReader {
public:
  // The characters of the list at `key` of the capabilities.
  wxString ReadCharacters(const json &capabilities, const char *key) const {
    const json::json_pointer pointer{key};
    wxString characters;
    if (!capabilities.is_object() || !capabilities.contains(pointer)) {
      return characters;
    }
    for (const json &character : capabilities[pointer]) {
      if (character.is_string()) {
        characters << wxString::FromUTF8(character.get<std::string>());
      }
    }
    return characters;
  }

  LspSignatures Read(const json &help) const {
    LspSignatures signatures;
    const int parameter = ReadInt(help, "activeParameter", 0);
    for (const json &signature : help["signatures"]) {
      if (signature.is_object()) {
        signatures.items.push_back(ReadSignature(signature, parameter));
      }
    }
    const int active = ReadInt(help, "activeSignature", 0);
    const int count = static_cast<int>(signatures.items.size());
    signatures.active = active >= 0 && active < count ? active : 0;
    return signatures;
  }

private:
  // `parameter` is the active one of the answer; a signature may say its own.
  LspSignature ReadSignature(const json &signature, int parameter) const {
    LspSignature read;
    read.label = ReadString(signature, "label");
    if (signature.contains("parameters") &&
        signature["parameters"].is_array()) {
      const json &parameters = signature["parameters"];
      const int active = ReadInt(signature, "activeParameter", parameter);
      // The protocol: outside of the list, it is the first one.
      const bool inList =
          active >= 0 && active < static_cast<int>(parameters.size());
      FindParameter(parameters, inList ? active : 0, &read);
    }
    return read;
  }

  // The parameters are in the label in their order, after the `(`: each one is
  // looked for after the one before it, so two that are written alike are told
  // apart.
  void FindParameter(const json &parameters, int active,
                     LspSignature *signature) const {
    const size_t open = signature->label.find('(');
    size_t from = open == wxString::npos ? 0 : open;
    for (int i = 0; i < static_cast<int>(parameters.size()); ++i) {
      const wxString name = ReadString(parameters[i], "label");
      const size_t start =
          name.empty() ? wxString::npos : signature->label.find(name, from);
      if (start == wxString::npos) {
        continue;
      }
      from = start + name.length();
      if (i == active) {
        signature->parameterStart = start;
        signature->parameterEnd = from;
        return;
      }
    }
  }

  int ReadInt(const json &object, const char *key, int fallback) const {
    return object.contains(key) && object[key].is_number_integer()
               ? object[key].get<int>()
               : fallback;
  }

  wxString ReadString(const json &object, const char *key) const {
    return object.is_object() && object.contains(key) && object[key].is_string()
               ? wxString::FromUTF8(object[key].get<std::string>())
               : wxString();
  }
};
} // namespace

std::string LspSignatureHelp::GetClientCapability() const {
  // No `labelOffsetSupport`: the label of a parameter comes as text.
  const json capability = {
      {"signatureInformation", {{"activeParameterSupport", true}}},
      {"contextSupport", true}};
  return capability.dump();
}

StatusOr<LspSignatures>
LspSignatureHelp::GetSignatures(const std::string &result) const {
  const json answer = json::parse(result, nullptr, /*allow_exceptions=*/false);
  if (answer.is_discarded()) {
    return Status::Error("The signature help is not JSON");
  }
  if (answer.is_null()) {
    return LspSignatures{};
  }
  if (!answer.is_object() || !answer.contains("signatures") ||
      !answer["signatures"].is_array()) {
    return Status::Error("The signature help has no signatures");
  }
  return SignatureReader().Read(answer);
}

LspSignatureTriggers
LspSignatureHelp::GetTriggers(const std::string &capabilities) const {
  const json parsed =
      json::parse(capabilities, nullptr, /*allow_exceptions=*/false);
  const SignatureReader reader;
  return {
      reader.ReadCharacters(parsed, "/signatureHelpProvider/triggerCharacters"),
      reader.ReadCharacters(parsed,
                            "/signatureHelpProvider/retriggerCharacters")};
}
