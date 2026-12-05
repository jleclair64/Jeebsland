#!/bin/bash
# Meshy chain for the boss: model -> rig -> clips. Run from Art/TrollBoss. Stops at the first failure.
set -e
M=../../Tools/meshy_call.js
if [ ! -f TrollBoss_model.glb ]; then node $M run v1/image-to-3d m.json TrollBoss_model; fi
MID=$(node -e "console.log(require('./TrollBoss_model_task.json').id)")
if [ ! -f TrollBoss_rigged.glb ]; then
  echo "{\"input_task_id\":\"$MID\",\"height_meters\":2.6}" > r.json
  node $M run v1/rigging r.json TrollBoss
fi
RID=$(node -e "console.log(require('./TrollBoss_task.json').id)")
node -e "const t=require('./TrollBoss_task.json');const b=(t.result||{}).basic_animations||{};const fs=require('fs');(async()=>{for(const k of ['walking_glb_url','running_glb_url']){if(b[k]){const r=await fetch(b[k]);fs.writeFileSync('TrollBoss_'+k.replace('_glb_url','')+'.glb',Buffer.from(await r.arrayBuffer()));console.log('saved',k);}}})()"
for pair in idle:243 walk:119 slam:127 sweep:99 roar:88 death:189; do
  k=${pair%%:*}; a=${pair##*:}
  if [ ! -f TrollBoss_$k.glb ]; then
    echo "{\"rig_task_id\":\"$RID\",\"action_id\":$a}" > a_$k.json
    node $M run v1/animations a_$k.json TrollBoss_$k
  fi
done
echo CHAIN DONE
