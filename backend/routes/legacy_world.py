"""Compatibility endpoints for the legacy hackathon world simulation.

Contracts are kept exactly as before (query-parameter ``/world/action`` etc.),
but the engine is created lazily via ``rt.legacy`` instead of at import time.
New features must not be added here; see docs/ARCHITECTURE.md.
"""

from __future__ import annotations

import uuid
from typing import Any

from fastapi import APIRouter, WebSocket, WebSocketDisconnect
from pydantic import BaseModel, Field

from backend.runtime import CareRuntime


class AIPulseRequest(BaseModel):
    trigger: str = "manual"
    current_district: str = ""
    player_position: dict[str, float] = Field(default_factory=dict)
    screenshot_b64: str = ""
    scene_context: dict[str, Any] = Field(default_factory=dict)


class PlayerTalkRequest(BaseModel):
    npc_id: str
    district: str = ""
    topic_id: str = ""
    approach: str = "cautious"
    intent: str = ""
    player_input: str = ""
    player_position: dict[str, float] = Field(default_factory=dict)
    screenshot_b64: str = ""
    scene_context: dict[str, Any] = Field(default_factory=dict)
    audio_base64: str = ""
    audio_format: str = ""
    voice: str = ""
    voice_name_cn: str = ""


def _scene(district: str, position: dict, screenshot: str, context: dict) -> dict[str, Any]:
    return {
        "current_district": district,
        "player_position": position,
        "screenshot_b64": screenshot,
        "scene_context": context,
    }


def build_router(rt: CareRuntime) -> APIRouter:
    router = APIRouter()

    @router.get("/world/state")
    def world_state() -> dict[str, Any]:
        return {"world_state": rt.legacy.engine.snapshot_cached()}

    @router.get("/ai/probe")
    def ai_probe() -> dict[str, Any]:
        """验证游戏世界模型链路，不触发硬件端主动关怀。"""
        return rt.care_client.probe()

    @router.post("/world/action")
    def world_action(action_type: str = "", district: str = "", payload: dict = {}) -> dict[str, Any]:  # noqa: B006
        result = rt.legacy.engine.action(action_type, district, payload)
        return {"message": result.message, "world_state": result.world_state}

    @router.post("/world/end_day")
    def world_end_day() -> dict[str, Any]:
        result = rt.legacy.engine.end_day()
        return {"message": result.message, "world_state": result.world_state}

    @router.post("/world/reset")
    def world_reset() -> dict[str, Any]:
        result = rt.legacy.engine.reset_world()
        return {"message": result.message, "world_state": result.world_state}

    @router.post("/ai/pulse")
    def ai_pulse(req: AIPulseRequest) -> dict[str, Any]:
        result = rt.legacy.engine.ai_pulse(
            trigger=req.trigger,
            allow_live_llm=req.trigger not in {"scheduled", "scheduled_scene"},
            scene_observation=_scene(req.current_district, req.player_position, req.screenshot_b64, req.scene_context),
        )
        return {"message": result.message, "world_state": result.world_state}

    @router.post("/npc/player_talk")
    def npc_player_talk(req: PlayerTalkRequest) -> dict[str, Any]:
        result = rt.legacy.engine.player_talk(
            req.npc_id, req.district, req.topic_id, req.approach, req.intent, req.player_input,
            scene_observation=_scene(req.district, req.player_position, req.screenshot_b64, req.scene_context),
        )
        return {
            "message": result.message,
            "world_state": result.world_state,
            "dialogue": result.world_state.get("last_dialogue", {}),
        }

    @router.get("/npc/list")
    def npc_list() -> dict[str, Any]:
        return {"npcs": rt.legacy.engine.state.get("npcs", [])}

    @router.get("/npc/{npc_id}")
    def npc_detail(npc_id: str) -> dict[str, Any]:
        npc = rt.legacy.find_npc(npc_id)
        return {"npc": npc} if npc else {"error": "NPC not found"}

    @router.websocket("/ws/world")
    async def world_websocket(ws: WebSocket) -> None:
        await ws.accept()
        client_id = str(uuid.uuid4())
        rt.websockets[client_id] = ws
        try:
            while True:
                data = await ws.receive_json()
                kind = data.get("type", "")
                if kind == "get_state":
                    await ws.send_json({"type": "world_state", "data": rt.legacy.engine.snapshot_cached()})
                elif kind == "action":
                    result = rt.legacy.engine.action(
                        data.get("action_type", ""), data.get("district", ""), data.get("payload", {})
                    )
                    await ws.send_json({"type": "world_state", "data": result.world_state})
        except WebSocketDisconnect:
            pass
        finally:
            rt.websockets.pop(client_id, None)

    return router
