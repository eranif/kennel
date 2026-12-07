# Kennel 3.2.0 Release Notes

*Covers changes since tag `3.1.0`.*

Kennel 3.2.0 adds **signature help** to the editor: while you write a call, the signature of the
function is shown above the line, with the current parameter in bold. New **Claude Code** and
**OpenAI Codex** agents now start with default launch arguments for automatic approvals, and the
file explorer opens large folders much faster.

Highlights:

- **Signature help** (Ctrl+Shift+Space) from the language server of the file.
- **Default launch arguments** for new Claude Code and Codex agents.
- **Faster file explorer** for folders with many entries.

## Major Improvements

### Signature help

- The signature opens when you type a character that the language server names (usually `(` or
  `,`), or with **Ctrl+Shift+Space** (the Control key, also on macOS).
- It is shown above the line of the caret, so it does not cover the completion list. The parameter
  of the caret is in bold and follows the caret as you type.
- A function with overloads shows a counter ("1/3"); **Up** and **Down** choose among them.
- It closes with **Esc**, when the caret leaves the call, when the editor scrolls, or when the
  focus moves elsewhere.

### Default launch arguments for new agents

- A new **Claude Code** agent starts with `--permission-mode auto`, and a new **Codex** agent with
  `--approve-for-me`.
- **These arguments let the agent approve actions automatically.** The agent dialogs fill them in
  when you choose the program, and you can change or clear them. Agents that Kennel finds by itself
  (on this computer, in WSL or on remote hosts) get them too.
- Scheduled prompt jobs of these agents run with the same arguments.
- Agents that you already have are not changed.
- **Requirement:** `--approve-for-me` needs **Codex 0.147.0 or later**. With an earlier version,
  clear it from the agent's launch arguments in Edit Agents.

## Other Changes

- Opening a folder with many entries in the **file explorer** is much faster, on the local disk
  too.
- The check for updates reads the list of releases from `codelite.org/downloads`.

## Known Limitations

- With a language server that counts columns in UTF-16 (for example gopls), code completion and
  signature help can fail after non-ASCII text on the same line.
