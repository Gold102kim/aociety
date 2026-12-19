#!/usr/bin/env bash
set -euo pipefail

MODEL_DIR="$HOME"/aociety-qwen-tts/models/Qwen3-TTS-12Hz-0.6B-CustomVoice
if [[ ! -s "$MODEL_DIR/config.json" ]]; then
  echo "Missing model in $MODEL_DIR" >&2
  exit 1
fi

sudo systemctl enable --now aociety-qwen-tts.service
for _ in $(seq 1 24); do
  if python3 - <<'PY'
import urllib.request
urllib.request.urlopen("http://127.0.0.1:8093/healthz", timeout=3)
PY
  then
    echo "Qwen ready. Configure the companion's TTS URL as http://127.0.0.1:8093/synthesize."
    exit 0
  fi
  sleep 10
done

exit 1
