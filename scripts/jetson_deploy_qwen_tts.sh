#!/usr/bin/env bash
set -euo pipefail

MODEL_DIR=/home/haicoin/aociety-qwen-tts/models/Qwen3-TTS-12Hz-0.6B-CustomVoice
while [[ ! -s "$MODEL_DIR/config.json" ]]; do
  sleep 30
done

sudo systemctl enable --now aociety-qwen-tts.service
for _ in $(seq 1 24); do
  if python3 - <<'PY'
import urllib.request
urllib.request.urlopen("http://127.0.0.1:8093/healthz", timeout=3)
PY
  then
    sed -i 's|http://127.0.0.1:8092/synthesize|http://127.0.0.1:8093/synthesize|g' \
      /home/haicoin/aociety-hardware/pi_runtime/runtime.py \
      /home/haicoin/blender_models/aociety_companion_bridge.py
    sudo systemctl restart aociety-runtime.service aociety-companion-bridge.service
    exit 0
  fi
  sleep 10
done

exit 1
