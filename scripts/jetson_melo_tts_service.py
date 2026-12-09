"""Local neural Chinese TTS service for the Jetson Aociety hardware runtime."""

from __future__ import annotations

import io
import wave
from pathlib import Path

import numpy as np
import sherpa_onnx
from fastapi import FastAPI, HTTPException
from fastapi.responses import Response
from pydantic import BaseModel, Field


MODEL_DIR = Path("/home/haicoin/aociety-local-tts/sherpa/vits-melo-tts-zh_en")
MODEL = MODEL_DIR / "model.onnx"


class SynthesisRequest(BaseModel):
    text: str = Field(min_length=1, max_length=600)
    speed: float = Field(default=0.92, ge=0.75, le=1.2)


def load_tts() -> sherpa_onnx.OfflineTts:
    config = sherpa_onnx.OfflineTtsConfig(
        model=sherpa_onnx.OfflineTtsModelConfig(
            vits=sherpa_onnx.OfflineTtsVitsModelConfig(
                model=str(MODEL),
                lexicon=str(MODEL_DIR / "lexicon.txt"),
                tokens=str(MODEL_DIR / "tokens.txt"),
                dict_dir=str(MODEL_DIR / "dict"),
            ),
            num_threads=4,
            provider="cpu",
        )
    )
    return sherpa_onnx.OfflineTts(config)


tts = load_tts()
app = FastAPI(title="Aociety Local MeloTTS")


@app.get("/healthz")
def healthz() -> dict[str, object]:
    return {"ok": True, "model": "MeloTTS zh_en", "sample_rate": tts.sample_rate}


@app.post("/synthesize")
def synthesize(request: SynthesisRequest) -> Response:
    audio = tts.generate(request.text.strip(), sid=0, speed=request.speed)
    if len(audio.samples) == 0:
        raise HTTPException(status_code=502, detail="MeloTTS returned no samples")
    pcm = (np.clip(np.asarray(audio.samples), -1.0, 1.0) * 32767).astype(np.int16)
    output = io.BytesIO()
    with wave.open(output, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(audio.sample_rate)
        wav.writeframes(pcm.tobytes())
    return Response(output.getvalue(), media_type="audio/wav")
