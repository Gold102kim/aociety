from __future__ import annotations

import json
import subprocess
import urllib.request

payload = json.dumps(
    {"text": "和你待一会儿，好吗？如果你愿意，我们慢慢聊。"},
    ensure_ascii=False,
).encode("utf-8")
request = urllib.request.Request(
    "http://127.0.0.1:8094/synthesize", data=payload,
    headers={"Content-Type": "application/json"}, method="POST",
)
with urllib.request.urlopen(request, timeout=30) as response:
    wav = response.read()
with open("/tmp/aociety_fanchen_probe.wav", "wb") as output:
    output.write(wav)
subprocess.run(["aplay", "-D", "plughw:1,0", "/tmp/aociety_fanchen_probe.wav"], check=True)
