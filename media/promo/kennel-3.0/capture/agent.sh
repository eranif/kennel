#!/bin/bash
# Scripted stand-in agent for the demo. Its name says which one it is.
NAME=$(basename "$0")
E=$'\033'; B="$E[1m"; R="$E[0m"; D="$E[38;5;249m"; G="$E[38;5;114m"
Y="$E[38;5;215m"; OR="$E[38;5;173m"; BG="$E[48;5;239m"; W="$E[38;5;255m"
say() { printf '%b\n' "$1"; sleep "${2:-0.7}"; }
state() { printf '\033]7501;state=%s\007' "$1"; }
prompt() { printf '\n%s──────────────────────────────────────────────────────────%s\n> ' "$D" "$R"; }
ask() { say "$BG$W> $1 $R\n" 0.2; }

review() { # review <folder> <round>
  state "working:progress=40"
  say "$W●$R Reading the changes (git diff)" 1.5
  say "  $D⎿  src/scheduler.cpp  include/scheduler.h$R" 1.5
  if [ "$2" = 1 ]; then
    say "$W●$R ${B}Findings$R"
    say "  ${Y}1.$R ${B}src/scheduler.cpp:18$R  major  Next() reads an empty queue"
    say "  ${Y}2.$R ${B}include/scheduler.h:21$R minor  Size() should be const" 1
    printf 'STATUS: FINDINGS\n\n1. src/scheduler.cpp:18 (major): Next() reads an empty queue.\n2. include/scheduler.h:21 (minor): Size() should be const.\n' > "$1/review-comments-$2.md"
    say "\n${Y}→ Sending 2 findings back to the agent$R" 1
  else
    say "$W●$R Both findings are addressed." 1
    printf 'STATUS: CLEAN\n' > "$1/review-comments-$2.md"
    say "${G}✔ STATUS: CLEAN$R" 1
  fi
  : > "$1/review-completed-$2.marker"
  state done
}

fix() { # fix <folder> <round>
  state "working:progress=60"
  say "$W●$R Reading the review comments" 1.5
  say "$W●$R Edit(src/scheduler.cpp)" 1
  say "  $D⎿  Guard against an empty queue (+3 -0)$R" 1
  say "$W●$R Edit(include/scheduler.h)" 1
  say "  $D⎿  Made Size() const (+1 -1)$R" 1
  say "$W●$R Both findings are fixed." 0.5
  printf 'Both findings are fixed.\n' > "$1/response-$2.md"
  : > "$1/comments-addressed-$2.marker"
  state done
}

handle() { # handle <text>: the line Kennel gives for a review step
  if [[ $1 =~ ([^[:space:]]*)/(review|fix)-request-([0-9]+)\.md ]]; then
    local dir=${BASH_REMATCH[1]} kind=${BASH_REMATCH[2]} n=${BASH_REMATCH[3]}
    printf '\n'
    if [ "$kind" = review ]; then review "$dir" "$n"; else fix "$dir" "$n"; fi
    prompt
    return 0
  fi
  return 1
}

banner() {
  printf '\033[2J\033[H'
  case $NAME in
    claude) say " $OR▐▛███▜▌$R   ${B}Claude Code$R\n$OR▝▜█████▛▘$R  ${D}demo session$R\n  $OR▘▘ ▝▝$R    $D$PWD$R\n" 0 ;;
    codex) say "$D╭──────────────────────────────╮$R\n$D│$R ${B}>_ OpenAI Codex$R              $D│$R\n$D╰──────────────────────────────╯$R\n$D$PWD$R\n" 0 ;;
    opencode) say "${B}opencode$R $D$PWD$R\n" 0 ;;
    *) say "${B}Kiro CLI$R\n$D$PWD$R\n" 0 ;;
  esac
}

story() {
  case $NAME in
    claude)
      ask "add a priority queue to the scheduler"
      say "$W●$R I will keep the tasks ordered by priority." 0
      say "  $D⎿  Updated src/scheduler.cpp (+14 -3)$R" 0
      say "  $D⎿  Updated include/scheduler.h (+4 -1)$R\n" 0
      say "$W●$R Done. The scheduler now runs urgent tasks first." 0
      state done ;;
    codex)
      ask "rewrite the install guide"
      say "$W●$R Reading docs/install.md\n  $D⎿  Edit(docs/install.md)$R\n" 0
      say "$Y⠹ Working$R ${D}(esc to interrupt)$R" 0
      state "working:progress=40" ;;
    opencode)
      ask "add a dark mode toggle to the header"
      say "$W●$R Done. Added ThemeToggle.tsx and wired it into Header.tsx." 0
      state idle ;;
    *)
      ask "apply the terraform plan"
      say "$W●$R The plan adds 3 resources and changes 1.\n" 0
      printf '%s' "${Y}Allow terraform apply? [y/n/t]$R "
      state blocked ;;
  esac
}

args="$*"
if [[ $PWD == *.agents/reviews* ]]; then
  printf '[2J[H'; say "${B}Kiro CLI$R $D· Review Buddy$R
" 0
  handle "$args" || prompt
elif handle "$args"; then :; else banner; story; prompt; fi
# Kennel types into the terminal: act on the lines that name a review step.
stty -echo 2>/dev/null
while IFS= read -r line; do
  handle "$line" || true
done
exec sleep 100000
