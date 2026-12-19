"""A/B candidate: Fanchen-C Chinese VITS on the same low-latency ONNX runtime."""

from __future__ import annotations

import io
import wave
from pathlib import Path

import numpy as np
import sherpa_onnx
from fastapi import FastAPI
from fastapi.responses import Response
from pydantic import BaseModel, Field


ROOT = Path.home() / "aociety-local-tts/fanchen"
config = sherpa_onnx.OfflineTtsConfig(
    model=sherpa_onnx.OfflineTtsModelConfig(
        vits=sherpa_onnx.OfflineTtsVitsModelConfig(
            model=f"{ROOT}/vits-zh-hf-fanchen-C.onnx",
            tokens=f"{ROOT}/tokens.txt",
            lexicon=f"{ROOT}/lexicon.txt",
        ),
        num_threads=4,
        provider="cpu",
    )
)
tts = sherpa_onnx.OfflineTts(config)
app = FastAPI()


class Request(BaseModel):
    text: str = Field(min_length=1, max_length=400)
    speed: float = Field(default=1.03, ge=0.85, le=1.20)


@app.get("/healthz")
def health() -> dict[str, object]:
    return {"ok": True, "model": "VITS zh-hf-fanchen-C", "sample_rate": tts.sample_rate}


@app.post("/synthesize")
def synthesise(request: Request) -> Response:
    audio = tts.generate(request.text, sid=0, speed=request.speed)
    pcm = (np.clip(np.asarray(audio.samples), -1, 1) * 32767).astype(np.int16)
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(audio.sample_rate)
        wav.writeframes(pcm.tobytes())
    return Response(buffer.getvalue(), media_type="audio/wav")
