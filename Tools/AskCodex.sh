#!/usr/bin/env bash
# Ask OpenAI's Codex for its opinion (owner, 2026-12-10: "ask it for its opinion on pretty much everything you do",
# "use it cost effectively but use the best models for the tasks"). Read-only: Codex reads the project, changes nothing.
#   bash Tools/AskCodex.sh [--quick|--deep|--eyes] "question" [picture ...]
#     --quick  gpt-6.2-sol, medium    plan checks, quick opinions (default without pictures)
#     --eyes   gpt-6.1-terra, medium   judging pictures and frame sheets (default with pictures)
#     --deep   gpt-6.2-astra, high    hard problems, art direction, design, anything stuck twice
#     --max    gpt-6.2-astra, xhigh   whole-game reviews and big decisions only
# Prints the answer; also saved to Saved/Codex/<time>.md. Runs on the owner's OpenAI plan (not the Claude limit).
set -e
MAIN="$(cd "$(dirname "$0")/.." && pwd)"
CODEX="/c/Users/johnl/codex-cli/codex"
MODE=""; case "$1" in --quick|--deep|--eyes|--max) MODE="${1#--}"; shift;; esac
[ -n "$1" ] || { echo "usage: AskCodex.sh [--quick|--deep|--eyes|--max] \"question\" [picture ...]"; exit 1; }
Q="$1"; shift
IMGS=(); for p in "$@"; do IMGS+=(-i "$(cygpath -w "$p")"); done
[ -n "$MODE" ] || { [ ${#IMGS[@]} -gt 0 ] && MODE=eyes || MODE=quick; }
case "$MODE" in quick) M=gpt-6.2-sol; E=medium;; eyes) M=gpt-6.1-terra; E=medium;; deep) M=gpt-6.2-astra; E=high;; max) M=gpt-6.2-astra; E=xhigh;; esac
mkdir -p "$MAIN/Saved/Codex"; OUT="$MAIN/Saved/Codex/$(date +%Y%m%d_%H%M%S)_$MODE.md"
PRE="You are Codex, working with Claude on this game (Jeebsland, Unreal 5.8). Claude leads; you give a second opinion. Read AGENTS.md first, then only what the question needs (grep and read sections, not whole files). Be concrete: the method, the files and numbers, how to measure it worked, and where you disagree with the current approach. If pictures are attached, say what you see first. Don't edit anything."
timeout 1800 "$CODEX" exec -C "$(cygpath -w "$MAIN")" --sandbox read-only --skip-git-repo-check -m "$M" -c model_reasoning_effort="$E" -o "$(cygpath -w "$OUT")" "$PRE

QUESTION: $Q" "${IMGS[@]}" > "$OUT.log" 2>&1 || true
cat "$OUT" 2>/dev/null || echo "(no answer: check codex login)"
