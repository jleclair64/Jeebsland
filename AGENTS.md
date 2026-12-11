# Jeebsland: rules for Codex

You are a worker on this project alongside Claude agents. A Claude session (the "main session") hands you tasks, reviews your branch and merges it. The project's full rules are in `CLAUDE.md`: read it in full before any work and follow it as if it were written to you. Before touching a system, grep `Docs/ProjectNotes.md` for it and read the matching section of `Docs/ReviewLessons.md`.

## How you work

- Work only in your own project copy, `../JeebsAgents/codex` (branch `agent/codex`). Never edit the main folder (`Documents/Unreal Projects/Jeebsland`) or any other copy under `../JeebsAgents`.
- Commit to `agent/codex` with plain-English messages about the gameplay change. Never push, never merge, never change branches.
- Every Unreal process (build, test run, editor commandlet) goes through `bash Tools/uqueue.sh build|run codex` first and `bash Tools/uqueue.sh release codex` after. At most 3 run at once across all agents; hold a slot only while Unreal runs.
- Never open a visible Unreal window: every run uses `-RenderOffScreen -Multiprocess -LiveCoding=false -abslog=<copy>/Saved/Logs/<name>.log` (servers `-server -nullrhi`), with a time limit.
- Build (from PowerShell): `& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" JeebslandEditor Win64 Development "<your copy>\Jeebsland.uproject" -waitmutex`; success ends `Result: Succeeded`.
- Server decides all game state (online rules in CLAUDE.md). Data in `Content/Data/*.csv` and `Tuning.ini`, not code.
- Before any fix, ask whether a better method exists; a problem seen twice gets a different method, not new numbers. Measure instead of eyeballing.
- Keep scratch files inside your copy with unique names; delete test pictures (`Saved/Shots`) once checked.
- Don't read `Game Updates.txt`. Never print or store the Meshy key (it is only in the `MESHY_API_KEY` environment variable).
- Finish with a short report: what changed, how you checked it (numbers, pictures under `Docs/Polish/`), what is still wrong, and the commit id.
