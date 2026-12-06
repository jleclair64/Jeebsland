#!/usr/bin/env bash
# Bot playtest (PlayTest.cpp): plays the cave troll quest by itself as a level-29 troll, off-screen, single player, then quits.
# Stills Saved/Shots/pt_*.png (chase camera, HUD on), 120 fps film strips Saved/Shots/ptf_<move>_<nnn>.png, log Saved/Logs/playtest.log.
#   bash Tools/playtest.sh            the run (about 6-12 min of PC time), then the JEEBPLAY summary and the log's warnings/errors
#   bash Tools/playtest.sh sheets     frame sheets of every film strip (Saved/Shots/sheet_<move>.png, ffmpeg)
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"; mkdir -p Saved/Logs Saved/Shots
if [ "$1" = sheets ]; then
  for m in $(ls Saved/Shots/ptf_*_000.png 2>/dev/null | sed 's/.*ptf_\(.*\)_000.png/\1/'); do
    # every 4th frame of the strip (30 a second), 6 across, up to 4 rows
    ffmpeg -loglevel error -y -i "Saved/Shots/ptf_${m}_%03d.png" -vf "select='not(mod(n\,4))',scale=426:240,tile=6x4" -frames:v 1 "Saved/Shots/sheet_${m}.png" && echo "sheet_${m}.png"
  done; exit 0
fi
# PLAYTEST_ARGS: extra switches, e.g. "-PlayTestBossOnly" (straight into the chamber), "-PlayTestDeaths=60" (the respawn crash check), "-PlayTier=2" (Silver kit), "-PlayPotions=0"
T0=$(date +%s)
# a fresh character every run: -JeebOffline keeps a save, so run 2 would start with run 1's quest step and losses (set aside, put back after)
SAV=Saved/SaveGames/Jeebsland_0.sav; [ -f "$SAV" ] && mv "$SAV" "$SAV.playtest_keep"
bash Tools/uqueue.sh run playtest
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name playtest -ArgLine "/Game/Field -game -JeebOffline -PlayAs=Troll -PlayTest=TrollQuest -RenderOffScreen -ResX=1280 -ResY=720 ${PLAYTEST_ARGS}" -Seconds ${PLAYTEST_SECONDS:-1500}
bash Tools/uqueue.sh release playtest
rm -f "$SAV"; [ -f "$SAV.playtest_keep" ] && mv "$SAV.playtest_keep" "$SAV"
echo "PC time: $(( $(date +%s) - T0 )) s"
grep -a "JEEBPLAY" Saved/Logs/playtest.log | cut -c30-300
echo "--- warnings and errors (counted by kind) ---"
grep -a -E "Warning:|Error:" Saved/Logs/playtest.log | grep -v JEEBPLAY | sed 's/^\[[^]]*\]\[[^]]*\]//' | cut -c1-160 | sort | uniq -c | sort -rn | head -40
