"""HTTP/WebSocket contract tests for backend/main.py.

Model clients and TTS are replaced with fakes so the suite runs offline and
without API keys. Former AOCI-4 bugs (/emotion/reset, /assessment/turn) are
covered by regression tests below.
"""

from __future__ import annotations

import base64
import copy
from typing import Any, Iterator

import pytest
from fastapi.testclient import TestClient

import backend.main as main
from backend import assessment_engine as ae
from backend.affect_runtime import AffectRuntime
from backend.routes.emotion import EmotionOut, rule_based_care
from backend.runtime import SimpleMemoryStore
from services.tts_service import SWEET_VOICES, TTSService


class FakeCareClient:
    def __init__(self, enabled: bool = False, reply: dict[str, Any] | None = None) -> None:
        self.enabled = enabled
        self.reply = reply
        self.calls: list[dict[str, Any]] = []

    def generate_care_dialogue(self, **kwargs: Any) -> dict[str, Any] | None:
        self.calls.append(kwargs)
        return self.reply

    def probe(self) -> dict[str, Any]:
        return {"ok": False, "source": "fake"}


class FakeEmotionModel:
    def __init__(self, result: dict[str, Any] | None = None) -> None:
        self.enabled = result is not None
        self.result = result
        self.calls: list[dict[str, Any]] = []

    def analyze_emotion(self, **kwargs: Any) -> dict[str, Any] | None:
        self.calls.append(kwargs)
        return self.result


class FakeTTS:
    voice_name = "xiaoxiao"

    def __init__(self, audio: bytes = b"") -> None:
        self.audio = audio
        self.texts: list[str] = []

    def list_voices(self) -> list[dict[str, Any]]:
        return TTSService.list_voices()

    def set_voice(self, voice_name: str) -> bool:
        if voice_name in SWEET_VOICES:
            self.voice_name = voice_name
            return True
        return False

    def synthesize(self, text: str) -> bytes:
        self.texts.append(text)
        return self.audio


@pytest.fixture
def fakes(monkeypatch: pytest.MonkeyPatch) -> dict[str, Any]:
    care = FakeCareClient()
    emotion = FakeEmotionModel()
    tts = FakeTTS()
    rt = main.runtime
    monkeypatch.setattr(rt, "care_client", care)
    monkeypatch.setattr(rt, "emotion_model", emotion)
    monkeypatch.setattr(rt, "tts", tts)
    monkeypatch.setattr(rt, "affect", AffectRuntime(window_ms=10_000))
    monkeypatch.setattr(rt, "memory", SimpleMemoryStore())
    monkeypatch.setattr(rt, "assessment_sessions", {})
    monkeypatch.setattr(rt, "enable_emotion", True)
    return {"care": care, "emotion": emotion, "tts": tts}


@pytest.fixture
def client(fakes: dict[str, Any]) -> Iterator[TestClient]:
    with TestClient(main.app) as test_client:
        yield test_client


def _push_affect(support_emotion: str, valence: float, arousal: float) -> dict[str, Any]:
    return main.runtime.affect.update(
        timestamp_ms=1_000,
        emotion=support_emotion,
        valence=valence,
        arousal=arousal,
        confidence_gap=0.2,
        top_candidates=[],
        source_models={},
        degraded=False,
    )


# ── health ────────────────────────────────────────────────────────────


def test_health_reports_flags(client: TestClient) -> None:
    body = client.get("/health").json()
    assert body["status"] == "ok"
    assert body["glm_enabled"] is False
    assert body["world_glm_enabled"] is False


# ── emotion ───────────────────────────────────────────────────────────


def test_emotion_state_defaults_to_degraded(client: TestClient) -> None:
    body = client.get("/emotion/state").json()
    assert body["emotion"] == "unknown"
    assert body["degraded"] is True


def test_analyze_uses_model_result_when_available(client: TestClient, fakes: dict[str, Any]) -> None:
    fakes["emotion"].result = {"emotion": "sad", "valence": 0.2, "arousal": 0.6, "confidence": 0.7}

    body = client.post("/emotion/analyze", json={"text_hint": "今天好累", "timestamp_ms": 5_000}).json()

    assert fakes["emotion"].calls[0]["text_hint"] == "今天好累"
    assert body["emotion"] == "sadness"  # AffectRuntime normalizes labels.
    assert body["degraded"] is False
    assert client.get("/emotion/state").json()["timestamp_ms"] == 5_000


def test_analyze_falls_back_to_local_packet_without_model(client: TestClient) -> None:
    response = client.post("/emotion/analyze", json={"text_hint": "你好"})
    assert response.status_code == 200
    body = response.json()
    assert set(EmotionOut.model_fields) <= set(body)


def test_analyze_returns_degraded_when_emotion_disabled(
    client: TestClient, fakes: dict[str, Any], monkeypatch: pytest.MonkeyPatch
) -> None:
    monkeypatch.setattr(main.runtime, "enable_emotion", False)
    body = client.post("/emotion/analyze", json={"text_hint": "x"}).json()
    assert body["degraded"] is True
    assert fakes["emotion"].calls == []


def test_emotion_reset_clears_state(client: TestClient) -> None:
    _push_affect("sad", 0.1, 0.8)
    client.post("/emotion/reset")
    assert client.get("/emotion/state").json()["emotion"] == "unknown"


@pytest.mark.parametrize(
    ("support", "action", "level"),
    [
        (0.9, "offer_seat", "guard"),
        (0.7, "speak_kindly", "care"),
        (0.5, "offer_food", "nudge"),
        (0.1, "none", "nudge"),
    ],
)
def test_rule_based_care_thresholds(support: float, action: str, level: str) -> None:
    care = rule_based_care({"support_need": support}, {})
    assert care.action == action
    assert care.care_level == level


def test_care_uses_rules_when_model_disabled(client: TestClient, fakes: dict[str, Any]) -> None:
    body = client.post("/emotion/care", json={"npc_id": "nobody"}).json()
    assert body["action"] == "none"
    assert fakes["care"].calls == []


def test_care_prefers_model_reply_and_uses_forest_resident_profile(client: TestClient, fakes: dict[str, Any]) -> None:
    fakes["care"].enabled = True
    fakes["care"].reply = {"npc_line": "要喝点热水吗？", "action": "offer_drink", "care_level": "care"}

    body = client.post("/emotion/care", json={"npc_id": "npc_01"}).json()

    assert body["npc_line"] == "要喝点热水吗？"
    profile = fakes["care"].calls[0]["npc_profile"]
    # Regression: npc_01 used to resolve to the legacy hackathon persona.
    assert profile["id"] == "npc_01"
    assert profile["name"] == "林汐"


def test_care_falls_back_to_legacy_profile_for_non_resident(client: TestClient, fakes: dict[str, Any]) -> None:
    fakes["care"].enabled = True
    fakes["care"].reply = {"npc_line": "嗯。", "action": "nod"}

    client.post("/emotion/care", json={"npc_id": "npc_03"})

    assert fakes["care"].calls[0]["npc_profile"]["id"] == "npc_03"


def test_care_with_voice_attaches_audio(client: TestClient, fakes: dict[str, Any]) -> None:
    fakes["tts"].audio = b"ID3-fake-mp3"
    _push_affect("sad", 0.0, 1.0)

    body = client.post("/emotion/care_with_voice", json={"npc_id": ""}).json()

    assert body["npc_line"]
    assert base64.b64decode(body["audio_base64"]) == b"ID3-fake-mp3"
    assert fakes["tts"].texts == [body["npc_line"]]


def test_care_with_voice_skips_tts_for_empty_line(client: TestClient, fakes: dict[str, Any]) -> None:
    body = client.post("/emotion/care_with_voice", json={"npc_id": ""}).json()
    assert body["npc_line"] == ""
    assert fakes["tts"].texts == []


# ── TTS ───────────────────────────────────────────────────────────────


def test_tts_voice_listing_and_switching(client: TestClient) -> None:
    voices = client.get("/tts/voices").json()
    assert any(v["id"] == "xiaoxiao" for v in voices["voices"])

    assert client.post("/tts/voices/xiaoyi").json() == {"status": "ok", "current": "xiaoyi"}
    assert "error" in client.post("/tts/voices/not-a-voice").json()


def test_tts_synthesize_encodes_audio(client: TestClient, fakes: dict[str, Any]) -> None:
    fakes["tts"].audio = b"\x00\x01mp3"
    body = client.post("/tts/synthesize", json={"text": "你好"}).json()
    assert base64.b64decode(body["audio_base64"]) == b"\x00\x01mp3"
    assert body["voice_name_cn"] == "晓晓"


def test_tts_synthesize_without_engine_returns_estimate(client: TestClient) -> None:
    body = client.post("/tts/synthesize", json={"text": "你好呀"}).json()
    assert body["audio_base64"] == ""
    assert body["duration_estimate"] == pytest.approx(0.45)


# ── assessment ────────────────────────────────────────────────────────


def test_assessment_start_state_and_finish(client: TestClient) -> None:
    session_id = client.post("/assessment/start").json()["session_id"]
    assert session_id

    state = client.get(f"/assessment/state/{session_id}").json()
    assert state["progress"] == 0
    assert state["turns"] == 0

    profile = client.post(f"/assessment/finish/{session_id}").json()["profile"]
    assert profile["assessment_ready"] is False


def test_assessment_unknown_session(client: TestClient) -> None:
    assert client.post("/assessment/turn", params={"session_id": "missing"}).json() == {"error": "session not found"}
    assert client.post("/assessment/finish/missing").json() == {"error": "session not found"}


def test_assessment_turn_advances_session(client: TestClient) -> None:
    start = client.post("/assessment/start").json()
    assert start["question"]
    session_id = start["session_id"]
    body = client.post("/assessment/turn", params={"session_id": session_id, "player_input": "慢慢说就好"}).json()
    assert body["finished"] is False
    assert body["question"] and body["question"] != start["question"]
    assert 0 < body["progress"] < 1


def test_assessment_turn_accepts_ue_json_body(client: TestClient) -> None:
    """UE posts {"session_id","player_input"} as JSON (AocietyClientSubsystem.cpp)."""
    session_id = client.post("/assessment/start", json={}).json()["session_id"]
    body = client.post("/assessment/turn", json={"session_id": session_id, "player_input": "先听我说完"}).json()
    assert body.get("error") is None
    assert body["finished"] is False
    assert client.get(f"/assessment/state/{session_id}").json()["turns"] == 2


def test_assessment_full_flow_finishes_with_profile(client: TestClient) -> None:
    session_id = client.post("/assessment/start").json()["session_id"]
    answers = ["喜欢被安静地陪着", "别一直追问我", "先想清楚再做决定", "压力大时会沉默", "一杯热茶就很好", "提醒我休息就行"]
    body: dict[str, Any] = {}
    for answer in answers:
        body = client.post("/assessment/turn", json={"session_id": session_id, "player_input": answer}).json()
        if body["finished"]:
            break
    assert body["finished"] is True
    profile = client.post(f"/assessment/finish/{session_id}").json()["profile"]
    assert profile["assessment_ready"] is True
    assert "喜欢被安静地陪着" in profile["interaction_preferences"]


ASSESSMENT_ANSWERS = ["喜欢被安静地陪着", "别一直追问我", "先想清楚再做决定", "压力大时会沉默", "一杯热茶就很好", "提醒我休息就行"]


def _turn(client: TestClient, transport: str, session_id: str, answer: str) -> dict[str, Any]:
    payload = {"session_id": session_id, "player_input": answer}
    if transport == "json":
        return client.post("/assessment/turn", json=payload).json()
    return client.post("/assessment/turn", params=payload).json()


def _complete(client: TestClient, transport: str = "json") -> tuple[str, dict[str, Any]]:
    session_id = client.post("/assessment/start").json()["session_id"]
    body: dict[str, Any] = {}
    for answer in ASSESSMENT_ANSWERS:
        body = _turn(client, transport, session_id, answer)
    assert body["finished"] is True
    return session_id, body


@pytest.mark.parametrize("transport", ["json", "query"])
@pytest.mark.parametrize("blank_at", [0, 3])
@pytest.mark.parametrize("blank", ["", "   ", "\t\n", "　"])
def test_assessment_blank_answer_keeps_question_and_still_completes(
    client: TestClient, transport: str, blank_at: int, blank: str
) -> None:
    """Review AOCI-5 #1: a blank answer must not lose its question."""
    session_id = client.post("/assessment/start").json()["session_id"]
    answers = list(ASSESSMENT_ANSWERS)
    answers.insert(blank_at, blank)
    body: dict[str, Any] = {}
    asked: list[str] = []
    for answer in answers:
        before = copy.deepcopy(main.runtime.assessment_sessions[session_id])
        body = _turn(client, transport, session_id, answer)
        if answer.strip():
            assert body["accepted"] is True
        else:
            assert body == {
                "finished": False,
                "accepted": False,
                "reason": "empty_answer",
                "progress": body["progress"],
                "question": before["current_question"]["prompt"],
                "dimension": before["current_question"]["focus"],
            }
            assert main.runtime.assessment_sessions[session_id] == before
        if not body["finished"]:
            asked.append(body["dimension"])
    assert body["finished"] is True, asked
    profile = client.post(f"/assessment/finish/{session_id}").json()["profile"]
    assert profile["assessment_ready"] is True
    for key in ("interaction_preferences", "avoid_patterns", "comfort_preferences"):
        assert profile[key], key
    for key in ("decision_style", "stress_response", "care_guidance"):
        assert profile[key], key


def test_assessment_reasks_missing_area_after_bank_is_exhausted(client: TestClient) -> None:
    """Even if a question was shown and skipped, its area is asked again."""
    session_id = client.post("/assessment/start").json()["session_id"]
    session = main.runtime.assessment_sessions[session_id]
    session["question_history"] = [{"question_id": q["id"]} for q in ae.FALLBACK_QUESTION_BANK]
    question = ae.fallback_next_question(session)
    assert question["focus"] == "interaction_preferences"
    assert question["rationale"] == "fallback_focus_reask"


@pytest.mark.parametrize("transport", ["json", "query"])
def test_assessment_progress_stays_complete_after_finishing(client: TestClient, transport: str) -> None:
    """Review AOCI-5 #2: turn and repeated state polls agree on 1.0."""
    session_id = client.post("/assessment/start").json()["session_id"]
    progress = []
    body: dict[str, Any] = {}
    for answer in ASSESSMENT_ANSWERS:
        body = _turn(client, transport, session_id, answer)
        progress.append(body["progress"])
    assert progress == sorted(progress)
    assert all(p < 1.0 for p in progress[:-1])
    assert body["progress"] == 1.0
    for _ in range(3):
        state = client.get(f"/assessment/state/{session_id}").json()
        assert state["progress"] == 1.0
        assert state["finished"] is True


@pytest.mark.parametrize("late_answer", ["late retry payload", "", "   ", ASSESSMENT_ANSWERS[-1]])
def test_assessment_completed_session_is_read_only(client: TestClient, late_answer: str) -> None:
    """Review AOCI-5 #3: late/duplicate/blank turns cannot rewrite the result."""
    session_id, completed = _complete(client)
    before = copy.deepcopy(main.runtime.assessment_sessions[session_id])
    profile_before = client.post(f"/assessment/finish/{session_id}").json()["profile"]

    for transport in ("json", "query"):
        body = _turn(client, transport, session_id, late_answer)
        assert body["finished"] is True
        assert body["accepted"] is False
        assert body["progress"] == 1.0
        assert body["profile_preview"] == completed["profile_preview"]

    assert main.runtime.assessment_sessions[session_id] == before
    assert client.post(f"/assessment/finish/{session_id}").json()["profile"] == profile_before
    assert client.get(f"/assessment/state/{session_id}").json()["progress"] == 1.0


# ── memory ────────────────────────────────────────────────────────────


def test_memory_store_and_search(client: TestClient) -> None:
    client.post("/memory/store", params={"key": "pref:drink", "value": "喜欢热可可"})
    client.post("/memory/store", params={"key": "pref:color", "value": "蓝色"})

    results = client.get("/memory/search", params={"query": "可可"}).json()["results"]
    assert [r["key"] for r in results] == ["pref:drink"]
    assert len(client.get("/memory/search", params={"query": "pref", "limit": 1}).json()["results"]) == 1


# ── world / NPC ───────────────────────────────────────────────────────


def test_npc_list_and_detail(client: TestClient) -> None:
    npcs = client.get("/npc/list").json()["npcs"]
    assert npcs
    first = npcs[0]
    assert client.get(f"/npc/{first['id']}").json()["npc"]["id"] == first["id"]
    assert client.get("/npc/does-not-exist").json() == {"error": "NPC not found"}


def test_world_state_and_reset(client: TestClient) -> None:
    assert isinstance(client.get("/world/state").json()["world_state"], dict)
    body = client.post("/world/reset").json()
    assert body["message"]
    assert isinstance(body["world_state"], dict)


def test_player_talk_unknown_npc(client: TestClient) -> None:
    body = client.post("/npc/player_talk", json={"npc_id": "does-not-exist"}).json()
    assert body["message"] == "你身边没有这个角色。"


def test_ai_probe_uses_world_client(client: TestClient) -> None:
    assert client.get("/ai/probe").json() == {"ok": False, "source": "fake"}


def test_world_websocket_returns_state(client: TestClient) -> None:
    with client.websocket_connect("/ws/world") as ws:
        ws.send_json({"type": "get_state"})
        message = ws.receive_json()
    assert message["type"] == "world_state"
    assert isinstance(message["data"], dict)


def test_emotion_websocket_returns_packet(client: TestClient) -> None:
    with client.websocket_connect("/ws/emotion") as ws:
        ws.send_json({"text_hint": "嗨", "timestamp_ms": 9_000})
        packet = ws.receive_json()
    assert "emotion" in packet
    assert "support_need" in packet
