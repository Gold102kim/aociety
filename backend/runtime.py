"""Process-wide state of the hardware-care service (port 8010).

Every mutable object the routes share lives on one ``CareRuntime`` instance so
that reset/override is explicit: routes read ``rt.<field>`` at call time, tests
replace fields on the instance, and ``reset_affect()`` really clears state
(the old ``/emotion/reset`` only rebound a local variable, AOCI-4).
"""

from __future__ import annotations

import os
import time
from typing import Any

from backend.affect_runtime import AffectRuntime
from backend.glm_adapter import DuplexAffectTap, GlmEmotionAdapter
from services.ark_client import ArkClient
from services.forest_residents import RESIDENTS
from services.legacy_world import LegacyWorld
from services.tts_service import TTSService

AFFECT_WINDOW_MS = 10_000


class SimpleMemoryStore:
    """In-memory key-value store with substring search (OpenClaw placeholder)."""

    def __init__(self) -> None:
        self._store: dict[str, dict] = {}

    def search(self, query: str = "", limit: int = 10) -> list:
        needle = query.lower()
        results = []
        for key, entry in self._store.items():
            if needle in key.lower() or needle in str(entry.get("value", "")).lower():
                results.append({"key": key, **entry})
        return results[:limit]

    def store(self, key: str = "", value: str = "", tags: list[str] | None = None) -> None:
        self._store[key] = {"value": value, "tags": tags or [], "timestamp": time.time()}


def _env_flag(name: str, default: str) -> bool:
    return os.environ.get(name, default).strip() in {"1", "true", "yes"}


class CareRuntime:
    def __init__(self) -> None:
        self.enable_emotion = _env_flag("ENABLE_EMOTION", "1")
        self.affect = AffectRuntime(window_ms=AFFECT_WINDOW_MS)
        self.emotion_model = GlmEmotionAdapter(timeout_sec=10.0)
        self.duplex_tap = DuplexAffectTap(window_ms=AFFECT_WINDOW_MS)
        self.care_client = ArkClient()
        self.tts = TTSService(voice_name=os.environ.get("TTS_VOICE", "xiaoxiao"))
        self.memory = SimpleMemoryStore()
        self.assessment_sessions: dict[str, dict[str, Any]] = {}
        self.websockets: dict[str, Any] = {}
        self.legacy = LegacyWorld(pulse_interval_seconds=int(os.environ.get("WORLD_PULSE_SECONDS", "60")))

    def reset_affect(self) -> None:
        self.affect = AffectRuntime(window_ms=AFFECT_WINDOW_MS)
        self.duplex_tap.reset()

    def npc_profile(self, npc_id: str) -> dict[str, Any]:
        """Profile used to voice care lines.

        Forest residents come from the live resident catalog. Only unknown ids
        fall back to the legacy simulation, so the demo's residents are never
        voiced with the old hackathon personas (npc_01 resolved to a legacy
        stock-market character).
        """
        if not npc_id:
            return {}
        resident = RESIDENTS.get(npc_id)
        if resident:
            return dict(resident)
        return dict(self.legacy.find_npc(npc_id) or {})
