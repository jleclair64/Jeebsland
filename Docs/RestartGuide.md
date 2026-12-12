# Restart guide (paused 2026-12-12 for a few months)

Read this first when you come back, then CLAUDE.md "Current state".

## 1. Get going again (about 30 minutes)
1. Update Unreal only if the project asks: it is built for UE 5.8. Don't upgrade the engine on the first day.
2. Open a terminal in the project and run `git pull` (main is on GitHub, fully pushed).
3. Close the editor, then build once (command in CLAUDE.md "Build, run, commit"). It should end `Result: Succeeded`.
4. Run `bash Tools/StampBuild.sh` so agent copies can reuse the build.
5. If the grass looks wrong, run `Tools/BuildGrassPacks.ps1` once (editor closed).
6. Open the editor (`-LiveCoding=false`, command in CLAUDE.md) and play `/Game/Field`.
7. Ask Claude: "We're back from the break. Read Docs/RestartGuide.md and give me a status and a plan."

## 2. What is in main (the game) now
Everything up to 2026-12-12 that was finished and checked: the mountain (Codex's craggy summit), rivers, staged world load, the Delve under Steele Creek, Silver Point's mountain road, walk-in rooms in every building (56), 25 community models (imported, not placed), one loot chest model everywhere (merged 2026-12-12), and troll round 1 (Codex's moves; the owner judged it "awful", it is being replaced, see 4).

The last package (`Packaged/Jeebsland.zip`, 2026-12-11) has none of the Delve, road, rooms, community models, loot chest or troll round 1. Repackage before friends play again.

## 3. Unfinished work, saved on branches (pushed to GitHub)
Each branch's resume note (what was done, what's next) is copied to `Docs/Paused/<name>.md` (the wizard robe's is `wizrobe_knockdown.md`). The agent copies were removed to free disk space; to pick one up, run `bash Tools/AgentCopy.sh new <name>` (a fresh copy of main) and then `git -C ../JeebsAgents/<name> merge origin/agent/<name>` to bring the saved work onto today's main. Pick them up one at a time, each with a fresh agent briefed from its note.

| Branch | What it is | Where it stopped |
|---|---|---|
| agent/minerocks | New mining rock looks per ore (Meshy stone bodies, ore veins) | Built and committed; frame-cost check and report not done. Nearly ready to merge. |
| agent/grabbers | Hostile goblin diggers in the Delve warren | Quest test passed; the online test was being rerun. |
| agent/doorsteps | Fix: 14 Silver Point homes blocked by a step in front of the door | Step ramp written; full walk-in tour and map_net not run. |
| agent/landforms | River valleys that vary by bend, cliff bands (Codex terrain items 2, 4) | Mid-way; check pictures before merging. |
| agent/knockdown | Wizard robe: side notch at the belt and the armpit, rebuilt as clean cloth | Copy built; before/after pictures and checks not done. |
| agent/troll2 | Troll rebuild, stage 0: `Troll_ForMixamo.fbx` and the clip list | See 4. |
| agent/nanshadow | Grainy shadows on Nanite buildings and the stone path | Only reading done; nothing changed yet. Brief in this guide, section 5. |
| agent/troll | Codex's troll round 2 (unfinished) | Abandoned: the troll is being rebuilt. Don't merge. |
| agent/mtclaude | Claude's mountain from the bake-off | Not chosen (Codex's was merged). Can be deleted. |

## 4. The troll rebuild (the owner's top request when we stopped)
Plan: `Docs/TrollRebuildPlan.md` (owner's answers at the end: upright heavy set, Mixamo upload approved, his own slower timing).
Done: the upload file. Stopped mid-way: the troll was uploaded to Mixamo in Chrome but not yet rigged or downloaded. Next: sign in to Mixamo in Chrome, upload `Art/People/Troll/Mixamo/Troll_ForMixamo.fbx`, rig, preview and download the clips in `Art/People/Troll/Mixamo/mixamo_clips.md`, then stage 1 (a rough look behind `jeeb.Troll.Rig 2`).

## 5. Open requests from the owner, not yet started or finished
- Grainy, fuzzy shadows on Nanite surfaces (buildings, stone path). Seen twice: measure, don't retune (suspects: the soft shadow filter's grain, shadow-map resolution and bias, Nanite and TSR history; consider near-field virtual shadow maps for Nanite only).
- Frame-time check after the batch, then repackage and smoke-test (packaged baseline 140 fps HIGH / 175 LOW).
- Later list: cave content and lit/dark zones; fishing cast body motion; eagle wing-dip; islands, waves and whitecaps; place community models; Codex terrain items 3, 5-8 (`Docs/Reviews/Codex_TerrainReview_2026-12-11.md`).
- Small open items: listed in CLAUDE.md "Current state", "Open".

## 6. Working with Codex
Codex leads art and looks; Claude leads movement and animation (owner, 2026-12-11). Codex is on the owner's Plus plan (about one big job per 5 hours). Tools: `Tools/AskCodex.sh`, `Tools/CodexBuild.sh`.

## 7. Before the break: reminders for the owner
- Copy `Saved/Accounts` and `Saved/Characters` to Google Drive (dated folder). Player saves live only on this PC.
- The world servers (`Tools/HostWorlds.bat`) can stay off; friends' copies won't connect while they're off.

## 8. Loose files left uncommitted on this PC
`Content/NewSuit/Clips/A_BodyBlock, A_IntentRun, A_InwardBlock, A_Jogging, A_SlashInward` (.uasset, origin unclear, not used by code as far as known), `PN_OpenWorldFoliage.png` in the project root, and `.codex/` (Codex's own settings). Check them before deleting; they're not on GitHub.
