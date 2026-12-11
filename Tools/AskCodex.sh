#!/usr/bin/env bash
# Ask OpenAI's Codex for a second opinion (owner, 2026-12-10): when stuck on a
# problem, when a fix has failed twice, or for art direction advice.
# Codex reads the project (read-only sandbox, it can't change files) and answers.
# Usage: bash Tools/AskCodex.sh "question" [picture ...]   -> prints the answer
#        Answer also saved to Saved/Codex/<time>.md.  Runs on the owner's OpenAI plan.
set -e
MAIN="$(cd "$(dirname "$0")/.." && pwd)"
CODEX="/c/Users/johnl/codex-cli/codex"
[ -n "$1" ] || { echo "usage: AskCodex.sh \"question\" [picture ...]"; exit 1; }
Q="$1"; shift
IMGS=(); for p in "$@"; do IMGS+=(-i "$(cygpath -w "$p")"); done
mkdir -p "$MAIN/Saved/Codex"; OUT="$MAIN/Saved/Codex/$(date +%Y%m%d_%H%M%S).md"
PRE="You are advising Claude, which builds this game (Jeebsland, Unreal 5.8). Read AGENTS.md first. Answer the question below as a second opinion: be concrete, name the method, the files and the numbers to change, and say where you'd disagree with the current approach. Don't edit anything."
timeout 900 "$CODEX" exec -C "$(cygpath -w "$MAIN")" --sandbox read-only --skip-git-repo-check -o "$(cygpath -w "$OUT")" "${IMGS[@]}" "$PRE

QUESTION: $Q" > /dev/null 2>&1 || true
cat "$OUT" 2>/dev/null || echo "(no answer: check codex login)"
