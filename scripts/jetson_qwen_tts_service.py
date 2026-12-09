"""GPU Qwen3-TTS service for the Jetson Aociety hardware runtime."""

from __future__ import annotations

import io
import wave
from pathlib import Path

import numpy as np
import torch
import torch.nn.functional as F
from fastapi import FastAPI, HTTPException
from fastapi.responses import Response
from pydantic import BaseModel, Field
from qwen_tts import Qwen3TTSModel


MODEL_DIR = Path("/home/haicoin/aociety-qwen-tts/models/Qwen3-TTS-12Hz-0.6B-CustomVoice")


_sdpa = F.scaled_dot_product_attention


def qwen_sdpa_compat(query, key, value, *args, **kwargs):
    """Backport PyTorch 2.6's GQA flag for the Jetson 2.5 CUDA wheel."""
    if kwargs.pop("enable_gqa", False) and query.shape[-3] != key.shape[-3]:
        repeats = query.shape[-3] // key.shape[-3]
        key = key.repeat_interleave(repeats, dim=-3)
        value = value.repeat_interleave(repeats, dim=-3)
    return _sdpa(query, key, value, *args, **kwargs)


F.scaled_dot_product_attention = qwen_sdpa_compat


class SynthesisRequest(BaseModel):
    text: str = Field(min_length=1, max_length=400)
    style: str = Field(default="Speak naturally in a warm, gentle, youthful female voice.", max_length=240)


if not torch.cuda.is_available():
    raise RuntimeError("Qwen3-TTS requires the Jetson CUDA runtime")

tts = Qwen3TTSModel.from_pretrained(
    str(MODEL_DIR),
    device_map="cuda:0",
    dtype=torch.bfloat16,
    attn_implementation="eager",
)
app = FastAPI(title="Aociety Qwen3-TTS GPU")


@app.get("/healthz")
def healthz() -> dict[str, object]:
    return {
        "ok": True,
        "model": "Qwen3-TTS-12Hz-0.6B-CustomVoice",
        "device": "cuda:0",
    }


@app.post("/synthesize")
def synthesize(request: SynthesisRequest) -> Response:
    wavs, sample_rate = tts.generate_custom_voice(
        text=request.text.strip(),
        language="Chinese",
        speaker="Vivian",
        instruct=request.style.strip(),
    )
    if not wavs:
        raise HTTPException(status_code=502, detail="Qwen3-TTS returned no audio")
    pcm = (np.clip(np.asarray(wavs[0]), -1.0, 1.0) * 32767).astype(np.int16)
    output = io.BytesIO()
    with wave.open(output, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(sample_rate)
        wav.writeframes(pcm.tobytes())
    return Response(output.getvalue(), media_type="audio/wav")
