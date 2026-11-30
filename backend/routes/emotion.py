"""Emotion analysis, care lines and the emotion WebSocket."""

from __future__ import annotations

import base64
import time
import uuid
from typing import Any

from fastapi import APIRouter, WebSocket, WebSocketDisconnect
from pydantic import BaseModel, Field

from backend.local_affect import local_expression, local_transcript
from backend.runtime import CareRuntime
from services.tts_service import SWEET_VOICES


class EmotionFrameIn(BaseModel):
    """情感帧输入 — UE5 / 硬件管线采集后发送"""

    image_base64: str = ""
    audio_base64: str = ""
    text_hint: str = ""
    timestamp_ms: int = Field(default_factory=lambda: int(time.time() * 1000))


class EmotionOut(BaseModel):
    emotion: str = "unknown"
    valence: float = 0.5
    arousal: float = 0.0
    support_need: float = 0.0
    trend: dict[str, Any] = Field(default_factory=dict)
    confidence_gap: float = 0.0
    top_candidates: list[dict[str, Any]] = Field(default_factory=list)
    degraded: bool = True
    source_models: dict[str, Any] = Field(default_factory=dict)


class CareRequest(BaseModel):
    npc_id: str = ""
    scene_context: dict[str, Any] = Field(default_factory=dict)


class CareResponse(BaseModel):
    npc_line: str = ""
    action: str = ""
    care_level: str = "nudge"
    duration_seconds: float = 5.0
    # Optional voice payload used by the UE client.
    audio_base64: str = ""
    audio_format: str = "mp3"
    voice: str = ""
    voice_name_cn: str = ""


def rule_based_care(affect: dict, npc_profile: dict) -> CareResponse:
    del npc_profile
    support = affect.get("support_need", 0.0)
    if support > 0.8:
        return CareResponse(npc_line="…你还好吗？要不要坐会儿？", action="offer_seat", care_level="guard", duration_seconds=12.0)
    if support > 0.6:
        return CareResponse(npc_line="看你脸色不太好，今天是不是太拼了？", action="speak_kindly", care_level="care", duration_seconds=8.0)
    if support > 0.4:
        return CareResponse(npc_line="来，刚烤的面包，趁热吃。", action="offer_food", care_level="nudge", duration_seconds=5.0)
    return CareResponse(npc_line="", action="none", care_level="nudge")


def build_router(rt: CareRuntime) -> APIRouter:
    router = APIRouter()

    def care_for(npc_id: str) -> CareResponse:
        affect = rt.affect.latest_packet()
        profile = rt.npc_profile(npc_id)
        if rt.care_client.enabled:
            result = rt.care_client.generate_care_dialogue(npc_profile=profile, player_emotion=affect)
            if result:
                return CareResponse(**result)
        return rule_based_care(affect, profile)

    @router.post("/emotion/analyze", response_model=EmotionOut)
    def analyze_emotion(frame: EmotionFrameIn) -> Any:
        """单帧多模态情感：本地视觉/ASR + 云端模型，失败时回退本地规则。"""
        if not rt.enable_emotion:
            return EmotionOut(degraded=True)
        ts = frame.timestamp_ms or int(time.time() * 1000)

        _face, expr_label, expr_conf = local_expression(frame.image_base64)
        if frame.image_base64:
            rt.duplex_tap.push_frame(frame.image_base64)
        audio_text = "" if frame.text_hint else local_transcript(frame.audio_base64)
        combined_text = frame.text_hint or audio_text or ""

        model_result = rt.emotion_model.analyze_emotion(text_hint=combined_text, image_base64=frame.image_base64)
        if isinstance(model_result, dict) and model_result.get("emotion", "unknown") != "unknown":
            emotion = model_result.get("emotion", "neutral")
            confidence = model_result.get("confidence", 0.5)
            packet = rt.affect.update(
                timestamp_ms=ts,
                emotion=emotion,
                valence=model_result.get("valence", 0.5),
                arousal=model_result.get("arousal", 0.0),
                confidence_gap=confidence,
                top_candidates=model_result.get("top_candidates", [{"label": emotion, "score": confidence}]),
                source_models={"emotion": "glm-5.2", "va": "glm-5.2"},
                degraded=False,
            )
        else:
            packet = rt.affect.build_packet(
                timestamp_ms=ts,
                image_data_url=f"data:image/jpeg;base64,{frame.image_base64}" if frame.image_base64 else "",
                width=640,
                height=480,
                audio_features=[],
                audio_pcm16_base64=frame.audio_base64 or "",
                sample_rate=16_000,
                text_hint=combined_text,
                legacy_remote_result=None,
                local_expr_label=expr_label,
                local_expr_conf=expr_conf,
            )
        return EmotionOut(**packet)

    @router.post("/emotion/care", response_model=CareResponse)
    def get_npc_care(req: CareRequest) -> Any:
        return care_for(req.npc_id)

    @router.post("/emotion/care_with_voice", response_model=CareResponse)
    def get_npc_care_with_voice(req: CareRequest) -> Any:
        """Same care policy as /emotion/care, plus synthesized MP3 when available."""
        care = care_for(req.npc_id)
        if not care.npc_line:
            return care
        audio = rt.tts.synthesize(care.npc_line)
        if audio:
            care.audio_base64 = base64.b64encode(audio).decode("utf-8")
            care.audio_format = "mp3"
            care.voice = rt.tts.voice_name
            care.voice_name_cn = SWEET_VOICES[rt.tts.voice_name][2]
        return care

    @router.get("/emotion/state")
    def get_emotion_state() -> dict[str, Any]:
        return rt.affect.latest_packet()

    @router.post("/emotion/reset")
    def reset_emotion() -> dict[str, str]:
        rt.reset_affect()
        return {"status": "ok"}

    @router.websocket("/ws/emotion")
    async def emotion_websocket(ws: WebSocket) -> None:
        await ws.accept()
        client_id = str(uuid.uuid4())
        rt.websockets[client_id] = ws
        try:
            while True:
                frame = EmotionFrameIn(**(await ws.receive_json()))
                # The packet is built locally; the old per-frame model call
                # discarded its result and only spent provider quota.
                packet = rt.affect.build_packet(
                    timestamp_ms=frame.timestamp_ms or int(time.time() * 1000),
                    image_data_url=f"data:image/jpeg;base64,{frame.image_base64}" if frame.image_base64 else "",
                    width=640,
                    height=480,
                    audio_features=[],
                    audio_pcm16_base64=frame.audio_base64 or "",
                    sample_rate=16_000,
                    text_hint=frame.text_hint or "",
                    legacy_remote_result=None,
                    local_expr_label="neutral",
                    local_expr_conf=0.5,
                )
                await ws.send_json(packet)
        except WebSocketDisconnect:
            pass
        except Exception:
            pass
        finally:
            rt.websockets.pop(client_id, None)

    return router
