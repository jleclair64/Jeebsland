#!/usr/bin/env bash
# Let Codex build its own solution in its own project copy (owner, 2026-12-10: "let it work to build its own solutions").
#   bash Tools/CodexBuild.sh NAME BRIEF_FILE [--full]
# NAME: a copy made first with  bash Tools/AgentCopy.sh new NAME  (branch agent/NAME). Model: gpt-6.2-sol high by default (owner 2026-12-11: cheapest model that does the job);
# CODEX_MODEL=gpt-6.2-astra only for hard art or motion problems that failed once on sol (the owner is on ChatGPT Plus: its limit is tight, one job at a time).
# Default sandbox: Codex can write only inside the copy (offline work: scripts, data, docs). --full lets it run Unreal
# (builds and off-screen runs through uqueue, per AGENTS.md); use it only when the task needs Unreal.
# Codex leaves its files uncommitted; the main session reviews and commits them to agent/NAME, then merges as for any agent.
# Report: <copy>/Saved/codex_report.md; log: <copy>/Saved/codex_run.log.
set -e
NAME="$1"; BRIEF="$2"; COPY="$(cd "$(dirname "$0")/../.." && pwd)/JeebsAgents/$NAME"
[ -d "$COPY" ] && [ -f "$BRIEF" ] || { echo "usage: CodexBuild.sh NAME BRIEF_FILE [--full] (make the copy first)"; exit 1; }
MAIN="$(cd "$(dirname "$0")/.." && pwd)"
[ "$(cd "$COPY" && pwd)" != "$MAIN" ] || { echo "refused: Codex never works in the main folder"; exit 1; }
SB=(--sandbox workspace-write); [ "$3" = "--full" ] && SB=(--dangerously-bypass-approvals-and-sandbox)
# Audit (full access): main's uncommitted state before and after (other copies change under their own agents).
snap() { (cd "$MAIN" && git status --porcelain | md5sum | cut -c1-8; git -C "$MAIN" stash list | wc -l); }
BEFORE="$(snap)"
P="You are Codex, building your own solution on this game alongside Claude (Claude leads and merges). You work in your own project copy: $(cygpath -w "$COPY"), uqueue name $NAME. Read AGENTS.md first and follow it (read only the CLAUDE.md sections your task needs). If Saved/codex_scratch/RESUME.md exists in your copy, you were cut off before: start from it, don't redo the exploration. Don't run git commit, push or change branches: leave your files in place for Claude to review. Check your own results (numbers, and look at your pictures) and iterate until it is genuinely good. Finish with a short report: what you built, how you checked it, the numbers, what's still wrong.

TASK:
$(cat "$BRIEF")"
timeout 14400 /c/Users/johnl/codex-cli/codex exec -C "$(cygpath -w "$COPY")" "${SB[@]}" --skip-git-repo-check -m "${CODEX_MODEL:-gpt-6.2-sol}" -c model_reasoning_effort="${CODEX_EFFORT:-high}" -o "$(cygpath -w "$COPY/Saved/codex_report.md")" "$P" > "$COPY/Saved/codex_run.log" 2>&1 || true
AFTER="$(snap)"; [ "$BEFORE" = "$AFTER" ] || { echo "AUDIT: main's working tree changed during the run (Codex, or the main session?):"; diff <(echo "$BEFORE") <(echo "$AFTER"); }
cat "$COPY/Saved/codex_report.md" 2>/dev/null || { echo "(no report)"; tail -20 "$COPY/Saved/codex_run.log"; }
