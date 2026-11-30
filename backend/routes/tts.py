"""Text-to-speech voice selection and synthesis."""

from __future__ import annotations

import base64
from typing import Any

from fastapi import APIRouter
from pydantic import BaseModel

from backend.runtime import CareRuntime
from services.tts_service import SWEET_VOICES


class TTSRequest(BaseModel):
    text: str
    voice: str = "xiaoxiao"


class TTSResponse(BaseModel):
    audio_base64: str = ""
    audio_format: str = "mp3"
    voice: str = "xiaoxiao"
    voice_name_cn: str = "晓晓"
    duration_estimate: float = 0.0
    text: str = ""


def _voice_name_cn(voice: str) -> str:
    return SWEET_VOICES.get(voice, ("", "", "晓晓", ""))[2]


def build_router(rt: CareRuntime) -> APIRouter:
    router = APIRouter()

    @router.get("/tts/voices")
    def list_tts_voices() -> dict[str, Any]:
        return {"voices": rt.tts.list_voices(), "current": rt.tts.voice_name}

    @router.post("/tts/voices/{voice_name}")
    def set_tts_voice(voice_name: str) -> dict[str, Any]:
        if rt.tts.set_voice(voice_name):
            return {"status": "ok", "current": rt.tts.voice_name}
        return {"error": f"Unknown voice: {voice_name}", "available": list(rt.tts.list_voices())}

    @router.post("/tts/synthesize", response_model=TTSResponse)
    def synthesize_speech(req: TTSRequest) -> Any:
        if req.voice != rt.tts.voice_name:
            rt.tts.set_voice(req.voice)
        audio = rt.tts.synthesize(req.text)
        if not audio:
            return TTSResponse(
                text=req.text,
                voice=req.voice,
                voice_name_cn=_voice_name_cn(req.voice),
                duration_estimate=len(req.text) * 0.15,
            )
        return TTSResponse(
            audio_base64=base64.b64encode(audio).decode("utf-8"),
            audio_format="mp3",
            voice=req.voice,
            voice_name_cn=_voice_name_cn(req.voice),
            duration_estimate=len(audio) / 16000.0,
            text=req.text,
        )

    return router
