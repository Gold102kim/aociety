from __future__ import annotations

import asyncio
import contextlib
import os
import subprocess
import sys
import tempfile
import threading
import weakref
import time
import uuid
from contextlib import asynccontextmanager
from pathlib import Path
from typing import Any

from fastapi import Depends, FastAPI, Header, HTTPException, Query
from fastapi.responses import Response
from pydantic import BaseModel, Field

from .ark_client import ArkClient, DEEPSEEK_MODEL_ID, DEEPSEEK_PROVIDER
from .engine import WorldEngine
from .forest_residents import RESIDENTS, ForestResidentService
from .hardware_bridge import HardwareCareBridge
from .offline_autonomy import OfflineAutonomyService


def load_dotenv_file() -> None:
    env_path = Path(__file__).resolve().parent.parent / ".env"
    if not env_path.exists():
        return
    for raw_line in env_path.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = key.strip()
        value = value.strip()
        # Keep the game backend deterministic: stale user/session credentials
        # must not override the project-local DeepSeek route.
        if key in {
            "DEEPSEEK_API_KEY",
            "DEEPSEEK_BASE_URL",
            "DEEPSEEK_MODEL",
        }:
            os.environ[key] = value
        else:
            os.environ.setdefault(key, value)


load_dotenv_file()


class WorldActionRequest(BaseModel):
    action_type: str
    district: str
    payload: dict[str, Any] = Field(default_factory=dict)


class ConversationRequest(BaseModel):
    speaker_id: str
    listener_id: str
    trigger: str = "街头搭话"
    current_district: str = ""
    player_position: dict[str, float] = Field(default_factory=dict)
    screenshot_b64: str = ""
    scene_context: dict[str, Any] = Field(default_factory=dict)
    conversation_scope: str = Field(default="", max_length=32, pattern=r"^(?:[a-fA-F0-9]{32})?$")


class HearingRequest(BaseModel):
    speaker_id: str
    listener_id: str
    line: str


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
    conversation_scope: str = Field(default="", max_length=32, pattern=r"^(?:[a-fA-F0-9]{32})?$")


class ForestResidentRequest(BaseModel):
    npc_id: str
    player_input: str = ""
    mode: str = "player"
    counterpart_id: str = ""
    scene_context: dict[str, Any] = Field(default_factory=dict)
    # Privacy partition for this random game launch, not an account credential.
    # Older clients without it get a stateless reply and no retained context.
    conversation_scope: str = Field(default="", max_length=32, pattern=r"^(?:[a-fA-F0-9]{32})?$")


class HardwareGameContextRequest(BaseModel):
    world_time: str = ""
    weather: str = ""
    player_location: dict[str, float] = Field(default_factory=dict)
    nearby_residents: list[dict[str, Any]] = Field(default_factory=list)
    last_npc_dialogues: list[dict[str, Any]] = Field(default_factory=list)
    recent_offline_events: list[dict[str, Any]] = Field(default_factory=list)


class AutonomyStartRequest(BaseModel):
    profile: dict[str, Any] = Field(default_factory=dict)


class SocialInviteRequest(BaseModel):
    npc_id: str
    player_input: str = Field(min_length=1, max_length=600)
    player_profile: dict[str, Any] = Field(default_factory=dict)
    observed_clues: list[str] = Field(default_factory=list)


class AIPulseRequest(BaseModel):
    trigger: str = "manual"
    current_district: str = ""
    player_position: dict[str, float] = Field(default_factory=dict)
    screenshot_b64: str = ""
    scene_context: dict[str, Any] = Field(default_factory=dict)


class HardwareTtsRequest(BaseModel):
    text: str = Field(min_length=1, max_length=600)


class HardwareEcyChatRequest(BaseModel):
    player_input: str = Field(min_length=1, max_length=600)
    scene_context: dict[str, Any] = Field(default_factory=dict)


PULSE_INTERVAL_SECONDS = int(os.getenv("SHELL_MARKET_PULSE_SECONDS", "60"))
engine = WorldEngine(pulse_interval_seconds=PULSE_INTERVAL_SECONDS)
# The forest demo has its own client/cooldown. Legacy simulation requests must
# not block or inject state into real-time resident dialogue.
forest_ark = ArkClient()
forest_residents = ForestResidentService(forest_ark)
hardware_bridge = HardwareCareBridge(forest_ark)
_active_states: weakref.WeakValueDictionary[Path, OfflineAutonomyService] = weakref.WeakValueDictionary()
_state_lock = threading.Lock()


def forest_scope(x_aociety_scope: str = Header(pattern=r"^[0-9a-fA-F]{32}$")) -> str:
    return x_aociety_scope.lower()


def conversation_header(
    x_aociety_conversation_scope: str = Header(default="", pattern=r"^(?:[0-9a-fA-F]{32})?$"),
) -> str:
    # A disk namespace is not a launch-specific dialogue session.
    return x_aociety_conversation_scope


def autonomy_for_scope(scope: str = Depends(forest_scope)) -> OfflineAutonomyService:
    # Concurrent requests for one profile share its lock. Idle profiles live on disk only.
    root = os.getenv("AOCIETY_AUTONOMY_DIR")
    if not root:
        root = Path(os.getenv("LOCALAPPDATA") or Path.home()) / "Aociety" / "autonomy"
    path = Path(root) / f"{scope}.json"
    with _state_lock:
        service = _active_states.get(path)
        if service is None:
            try:
                service = OfflineAutonomyService(path)
            except (ValueError, OSError):
                raise HTTPException(503, "autonomy_state_unavailable") from None
            _active_states[path] = service
        return service


async def pulse_loop() -> None:
    while True:
        await asyncio.sleep(engine.pulse_interval_seconds)
        with contextlib.suppress(Exception):
            if engine._route_choice_required():
                engine.state["last_tick_at"] = time.time()
                continue
            await asyncio.to_thread(engine.ai_pulse, trigger="scheduled", allow_live_llm=False)


@asynccontextmanager
async def lifespan(_app: FastAPI):
    engine.reset()
    task = asyncio.create_task(pulse_loop())
    try:
        yield
    finally:
        task.cancel()
        with contextlib.suppress(asyncio.CancelledError):
            await task
        try:
            forest_ark.close()
        finally:
            engine.ark.close()


app = FastAPI(title="Aociety Forest Town Service", lifespan=lifespan)


@app.get("/health")
def health() -> dict[str, Any]:
    model = getattr(forest_ark, "model_id", "deepseek-v4-flash")
    provider = getattr(forest_ark, "provider", "deepseek")
    base_url = getattr(
        forest_ark, "base_url", "https://api.deepseek.com/"
    ).rstrip("/")
    return {
        "status": "ok",
        "pulse_interval_seconds": engine.pulse_interval_seconds,
        "ai_enabled": forest_ark.enabled,
        "ai_configured": forest_ark.configured,
        "ai_model": model,
        "ai_provider": provider,
        "ai_base_url": base_url,
        # Compatibility aliases for older launchers and health dashboards.
        "glm_enabled": forest_ark.enabled,
        "glm_configured": forest_ark.configured,
        "glm_model": model,
        "glm_provider": provider,
        "glm_base_url": base_url,
    }


@app.get("/world/state")
def world_state() -> dict[str, Any]:
    return {"world_state": engine.snapshot_cached(), "message": ""}


@app.post("/world/action")
def world_action(payload: WorldActionRequest) -> dict[str, Any]:
    result = engine.action(payload.action_type, payload.district, payload.payload)
    return {"message": result.message, "world_state": result.world_state}


@app.post("/world/end_day")
def world_end_day(_payload: WorldActionRequest) -> dict[str, Any]:
    result = engine.end_day()
    return {"message": result.message, "world_state": result.world_state}


@app.post("/ai/pulse")
def ai_pulse(payload: AIPulseRequest) -> dict[str, Any]:
    trigger = str(payload.trigger or "manual")
    allow_live_llm = trigger not in {"scheduled", "scheduled_scene"}
    if engine._route_choice_required():
        engine.state["last_tick_at"] = time.time()
        return {"message": "先选路线。", "world_state": engine.snapshot_cached()}
    result = engine.ai_pulse(
        trigger=trigger,
        allow_live_llm=allow_live_llm,
        scene_observation={
            "current_district": payload.current_district,
            "player_position": payload.player_position,
            "screenshot_b64": payload.screenshot_b64,
            "scene_context": payload.scene_context,
        },
    )
    return {"message": result.message, "world_state": result.world_state}


@app.post("/world/reset")
def world_reset() -> dict[str, Any]:
    result = engine.reset_world()
    return {"message": result.message, "world_state": result.world_state}


@app.post("/ai/probe")
def ai_probe() -> dict[str, Any]:
    result = engine.probe_ai()
    return {"message": result.message, "world_state": result.world_state}


@app.post("/npc/conversation")
def npc_conversation(payload: ConversationRequest) -> dict[str, Any]:
    if payload.speaker_id in RESIDENTS:
        return forest_residents.chat(
            npc_id=payload.speaker_id,
            live_event=payload.trigger.strip()
            or "你在林间小路遇到了另一名居民，请自然回应此刻的相遇。",
            mode="ambient",
            counterpart_id=payload.listener_id,
            conversation_scope=payload.conversation_scope,
            scene={
                "current_district": payload.current_district,
                "player_position": payload.player_position,
                **payload.scene_context,
            },
        )
    result = engine.conversation(
        payload.speaker_id,
        payload.listener_id,
        payload.trigger,
        scene_observation={
            "current_district": payload.current_district,
            "player_position": payload.player_position,
            "screenshot_b64": payload.screenshot_b64,
            "scene_context": payload.scene_context,
        },
        # Explicit in-game resident encounters use DeepSeek. Background scheduled
        # simulation remains rate-limited by the engine's pulse/budget rules.
        allow_llm=True,
    )
    return {"message": result.message, "world_state": result.world_state}


@app.post("/forest/probe")
def forest_probe() -> dict[str, Any]:
    result = forest_ark.probe()
    return {
        **result,
        "provider": forest_ark.provider,
        "base_url": forest_ark.base_url.rstrip("/"),
    }


@app.get("/npc/list")
def npc_list() -> dict[str, Any]:
    snapshot = engine.snapshot_cached()
    return {"npcs": snapshot.get("npcs", [])}


@app.post("/npc/hearing_event")
def npc_hearing(payload: HearingRequest) -> dict[str, Any]:
    result = engine.hearing_event(payload.speaker_id, payload.listener_id, payload.line)
    return {"message": result.message, "world_state": result.world_state}


@app.post("/npc/player_talk")
def npc_player_talk(payload: PlayerTalkRequest) -> dict[str, Any]:
    if payload.npc_id in RESIDENTS:
        live_event = payload.player_input.strip() or payload.intent.strip()
        if not live_event:
            live_event = "玩家刚刚走近并主动与你交互，请根据此刻的场景自然开口。"
        return forest_residents.chat(
            npc_id=payload.npc_id,
            live_event=live_event,
            mode="player",
            conversation_scope=payload.conversation_scope,
            scene={
                "current_district": payload.district,
                "player_position": payload.player_position,
                **payload.scene_context,
            },
        )
    result = engine.player_talk(
        payload.npc_id,
        payload.district,
        payload.topic_id,
        payload.approach,
        payload.intent,
        payload.player_input,
        scene_observation={
            "current_district": payload.district,
            "player_position": payload.player_position,
            "screenshot_b64": payload.screenshot_b64,
            "scene_context": payload.scene_context,
        },
    )
    return {
        "message": result.message,
        "world_state": result.world_state,
        "dialogue": result.world_state.get("last_dialogue", {}),
    }


@app.post("/forest/resident_chat")
def forest_resident_chat(payload: ForestResidentRequest) -> dict[str, Any]:
    if hardware_bridge.hardware_url and payload.npc_id in RESIDENTS:
        # Update local presence only. Never forward the player's message or coordinates.
        hardware_bridge.update_game_context({
            "world_time": payload.scene_context.get("time", ""),
            "weather": payload.scene_context.get("weather", ""),
            "nearby_residents": [{"npc_id": payload.npc_id}, {"npc_id": payload.counterpart_id}],
        })
    mode = "ambient" if payload.mode == "ambient" else "player"
    live_event = payload.player_input.strip()
    if not live_event:
        live_event = (
            "你在小镇散步时遇到了另一名居民，请根据当下心情自然说一句话。"
            if mode == "ambient"
            else "玩家刚刚走近并主动与你交互，请实时判断后自然开口。"
        )
    return forest_residents.chat(
        npc_id=payload.npc_id,
        live_event=live_event,
        mode=mode,
        counterpart_id=payload.counterpart_id,
        conversation_scope=payload.conversation_scope,
        scene=payload.scene_context,
    )


@app.get("/forest/hardware/status")
def forest_hardware_status() -> dict[str, Any]:
    """Return the latest Jetson health/risk state without invoking the LLM."""
    return hardware_bridge.poll()


@app.post("/forest/hardware/game_context")
def forest_hardware_game_context(payload: HardwareGameContextRequest) -> dict[str, Any]:
    """UE submits a small, privacy-minimised snapshot for hardware care replies."""
    context = payload.model_dump()
    return {"ok": True, "context": hardware_bridge.update_game_context(context)}


@app.post("/forest/autonomy/start")
def forest_autonomy_start(
    payload: AutonomyStartRequest,
    offline_autonomy: OfflineAutonomyService = Depends(autonomy_for_scope),
) -> dict[str, Any]:
    return {"ok": True, "autonomy": offline_autonomy.start(payload.profile)}


@app.post("/forest/autonomy/stop")
def forest_autonomy_stop(
    offline_autonomy: OfflineAutonomyService = Depends(autonomy_for_scope),
) -> dict[str, Any]:
    return {"ok": True, "autonomy": offline_autonomy.stop()}


@app.post("/forest/autonomy/tick")
def forest_autonomy_tick(
    once: bool = False,
    offline_autonomy: OfflineAutonomyService = Depends(autonomy_for_scope),
) -> dict[str, Any]:
    event = offline_autonomy.tick(once=once)
    if event is None:
        return {"ok": False, "error_code": "autonomy_not_started"}
    return {"ok": True, "event": event}


@app.get("/forest/autonomy/status")
def forest_autonomy_status(
    offline_autonomy: OfflineAutonomyService = Depends(autonomy_for_scope),
) -> dict[str, Any]:
    return {"ok": True, "autonomy": offline_autonomy.status()}


@app.get("/forest/inbox")
def forest_inbox(
    limit: int = Query(20, ge=1, le=40),
    offline_autonomy: OfflineAutonomyService = Depends(autonomy_for_scope),
) -> dict[str, Any]:
    events = offline_autonomy.inbox(limit)
    return {"ok": True, "events": events, "unread_count": offline_autonomy.status()["unread_count"]}


@app.post("/forest/inbox/{event_id}/acknowledge")
def forest_inbox_acknowledge(
    event_id: str, saved: bool = False,
    offline_autonomy: OfflineAutonomyService = Depends(autonomy_for_scope),
) -> dict[str, Any]:
    event = offline_autonomy.acknowledge(event_id, saved)
    if event is None:
        return {"ok": False, "error_code": "event_not_found"}
    return {"ok": True, "event": event}


@app.post("/forest/inbox/{event_id}/follow_up")
def forest_inbox_follow_up(
    event_id: str,
    scope: str = Depends(conversation_header),
    offline_autonomy: OfflineAutonomyService = Depends(autonomy_for_scope),
) -> dict[str, Any]:
    event = next((row for row in offline_autonomy.inbox(40) if row.get("event_id") == event_id), None)
    if event is None:
        return {"ok": False, "error_code": "event_not_found"}
    npc_id = next((row for row in event.get("participants", []) if row in RESIDENTS), "npc_01")
    return forest_residents.chat(
        npc_id=npc_id,
        conversation_scope=scope,
        live_event=f"玩家想继续聊聊：{event.get('summary', '')}",
        mode="player",
        scene={"location": str(event.get("location", "森林小镇")), "activity": "follow_up"},
    )


@app.post("/forest/social/invite")
def forest_social_invite(
    payload: SocialInviteRequest,
    scope: str = Depends(conversation_header),
    offline_autonomy: OfflineAutonomyService = Depends(autonomy_for_scope),
) -> dict[str, Any]:
    if payload.npc_id not in RESIDENTS:
        return {"ok": False, "source": "error", "error_code": "resident_not_found"}
    text = payload.player_input.strip()
    lowered = text.lower()
    if not text:
        raise HTTPException(422, "empty_text")
    profile = offline_autonomy.update_profile(payload.player_profile)
    match = offline_autonomy.match(payload.npc_id, profile)
    hostile = lowered in {"滚", "闭嘴", "滚开"} or any(
        word in lowered for word in ("你给我滚", "你闭嘴", "你是傻子")
    )
    decision = "declined" if hostile else "accepted" if match["stage"] == "conversation" else "guarded"
    clues = [str(clue).strip()[:80] for clue in payload.observed_clues if str(clue).strip()][:4]
    hint = ("可以从共同兴趣聊起。" if match["reasons"] else "先从现场看到的小事或对方正在做的事聊起。")
    if decision == "declined":
        message = "我想先安静一会儿，等我们都舒服一点再聊吧。"
        source = "policy"
    else:
        result = forest_residents.chat(
            conversation_scope=scope,
            npc_id=payload.npc_id,
            live_event=text + (f"；玩家带来的线索：{'、'.join(clues)}" if clues else ""),
            mode="player",
            scene={"interaction": "social_invite", "activity": match["stage"]},
        )
        if result["source"] != "llm":
            return {"ok": False, "decision": "unavailable", **result}
        message, source = result["message"], result["source"]
    return {
        "ok": True, "decision": decision, "match_score": match["score"],
        "match_stage": match["stage"], "reasons": match["reasons"],
        "break_ice_hint": hint, "message": message, "source": source,
    }


@app.post("/forest/hardware/care")
def forest_hardware_care() -> dict[str, Any]:
    """Resolve one Jetson CarePlanReady event through the game-owned DeepSeek route."""
    status = hardware_bridge.poll()
    if not status["ok"]:
        return {"ok": False, "triggered": False, "error_code": status["last_error"]}
    return hardware_bridge.resolve_latest_care()


@app.post("/forest/hardware/tts")
def forest_hardware_tts(request: HardwareTtsRequest) -> Response:
    text = request.text.strip()
    if not text:
        raise HTTPException(422, "empty_text")
    with tempfile.TemporaryDirectory(prefix="aociety-tts-") as directory:
        output = Path(directory) / "ecy.wav"
        try:
            _synthesize_voice(text, output)
            audio = output.read_bytes()
            if len(audio) <= 44 or audio[:4] != b"RIFF" or audio[8:12] != b"WAVE":
                raise ValueError("invalid_audio")
        except (OSError, subprocess.SubprocessError, ValueError):
            raise HTTPException(503, "tts_unavailable") from None
        return Response(audio, media_type="audio/wav")


def _synthesize_voice(text: str, output: Path) -> None:
    if os.getenv("AOCIETY_ENABLE_EDGE_TTS") == "1":
        mp3 = output.with_suffix(".mp3")
        try:
            subprocess.run(
                [os.getenv("AOCIETY_EDGE_TTS_PYTHON") or sys.executable,
                 "-m", "edge_tts", "--voice", "zh-CN-XiaoxiaoNeural",
                 "--rate=-4%", "--pitch=+2Hz", "--text", text, "--write-media", str(mp3)],
                capture_output=True, timeout=20, check=True,
            )
            subprocess.run(
                ["ffmpeg", "-y", "-nostdin", "-loglevel", "error", "-i", str(mp3),
                 "-ar", "22050", "-ac", "1", str(output)],
                capture_output=True, timeout=20, check=True,
            )
            if output.stat().st_size > 44:
                return
        except (OSError, subprocess.SubprocessError):
            pass
        output.unlink(missing_ok=True)
    voice_script = (
        "$ErrorActionPreference='Stop'; Add-Type -AssemblyName System.Speech; "
        "$speaker = New-Object System.Speech.Synthesis.SpeechSynthesizer; "
        "try { $voice = $speaker.GetInstalledVoices() | Where-Object { $_.Enabled -and "
        "$_.VoiceInfo.Culture.Name -like 'zh-*' } | Select-Object -First 1; "
        "if ($voice) { $speaker.SelectVoice($voice.VoiceInfo.Name) }; $speaker.Rate = -1; "
        "$speaker.SetOutputToWaveFile($env:AOCIETY_TTS_OUTPUT); "
        "$speaker.Speak($env:AOCIETY_TTS_TEXT) } finally { $speaker.Dispose() }"
    )
    env = os.environ.copy()
    env["AOCIETY_TTS_TEXT"] = text
    env["AOCIETY_TTS_OUTPUT"] = str(output)
    subprocess.run(
        ["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", voice_script],
        env=env,
        capture_output=True,
        timeout=20,
        check=True,
    )


@app.post("/forest/hardware/wake_chat")
def forest_hardware_wake_chat(payload: HardwareEcyChatRequest) -> dict[str, Any]:
    """Dedicated live Ecy route for the Jetson hands-free conversation."""
    if not payload.player_input.strip():
        raise HTTPException(422, "empty_text")
    generated = forest_ark.generate_forest_resident_reply(
        {
            "resident": {
                "id": "ecy",
                "name": "Ecy",
                "personality": "A gentle, observant digital twin who respects boundaries.",
                "daily_role": "The player's companion shared by the game and hardware.",
            },
            "mode": "player",
            "live_event": payload.player_input.strip(),
            "scene": hardware_bridge.scene(payload.scene_context),
            "recent_dialogue": [],
            "request_nonce": uuid.uuid4().hex,
        }
    )
    message = str(generated.get("reply") or "").strip() if generated else ""
    if not ForestResidentService.is_verified_llm_result(generated):
        return {
            "source": "error",
            "provider": DEEPSEEK_PROVIDER,
            "model": DEEPSEEK_MODEL_ID,
            "message": "",
            "error_code": "llm_unavailable",
        }
    return {
        "source": "llm",
        "provider": str(generated.get("_meta_provider", "deepseek")),
        "model": str(generated.get("_meta_model", "deepseek-v4-flash")),
        "message": message,
        "mood": str(generated.get("mood", "warm")),
    }
