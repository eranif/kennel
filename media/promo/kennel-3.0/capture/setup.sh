#!/bin/bash
# Demo environment: a throw-away HOME, small git projects, scripted agents.
set -e
S=$(cd "$(dirname "$0")" && pwd)
ROOT=/c/msys64/tmp/kdemo
W=C:/msys64/tmp/kdemo
DISTRO=${DISTRO:-Ubuntu-24.04}
SSH_USER=${SSH_USER:-$USERNAME}
rm -rf "$ROOT"
H=$ROOT/home
mkdir -p "$H/.kennel" "$H/bin" "$H/.ssh" "$ROOT"/engine/{src,include} "$ROOT"/docs/docs "$ROOT"/web/src "$ROOT"/infra
for n in claude codex opencode kiro-cli; do cp $S/agent.sh "$H/bin/$n"; chmod +x "$H/bin/$n"; done

repo() { (cd "$1" && git init -q . && git config user.email demo@example.com && git config user.name Demo && printf '.agents/\n' >.gitignore && git add -A && git commit -q -m init); }

cat >"$ROOT/engine/include/scheduler.h" <<'T'
#pragma once

#include <string>
#include <vector>

// A task waits in the scheduler until it is its turn.
struct Task {
  std::string name;
  int priority{0};
};

// Runs the tasks, the most urgent one first.
class Scheduler {
public:
  void Add(const Task &task);
  Task Next();
  bool Empty() const;
  size_t Size();

private:
  std::vector<Task> m_tasks;
};
T
cat >"$ROOT/engine/src/scheduler.cpp" <<'T'
#include "scheduler.h"

#include <algorithm>

namespace {
bool Less(const Task &a, const Task &b) { return a.priority < b.priority; }
} // namespace

void Scheduler::Add(const Task &task) {
  m_tasks.push_back(task);
  std::push_heap(m_tasks.begin(), m_tasks.end(), Less);
}

bool Scheduler::Empty() const { return m_tasks.empty(); }

size_t Scheduler::Size() { return m_tasks.size(); }

Task Scheduler::Next() {
  std::pop_heap(m_tasks.begin(), m_tasks.end(), Less);
  Task task = m_tasks.back();
  m_tasks.pop_back();
  return task;
}
T
cat >"$ROOT/engine/src/main.cpp" <<'T'
#include "scheduler.h"

#include <iostream>

int main() {
  Scheduler scheduler;
  scheduler.Add({"build", 2});
  scheduler.Add({"deploy", 5});
  while (!scheduler.Empty()) {
    Task task = scheduler.Next();
    std::cout << task.name << '\n';
  }

}
T
printf -- '-std=c++17\n-I%s/engine/include\n' "$W" >"$ROOT/engine/compile_flags.txt"
printf '# Engine\n\nA small task scheduler.\n' >"$ROOT/engine/README.md"
repo "$ROOT/engine"
printf 'Tasks run by priority.\n' >>"$ROOT/engine/README.md"; printf '# TODO\n' >"$ROOT/engine/TODO.md"
sed -i 's/  m_tasks.push_back(task);/  m_tasks.push_back(task); \/\/ ordered by priority/' "$ROOT/engine/src/scheduler.cpp"
printf '# Install\n\nRun the installer.\n' >"$ROOT/docs/docs/install.md"
repo "$ROOT/docs"; echo 'Then sign in.' >>"$ROOT/docs/docs/install.md"
printf 'export const Header = 1;\n' >"$ROOT/web/src/Header.tsx"
repo "$ROOT/web"; echo 'export const ThemeToggle = 1;' >"$ROOT/web/src/ThemeToggle.tsx"
printf 'resource {}\n' >"$ROOT/infra/main.tf"; repo "$ROOT/infra"

export MSYS2_ARG_CONV_EXCL="*"
# The same project in WSL, which also is the SSH host.
wsl.exe -d "$DISTRO" -e rm -rf /tmp/kdemo
wsl.exe -d "$DISTRO" -e mkdir -p /tmp/kdemo/bin
cat $S/agent.sh | wsl.exe -d "$DISTRO" -e sh -c 'tr -d "\r" >/tmp/kdemo/bin/claude; chmod +x /tmp/kdemo/bin/claude; cp /tmp/kdemo/bin/claude /tmp/kdemo/bin/codex'
tar -C "$ROOT" -cf - engine docs | wsl.exe -d "$DISTRO" -e tar -C /tmp/kdemo -xf -
printf -- '-std=c++17\n-I/tmp/kdemo/engine/include\n' | wsl.exe -d "$DISTRO" -e sh -c 'cat >/tmp/kdemo/engine/compile_flags.txt'

# SSH to the same machine: the key stays where it is.
ssh-keyscan 127.0.0.1 >"$H/.ssh/known_hosts" 2>/dev/null
printf 'Host 127.0.0.1\n  User %s\n  IdentityFile C:/Users/%s/.ssh/id_rsa\n  UserKnownHostsFile %s/home/.ssh/known_hosts\n' "$SSH_USER" "$USERNAME" "$W" >"$H/.ssh/config"

printf '{"version":1,"hosts":[{"name":"127.0.0.1","address":"127.0.0.1"}]}\n' >"$H/.kennel/hosts.json"
icon() { case $1 in claude) echo claude-code.svg ;; kiro-cli) echo kiro.svg ;; *) echo "$1.svg" ;; esac; }
BASH_SH='C:\\msys64\\usr\\bin\\bash.exe --login -i'
WSL_SH='C:\\Windows\\System32\\wsl.exe --distribution '"$DISTRO"
agent() { printf '{"name":"%s","executable":"%s","baseArgs":[],"env":{},"extraArgs":[],"iconPath":"%s","loginShell":"%s","remoteHost":"%s","remoteUser":"%s","resumeArg":"","nonInteractiveArg":""}' "$@"; }
{
  printf '{"version":1,"global":null,"agents":['
  for n in claude codex opencode kiro-cli; do agent $n /tmp/kdemo/home/bin/$n "$(icon $n)" "$BASH_SH" '' ''; printf ','; done
  agent 'claude (WSL)' /tmp/kdemo/bin/claude claude-code-wsl.svg "$WSL_SH" '' ''; printf ','
  agent 'codex (SSH)' /tmp/kdemo/bin/codex codex-remote.svg '' 127.0.0.1 "$SSH_USER"
  printf ']}\n'
} >"$H/.kennel/config.json"

sess() { printf '{"name":"%s","agentName":"%s","groupName":"%s","workingDir":"%s","loginShell":"%s","plainTerminal":false}' "$@"; }
ref() { printf '{"groupName":"%s","name":"%s"}' "$@"; }
{
  printf '{"version":1,"workspace":{"sessions":['
  sess scheduler claude Default $W/engine "$BASH_SH"; printf ','
  sess docs-site codex Default $W/docs "$BASH_SH"; printf ','
  sess infra kiro-cli Servers $W/infra "$BASH_SH"; printf ','
  sess web opencode Default $W/web "$BASH_SH"; printf ','
  sess wsl-engine 'claude (WSL)' Linux /tmp/kdemo/engine "$WSL_SH"; printf ','
  sess ssh-docs 'codex (SSH)' Linux /tmp/kdemo/docs ''
  printf '],"files":[],"archived":[],"recent":['
  ref Default scheduler
  printf '],"tabOrder":['
  ref Default scheduler; printf ','; ref Default docs-site; printf ','; ref Servers infra; printf ','; ref Default web; printf ','; ref Linux wsl-engine; printf ','; ref Linux ssh-docs
  printf ']}}\n'
} >"$H/.kennel/workspace.json"
# Tabs stay on top (the default); the first start still offers the agent scan.
# A thin side bar (the 470 in dock_size is its width).
LAYOUT='layout3|name=SideView;caption=Side Bar;state=2114492;dir=2;layer=0;row=0;pos=0;prop=100000;bestw=470;besth=-1;minw=-1;minh=-1;maxw=-1;maxh=-1;floatx=-1;floaty=-1;floatw=-1;floath=-1;floatw_cli=-1;floath_cli=-1|name=Sessions;caption=;state=1020;dir=5;layer=0;row=0;pos=0;prop=100000;bestw=20;besth=20;minw=-1;minh=-1;maxw=-1;maxh=-1;floatx=-1;floaty=-1;floatw=-1;floath=-1;floatw_cli=-1;floath_cli=-1|name=OutputView;caption=Output View;state=2098174;dir=3;layer=1;row=0;pos=0;prop=100000;bestw=-1;besth=250;minw=-1;minh=100;maxw=-1;maxh=-1;floatx=-1;floaty=-1;floatw=-1;floath=-1;floatw_cli=-1;floath_cli=-1|dock_size(2,0,0)=470|dock_size(5,0,0)=6|'
printf '{"version":1,"auiLayout":"%s","localAgentsScanned":false,"remoteScanOffered":false,"checkForUpdatesOnStartup":false}\n' "$LAYOUT" >"$H/.kennel/.persist.json"
# Open Resource and Find in Files need ripgrep.
mkdir -p "$H/.kennel/bin"; cp /c/Users/"$USERNAME"/.kennel/bin/rg.exe "$H/.kennel/bin/"
# A second HOME without agents: the first start scans for them.
mkdir -p "$ROOT/fresh/.kennel"
echo ready
