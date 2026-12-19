"""Small, persistent MVP for the player's offline digital-twin loop.

This deliberately remains local and deterministic: the game can demonstrate a
complete offline -> inbox -> follow-up loop without pretending that an unseen
multiplayer simulation has occurred.  Dialogue is still delegated to the
existing DeepSeek resident route by the API layer.
"""

from __future__ import annotations

import json
import time
import uuid
from pathlib import Path
from threading import RLock
from typing import Any


DEFAULT_PROFILE = {
    "traits": ["gentle", "curious"],
    "interests": ["flowers", "walking", "music"],
    "mood": "calm",
}

RESIDENT_PROFILES: dict[str, dict[str, Any]] = {
    "npc_01": {
        "traits": ["gentle", "observant", "quiet"],
        "interests": ["books", "walking", "sunset"],
    },
    "npc_02": {
        "traits": ["warm", "curious", "lively"],
        "interests": ["flowers", "cooking", "walking"],
    },
    "npc_03": {"traits": ["lively", "shy"], "interests": ["dancing", "music", "walking"]},
    "npc_04": {"traits": ["steady", "observant"], "interests": ["flowers", "walking"]},
    "npc_05": {"traits": ["gentle", "curious"], "interests": ["stories", "sunset"]},
    "npc_06": {"traits": ["quiet", "gentle"], "interests": ["music", "walking"]},
}

EVENTS = (
    ("flower_garden", "花园", "flower_garden", "在花丛旁停留，注意到一株刚开放的小花。"),
    ("forest_walk", "林间小路", "forest_walk", "沿着林间小路散步，听见风吹过树叶。"),
    ("bench_rest", "湖边长椅", "bench_rest", "在长椅上短暂休息，整理今天的心情。"),
    ("night_lamp_chat", "暖灯小屋外", "night_lamp_chat", "在暖灯旁和邻居交换了一句近况。"),
)


class OfflineAutonomyService:
    def __init__(self, state_file: Path) -> None:
        self._state_file = state_file
        self._lock = RLock()
        self._state = self._load()

    def _default_state(self) -> dict[str, Any]:
        return {
            "profile": dict(DEFAULT_PROFILE),
            "mode": "player_controlled",
            "current_area": "森林小镇",
            "last_activity_ms": 0,
            "cursor": 0,
            "events": [],
        }

    def _load(self) -> dict[str, Any]:
        try:
            raw = json.loads(self._state_file.read_text(encoding="utf-8"))
        except FileNotFoundError:
            return self._default_state()
        if (not isinstance(raw, dict) or not isinstance(raw.get("profile"), dict)
                or not isinstance(raw.get("cursor"), int) or not isinstance(raw.get("events"), list)
                or not all(isinstance(row, dict) for row in raw["events"])):
            raise ValueError("invalid_autonomy_state")
        return {**self._default_state(), **raw}

    def _save(self) -> None:
        self._state_file.parent.mkdir(parents=True, exist_ok=True)
        tmp = self._state_file.with_suffix(".tmp")
        tmp.write_text(json.dumps(self._state, ensure_ascii=False, indent=2), encoding="utf-8")
        tmp.replace(self._state_file)

    @staticmethod
    def _tags(value: Any) -> set[str]:
        return {str(item).strip().lower() for item in value if str(item).strip()} if isinstance(value, list) else set()

    def update_profile(self, profile: dict[str, Any] | None) -> dict[str, Any]:
        with self._lock:
            candidate = profile if isinstance(profile, dict) else {}
            current = dict(self._state["profile"])
            for key in ("traits", "interests"):
                if isinstance(candidate.get(key), list):
                    current[key] = [str(item).strip()[:40] for item in candidate[key] if str(item).strip()][:12]
            if isinstance(candidate.get("mood"), str):
                current["mood"] = candidate["mood"].strip()[:40]
            self._state["profile"] = current
            self._save()
            return dict(current)

    def match(self, npc_id: str, profile: dict[str, Any] | None = None) -> dict[str, Any]:
        resident = RESIDENT_PROFILES.get(npc_id, {})
        active = profile or self._state["profile"]
        interests = self._tags(active.get("interests"))
        traits = self._tags(active.get("traits"))
        resident_interests = self._tags(resident.get("interests"))
        resident_traits = self._tags(resident.get("traits"))
        shared_i = sorted(interests & resident_interests)
        shared_t = sorted(traits & resident_traits)
        interest_score = len(shared_i) / max(1, len(resident_interests))
        trait_score = len(shared_t) / max(1, len(resident_traits))
        score = round(min(1.0, 0.55 * interest_score + 0.45 * trait_score), 2)
        stage = "glance" if score < 0.35 else "greeting" if score < 0.70 else "conversation"
        reasons = [f"shared_interest:{tag}" for tag in shared_i] + [f"shared_trait:{tag}" for tag in shared_t]
        return {"npc_id": npc_id, "score": score, "stage": stage, "reasons": reasons}

    def start(self, profile: dict[str, Any] | None = None) -> dict[str, Any]:
        with self._lock:
            if profile is not None:
                self.update_profile(profile)
            self._state["mode"] = "offline_autonomous"
            self._state["last_activity_ms"] = int(time.time() * 1000)
            self._save()
            return self.status()

    def stop(self) -> dict[str, Any]:
        with self._lock:
            self._state["mode"] = "player_controlled"
            self._save()
            return self.status()

    def tick(self, *, once: bool = False) -> dict[str, Any] | None:
        with self._lock:
            if not once and self._state["mode"] != "offline_autonomous":
                return None
            cursor = int(self._state.get("cursor", 0))
            index = cursor % len(EVENTS)
            event_type, location, screenshot_hint, summary = EVENTS[index]
            order = ("npc_02", "npc_01", "npc_06", "npc_05", "npc_04", "npc_03")
            npc_id = order[cursor % len(order)]
            match = self.match(npc_id)
            event = {
                "event_id": uuid.uuid4().hex,
                "timestamp_ms": int(time.time() * 1000),
                "type": "resident_encounter" if match["stage"] != "glance" else event_type,
                "location": location,
                "npc_id": npc_id,
                "participants": ["ecy", npc_id],
                "match_score": match["score"],
                "match_stage": match["stage"],
                "match_reasons": match["reasons"],
                "summary": summary,
                "dialogue_excerpt": [],
                "screenshot_hint": screenshot_hint,
                "read": once,
                "saved": False,
            }
            self._state["events"] = (list(self._state.get("events", [])) + [event])[-40:]
            self._state["cursor"] = cursor + 1
            self._state["current_area"] = location
            self._state["last_activity_ms"] = event["timestamp_ms"]
            self._save()
            return dict(event)

    def inbox(self, limit: int = 20) -> list[dict[str, Any]]:
        with self._lock:
            return list(reversed(self._state.get("events", [])[-max(1, min(limit, 40)):]))

    def acknowledge(self, event_id: str, saved: bool = False) -> dict[str, Any] | None:
        with self._lock:
            for event in self._state.get("events", []):
                if event.get("event_id") == event_id:
                    event["read"] = True
                    event["saved"] = bool(saved)
                    self._save()
                    return dict(event)
        return None

    def recent_events(self, limit: int = 3) -> list[dict[str, Any]]:
        with self._lock:
            return list(self._state["events"][-limit:]) if limit > 0 else []

    def status(self) -> dict[str, Any]:
        with self._lock:
            return {
                "mode": self._state.get("mode", "player_controlled"),
                "profile": dict(self._state.get("profile", {})),
                "current_area": self._state.get("current_area", ""),
                "last_activity_ms": self._state.get("last_activity_ms", 0),
                "unread_count": sum(not event.get("read") for event in self._state.get("events", [])),
            }
