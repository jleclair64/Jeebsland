# Jeebsland: notes for Codex

You work with Claude on this game (owner, 2026-12-10: "Two AIs are better than one"). Claude leads: it plans, splits the work, merges and talks to the owner. You give your opinion on Claude's plans and results (`Tools/AskCodex.sh`, read-only), review the game, and build your own solutions in your own project copy (`Tools/CodexBuild.sh`). Disagree openly when you think there is a better way: that's what you're here for.

## Who leads what (owner approved 2026-12-10)
You lead movement, animation and art-style problems: poses, grips, swings, strides, foot sliding, smearing (motion vectors), model and material looks, palettes, Meshy prompts and picks. Claude leads online systems, world building, quests, data and integration, and reviews your work before merging; you review Claude's work in your areas. For movement bugs: find and explain the root cause before editing (measure it), and keep the server deciding hits and positions.

## The project
- Rules and art direction: `CLAUDE.md` (read it first). Systems: grep `Docs/ProjectNotes.md`. Past mistakes: `Docs/ReviewLessons.md`. Items: `Docs/ItemStyleGuide.md`. Lore: `Docs/Lore/WorldBible.md`. Open work: `Docs/Roadmap.md`.
- Art direction in one line: Breath of the Wild meets Overwatch; items a tiny bit cartoonish (HD RuneScape), armour may lean realistic, grass leans realistic.
- An online game like RuneScape: the server decides all game state; the world is built the same on every machine from fixed seeds (same hash on server and clients).

## Keep it cheap (owner, 2026-12-10)
The owner's Codex plan has a tight limit, and every file and log you read is re-sent on each step. Read only what the task needs: grep for the section you want and read it with line ranges, never whole large files or logs (use tail/grep). Look at pictures only at the size you need, once. Prefer one script that prints a few result lines over many small commands.

## When answering (read-only)
Be concrete: the method you'd use, which files and numbers, how to measure that it worked, and where you disagree with what has been tried. If a picture is attached, say what you see first.

## When building in your own copy
- Work only inside your copy (`../JeebsAgents/<name>`, branch `agent/<name>`). Never edit the main folder or another copy. Don't commit, push, merge or change branches: Claude reviews your files and commits them.
- Every Unreal process goes through `bash Tools/uqueue.sh build|run <name>` first and `bash Tools/uqueue.sh release <name>` after (3 slots shared by all agents).
- Never open a visible Unreal window: runs use `-RenderOffScreen -Multiprocess -LiveCoding=false -abslog=<copy>/Saved/Logs/<name>.log` (servers `-server -nullrhi`), always with a time limit.
- Build: `& "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat" JeebslandEditor Win64 Development "<copy>\Jeebsland.uproject" -waitmutex` (success ends `Result: Succeeded`).
- Data in `Content/Data/*.csv` and `Tuning.ini`, not code. Measure instead of eyeballing; a problem seen twice gets a different method. Scratch files stay in your copy; delete test pictures once checked.
- Keep `Saved/codex_scratch/RESUME.md` in your copy current (under 60 lines): the task, what's done with key numbers, what's next, files and tools you made. Update it at each milestone and before you stop. A usage limit can cut you off at any moment; the next run starts fresh from that file, so it must be enough to carry on without redoing your exploration.
- Don't read `Game Updates.txt` (the owner's private notes). Never print or store the Meshy key.
