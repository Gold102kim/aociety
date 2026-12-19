"""Adapter between the Jetson care runtime and the Aociety game service."""

from __future__ import annotations

import json
import os
import math
import threading
import time
from typing import Any
from urllib.error import URLError
from urllib.request import ProxyHandler, build_opener

from .forest_residents import ForestResidentService, RESIDENTS
from .ark_client import ArkClient, DEEPSEEK_MODEL_ID, DEEPSEEK_PROVIDER


class HardwareCareBridge:
    """Keep hardware sensing local while the game owns Ecy's dialogue model."""

    def __init__(self, ark: ArkClient) -> None:
        self.ark = ark
        self.hardware_url = os.getenv("AOCIETY_HARDWARE_URL", "").rstrip("/")
        self._lock = threading.Lock()
        self._latest_ms = {"risk": 0, "care": 0}
        self._latest_risk: dict[str, Any] = {}
        self._latest_care: dict[str, Any] = {}
        self._game_context: dict[str, Any] = {}
        self._last_error = ""
        self._last_poll_ms = 0

    @staticmethod
    def scene(context: dict[str, Any]) -> dict[str, Any]:
        nearby = context.get("nearby_residents")
        return {
            "world_time": str(context.get("world_time", ""))[:40],
            "weather": str(context.get("weather", ""))[:40],
            "nearby_residents": [
                row["npc_id"] for row in nearby[:5]
                if isinstance(row, dict) and isinstance(row.get("npc_id"), str)
                and row["npc_id"] in RESIDENTS
            ] if isinstance(nearby, list) else [],
        }

    def update_game_context(self, context: dict[str, Any]) -> dict[str, Any]:
        safe = self.scene(context)
        with self._lock:
            self._game_context = safe
        return safe

    def poll(self) -> dict[str, Any]:
        if not self.hardware_url:
            return {"ok": False, "last_error": "hardware_not_configured"}
        try:
            # The development PC may have an HTTP proxy configured. Jetson
            # mDNS/LAN traffic must never be sent through that proxy.
            with build_opener(ProxyHandler({})).open(
                f"{self.hardware_url}/events?limit=50", timeout=2.5
            ) as response:
                payload = json.loads(response.read(512 * 1024).decode("utf-8"))
            if not isinstance(payload, dict) or not isinstance(payload.get("events"), list):
                raise ValueError("invalid_events")
            self.ingest_events(payload["events"])
            error = ""
        except (URLError, TimeoutError, OSError, ValueError, RecursionError):
            error = "hardware_unavailable"
        with self._lock:
            self._last_error = error
            self._last_poll_ms = int(time.time() * 1000)
            if error:
                self._latest_care = {}
                self._latest_risk = {}
        return self.status()

    def ingest_events(self, events: list[dict[str, Any]]) -> None:
        for event in events:
            if not isinstance(event, dict):
                continue
            kind = str(event.get("type") or event.get("event_type") or "")
            if kind not in ("RiskUpdate", "CarePlanReady", "trigger", "manual", "care"):
                continue
            try:
                timestamp = int(event.get("timestamp_ms", 0))
            except (TypeError, ValueError, OverflowError):
                continue
            payload = event.get("payload")
            if kind in ("RiskUpdate", "CarePlanReady") and not isinstance(payload, dict):
                continue
            channel = "risk" if kind == "RiskUpdate" else "care"
            with self._lock:
                # The compact feed may be newest first and repeats the last 50 events.
                if timestamp <= self._latest_ms[channel]:
                    continue
                self._latest_ms[channel] = timestamp
                if kind == "RiskUpdate":
                    self._latest_risk = self._signal(payload)
                    continue
                if kind == "CarePlanReady":
                    reason = payload.get("reason")
                    plan = payload.get("care_plan")
                else:
                    reason = event.get("risk")
                    plan = {"decision": "CARE", "style": "warm",
                            "text": str(event.get("summary", ""))[:240]}
                self._latest_care = {
                    "event_id": f"{kind}:{timestamp}",
                    "care_plan": plan if isinstance(plan, dict) else {},
                    "reason": self._signal(reason),
                }

    @staticmethod
    def _signal(raw: Any) -> dict[str, Any]:
        if not isinstance(raw, dict):
            return {}
        result = {}
        for key in ("V", "A", "S"):
            try:
                number = float(raw.get(key))
            except (TypeError, ValueError, OverflowError):
                continue
            if math.isfinite(number):
                result[key] = number
        if isinstance(raw.get("T"), str):
            result["T"] = raw["T"][:40]
        return result

    def resolve_latest_care(self) -> dict[str, Any]:
        with self._lock:
            care = dict(self._latest_care)
            risk = dict(self._latest_risk)
            context = dict(self._game_context)
            # A care event is single-delivery.  Repeated UI polling must not
            # turn into repeated DeepSeek requests or repeated speech.
            self._latest_care = {}
        if not care:
            return {"ok": True, "triggered": False, "source": "hardware"}

        reason = care.get("reason", {}) if isinstance(care.get("reason"), dict) else {}
        plan = care.get("care_plan", {}) if isinstance(care.get("care_plan"), dict) else {}
        signal = {**risk, **reason}
        if str(plan.get("decision", "CARE")).upper() != "CARE":
            return {"ok": True, "triggered": False, "source": "hardware"}
        # Keep raw measurements, sensor text and dialogue history off the model route.
        event_text = (
            "收到一次陪伴提醒。请以 Ecy 的口吻自然地问候玩家，给对方选择是否聊天的空间。"
            "不要推测玩家的情绪、健康或处境。"
        )
        generated = self.ark.generate_forest_resident_reply(
            {
                "resident": {
                    "id": "ecy",
                    "name": "Ecy",
                    "personality": "温柔、敏锐、尊重边界的数字分身；会把小镇里的日常带给玩家。",
                    "daily_role": "玩家在硬件端与游戏内共享的陪伴角色",
                },
                "mode": "player",
                "live_event": event_text,
                "scene": context,
                "recent_dialogue": [],
                "request_nonce": care.get("event_id", "hardware-care"),
            }
        )
        if not ForestResidentService.is_verified_llm_result(generated):
            return {
                "ok": False,
                "triggered": True,
                "source": "error",
                "provider": DEEPSEEK_PROVIDER,
                "model": DEEPSEEK_MODEL_ID,
                "error_code": "llm_unavailable",
                "hardware_plan": plan,
                "risk": signal,
            }
        reply = str(generated.get("reply", "")).strip()
        return {
            "ok": bool(reply),
            "triggered": bool(reply),
            "event_id": care.get("event_id", ""),
            "npc_id": "ecy",
            "npc_line": reply,
            "mood": str(generated.get("mood", "关怀")),
            "action": "speak_kindly",
            "source": "llm",
            "provider": str(generated.get("_meta_provider", DEEPSEEK_PROVIDER)),
            "model": str(generated.get("_meta_model", DEEPSEEK_MODEL_ID)),
            "hardware_plan": plan,
            "risk": signal,
            "game_context": context,
        }

    def status(self) -> dict[str, Any]:
        with self._lock:
            return {
                "ok": not bool(self._last_error),
                "last_error": self._last_error,
                "last_poll_ms": self._last_poll_ms,
                "risk": dict(self._latest_risk),
                "care_pending": bool(self._latest_care),
                "game_context": dict(self._game_context),
            }
