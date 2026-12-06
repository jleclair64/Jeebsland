#!/bin/bash
# Meshy REST helper for the room kits (2026-12-06). MESHY_API_KEY from the environment (never written anywhere). Prompts hold no double quotes.
# usage: meshy_kit.sh image NAME "prompt"    posts a text-to-image task (body saved as NAME_concept_body.json), prints the reply
#        meshy_kit.sh model NAME IMAGEURL POLY   posts image-to-3d
#        meshy_kit.sh wait KIND ID           polls (KIND: text-to-image | image-to-3d) until it finishes, prints the reply
#        meshy_kit.sh balance
API=https://api.meshy.ai/openapi
H=(-H "Authorization: Bearer $MESHY_API_KEY" -H "Content-Type: application/json")
case "$1" in
balance) curl -s "${H[@]}" $API/v1/balance;;
image)
  printf '{"ai_model":"nano-banana-pro","prompt":"%s"}' "$3" > "$2_concept_body.json"
  curl -s "${H[@]}" -X POST $API/v1/text-to-image -d @"$2_concept_body.json";;
model)
  printf '{"image_url":"%s","ai_model":"meshy-6-lite","topology":"triangle","target_polycount":%s,"should_texture":true,"enable_pbr":true}' "$3" "$4" > "$2_3d_body.json"
  curl -s "${H[@]}" -X POST $API/v1/image-to-3d -d @"$2_3d_body.json";;
wait)
  for i in $(seq 1 120); do R=$(curl -s "${H[@]}" $API/v1/$2/$3); S=$(echo "$R" | grep -o '"status": *"[A-Z]*"' | head -1 | grep -o '[A-Z][A-Z]*'); if [ "$S" = SUCCEEDED ] || [ "$S" = FAILED ] || [ "$S" = CANCELED ]; then echo "$R"; exit 0; fi; sleep 10; done; echo "$R";;
esac
