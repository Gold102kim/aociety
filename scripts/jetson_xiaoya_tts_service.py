"""Jetson-local low-latency Chinese TTS with dialogue-focused text normalisation.

Piper XiaoYa is fast enough for hands-free dialogue, but its default front end
often gives short colloquial phrases a literal, fragmented reading.  Keep the
model local and normalise only known conversational forms before synthesis.
"""

from __future__ import annotations

import io
import re
import wave
from pathlib import Path

import numpy as np
import sherpa_onnx
from fastapi import FastAPI
from fastapi.responses import Response
from pydantic import BaseModel, Field


MODEL_ROOT = Path.home() / "aociety-local-tts/piper/vits-piper-zh_CN-xiao_ya-medium"
config = sherpa_onnx.OfflineTtsConfig(
    model=sherpa_onnx.OfflineTtsModelConfig(
        vits=sherpa_onnx.OfflineTtsVitsModelConfig(
            model=f"{MODEL_ROOT}/zh_CN-xiao_ya-medium.onnx",
            tokens=f"{MODEL_ROOT}/tokens.txt",
            lexicon=f"{MODEL_ROOT}/lexicon.txt",
        ),
        num_threads=4,
        provider="cpu",
    )
)
tts = sherpa_onnx.OfflineTts(config)
app = FastAPI()


def naturalise(text: str) -> str:
    """Make casual Chinese phrases unambiguous to the compact local G2P."""
    value = re.sub(r"\s+", " ", text.strip())
    value = value.replace("Ecy", "艾希").replace("ECY", "艾希")
    value = value.replace("AI", "人工智能")
    # Avoid the literal and awkward reading of colloquial '呆一会'.
    value = re.sub(r"呆一会(?!儿)", "待一小会儿", value)
    value = re.sub(r"一会(?!儿)", "一小会儿", value)
    # A short pause before a gentle suggestion sounds less like a prompt readout.
    value = re.sub(r"(如果你愿意)(?=[，。！？])", r"\1，", value)
    value = re.sub(r"([，；：])\s*", r"\1 ", value)
    return value


class Request(BaseModel):
    text: str = Field(min_length=1, max_length=400)
    speed: float = Field(default=1.05, ge=0.85, le=1.20)


@app.get("/healthz")
def health() -> dict[str, object]:
    return {
        "ok": True,
        "model": "Piper XiaoYa Medium + conversational normalisation",
        "sample_rate": tts.sample_rate,
    }


@app.post("/synthesize")
def synthesise(request: Request) -> Response:
    audio = tts.generate(naturalise(request.text), sid=0, speed=request.speed)
    pcm = (np.clip(np.asarray(audio.samples), -1, 1) * 32767).astype(np.int16)
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(audio.sample_rate)
        wav.writeframes(pcm.tobytes())
    return Response(buffer.getvalue(), media_type="audio/wav")
