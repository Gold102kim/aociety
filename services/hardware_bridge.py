"""Adapter between the Jetson care runtime and the Aociety game service."""

from __future__ import annotations

import json
import os
import threading
import time
from typing import Any
from urllib.error import URLError
from urllib.request import ProxyHandler, build_opener, urlopen

from .ark_client import ArkClient, DEEPSEEK_MODEL_ID, DEEPSEEK_PROVIDER


class HardwareCareBridge:
    """Keep hardware sensing local while the game owns Ecy's dialogue model."""

    def __init__(self, ark: ArkClient) -> None:
        self.ark = ark
        self.hardware_url = os.getenv(
            # mDNS survives the Jetson moving between home and lab Wi-Fi.
            "AOCIETY_HARDWARE_URL", "http://haicoin-desktop.local:8090"
        ).rstrip("/")
        self._lock = threading.Lock()
        self._seen: set[str] = set()
        self._latest_risk: dict[str, Any] = {}
        self._latest_care: dict[str, Any] = {}
        self._game_context: dict[str, Any] = {}
        self._last_error = ""
        self._last_poll_ms = 0

    def update_game_context(self, context: dict[str, Any]) -> dict[str, Any]:
        safe = {
            "world_time": str(context.get("world_time", ""))[:40],
            "weather": str(context.get("weather", ""))[:40],
            "player_location": context.get("player_location", {}),
            "nearby_residents": list(context.get("nearby_residents", []))[:5],
            "last_npc_dialogues": list(context.get("last_npc_dialogues", []))[-5:],
            "recent_offline_events": list(context.get("recent_offline_events", []))[-3:],
            "updated_ms": int(time.time() * 1000),
        }
        with self._lock:
            self._game_context = safe
        return safe

    def poll(self) -> dict[str, Any]:
        try:
            # The development PC may have an HTTP proxy configured. Jetson
            # mDNS/LAN traffic must never be sent through that proxy.
            with build_opener(ProxyHandler({})).open(
                f"{self.hardware_url}/events?limit=50", timeout=2.5
            ) as response:
                payload = json.loads(response.read().decode("utf-8"))
            events = payload.get("events", []) if isinstance(payload, dict) else []
            self.ingest_events(events)
            with self._lock:
                self._last_error = ""
                self._last_poll_ms = int(time.time() * 1000)
            return self.status()
        except (URLError, TimeoutError, OSError, ValueError) as error:
            with self._lock:
                self._last_error = str(error)[:240]
                self._last_poll_ms = int(time.time() * 1000)
            return self.status()

    def ingest_events(self, events: list[dict[str, Any]]) -> None:
        for event in events if isinstance(events, list) else []:
            if not isinstance(event, dict):
                continue
            # Pi runtime versions expose either the internal EventBus shape
            # (type/payload) or the public compact shape (event_type/summary).
            event_type = str(event.get("type") or event.get("event_type") or "")
            timestamp = int(event.get("timestamp_ms", 0) or 0)
            event_id = f"{event_type}:{timestamp}"
            with self._lock:
                if event_id in self._seen:
                    continue
                self._seen.add(event_id)
                if len(self._seen) > 512:
                    self._seen = set(list(self._seen)[-256:])
                payload = event.get("payload", {})
                if not isinstance(payload, dict):
                    payload = {}
                if event_type == "RiskUpdate" and isinstance(payload, dict):
                    self._latest_risk = dict(payload)
                elif event_type == "CarePlanReady" and isinstance(payload, dict):
                    self._latest_care = {
                        "event_id": event_id,
                        "timestamp_ms": timestamp,
                        **payload,
                    }
                elif event_type in {"trigger", "manual", "care"}:
                    # The compact endpoint is intentionally lossy, so retain
                    # the available reason/risk and let the game DeepSeek
                    # produce the actual spoken Ecy reply.
                    self._latest_care = {
                        "event_id": event_id,
                        "timestamp_ms": timestamp,
                        "care_plan": {
                            "text": str(event.get("summary", "")),
                            "style": "warm",
                            "decision": "CARE",
                        },
                        "reason": {
                            "pattern": ",".join(str(tag) for tag in event.get("tags", [])),
                            **(event.get("risk", {}) if isinstance(event.get("risk"), dict) else {}),
                        },
                    }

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
        offline_events = context.get("recent_offline_events", [])
        event_context = ""
        if offline_events:
            summaries = [
                str(row.get("summary", "")).strip()
                for row in offline_events
                if isinstance(row, dict) and str(row.get("summary", "")).strip()
            ]
            if summaries:
                event_context = "最近游戏中真实发生的离线分身事件：" + "；".join(summaries[-2:]) + "。"
        event_text = (
            "硬件端的多模态关怀策略刚触发。"
            f"风险信号：V={signal.get('V', 0):.2f}，A={signal.get('A', 0):.2f}，"
            f"T={signal.get('T', 'unknown')}，S={signal.get('S', 0):.2f}。"
            f"触发模式：{signal.get('pattern', 'hardware_care')}。"
            "请作为 Ecy 的数字分身投影，温和自然地先共情再给一个轻建议；"
            "可偶尔自然提及小镇居民最近的一件小事，但不要编造设定、不要说自己在监测用户。"
            + event_context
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
                "recent_dialogue": context.get("last_npc_dialogues", []),
                "request_nonce": care.get("event_id", "hardware-care"),
            }
        )
        if not generated:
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
                "hardware_url": self.hardware_url,
                "last_error": self._last_error,
                "last_poll_ms": self._last_poll_ms,
                "risk": dict(self._latest_risk),
                "care_pending": bool(self._latest_care),
                "game_context": dict(self._game_context),
            }
