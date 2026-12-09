"""One-shot speaker verification for the Jetson-local TTS service."""

from __future__ import annotations

import json
import subprocess
import urllib.request


payload = json.dumps(
    {"text": "和你待一会儿，好吗？如果你愿意，我们慢慢聊。"},
    ensure_ascii=False,
).encode("utf-8")
request = urllib.request.Request(
    "http://127.0.0.1:8092/synthesize",
    data=payload,
    headers={"Content-Type": "application/json"},
    method="POST",
)
with urllib.request.urlopen(request, timeout=20) as response:
    wav = response.read()
path = "/tmp/aociety_tts_probe.wav"
with open(path, "wb") as output:
    output.write(wav)
subprocess.run(["aplay", "-D", "plughw:1,0", path], check=True)
