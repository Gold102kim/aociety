"""Architecture boundary tests (AOCI-5).

* Neither service builds the legacy hackathon WorldEngine at startup; it is
  created on first legacy request only.
* The resident service's forest path works with a fake model client.
* Shared ``.env`` loading honours per-service override rules.
* Service modules import cleanly on a non-UTF-8 console (AOCI-4).
"""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path
from typing import Any

import pytest
from fastapi.testclient import TestClient

from core.env import load_project_env, parse_dotenv
from services.ark_client import DEEPSEEK_MODEL_ID, DEEPSEEK_PROVIDER
from services.forest_residents import ForestResidentService
from services.legacy_world import LegacyWorld

ROOT = Path(__file__).resolve().parent.parent


# ── legacy world isolation ────────────────────────────────────────────


def test_legacy_world_is_lazy() -> None:
    world = LegacyWorld()
    assert world.started is False
    world.scheduled_pulse()  # no-op before first use
    assert world.started is False
    assert world.find_npc("npc_01")["name"] not in {"", "林汐"}  # legacy persona, not the forest resident
    assert world.started is True


def test_care_service_starts_without_legacy_engine() -> None:
    import backend.main as main

    rt = main.runtime
    original = rt.legacy
    rt.legacy = LegacyWorld()
    try:
        with TestClient(main.app) as client:
            assert client.get("/health").json()["legacy_world_started"] is False
            client.post("/emotion/care", json={"npc_id": "npc_01"})  # forest resident: no legacy lookup
            assert rt.legacy.started is False
            assert client.get("/npc/list").json()["npcs"]
            assert rt.legacy.started is True
    finally:
        rt.legacy = original


class FakeForestArk:
    enabled = True
    configured = True
    provider = DEEPSEEK_PROVIDER
    model_id = DEEPSEEK_MODEL_ID
    base_url = "https://api.deepseek.com/"

    def __init__(self) -> None:
        self.payloads: list[dict[str, Any]] = []

    def generate_forest_resident_reply(self, payload: dict[str, Any]) -> dict[str, str]:
        self.payloads.append(payload)
        return {
            "reply": "傍晚的风很舒服，一起走走吗？",
            "mood": "平静",
            "_meta_source": "llm",
            "_meta_model": DEEPSEEK_MODEL_ID,
            "_meta_provider": DEEPSEEK_PROVIDER,
        }


@pytest.fixture
def resident_app(monkeypatch: pytest.MonkeyPatch) -> Any:
    import services.app as resident

    ark = FakeForestArk()
    monkeypatch.setattr(resident, "forest_ark", ark)
    monkeypatch.setattr(resident, "forest_residents", ForestResidentService(ark))  # type: ignore[arg-type]
    monkeypatch.setattr(resident, "legacy", LegacyWorld())
    return resident, ark


def test_resident_service_forest_path_never_touches_legacy(resident_app: Any) -> None:
    resident, ark = resident_app
    with TestClient(resident.app) as client:
        health = client.get("/health").json()
        assert health["ai_provider"] == "deepseek"
        assert health["legacy_world_started"] is False

        body = client.post("/forest/resident_chat", json={"npc_id": "npc_02", "player_input": "今天适合散步吗？"}).json()
        assert body["source"] == "llm"
        assert body["model"] == DEEPSEEK_MODEL_ID

        # Compatibility route for forest residents is forwarded, not simulated.
        talk = client.post("/npc/player_talk", json={"npc_id": "npc_01", "player_input": "你好"}).json()
        assert talk["source"] == "llm"
        assert len(ark.payloads) == 2
        assert resident.legacy.started is False

        # Legacy endpoints still work and start the engine on demand.
        assert isinstance(client.get("/world/state").json()["world_state"], dict)
        assert resident.legacy.started is True


# ── configuration ─────────────────────────────────────────────────────


def test_parse_dotenv_ignores_comments_and_blank_lines() -> None:
    assert parse_dotenv("# c\n\nA=1\n B = two=2 \nbad\n") == {"A": "1", "B": "two=2"}


def test_load_project_env_override_rules(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    env = tmp_path / ".env"
    env.write_text("FORCED=from-file\nSOFT=from-file\n", encoding="utf-8")
    monkeypatch.delenv("AOCIETY_SKIP_DOTENV", raising=False)
    monkeypatch.setenv("FORCED", "from-process")
    monkeypatch.setenv("SOFT", "from-process")

    load_project_env(force_keys={"FORCED"}, path=env)
    assert os.environ["FORCED"] == "from-file"
    assert os.environ["SOFT"] == "from-process"

    load_project_env(path=env)
    assert os.environ["SOFT"] == "from-file"


def test_load_project_env_can_be_skipped(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    env = tmp_path / ".env"
    env.write_text("SKIPPED_KEY=1\n", encoding="utf-8")
    monkeypatch.setenv("AOCIETY_SKIP_DOTENV", "1")
    monkeypatch.delenv("SKIPPED_KEY", raising=False)
    assert load_project_env(path=env) == {}
    assert "SKIPPED_KEY" not in os.environ


# ── non-UTF-8 console ─────────────────────────────────────────────────


@pytest.mark.parametrize("module", ["backend.main", "services.app"])
def test_service_imports_on_non_utf8_console(module: str) -> None:
    env = {**os.environ, "PYTHONIOENCODING": "cp1252", "AOCIETY_SKIP_DOTENV": "1", "PYTHONUTF8": "0"}
    result = subprocess.run(
        [sys.executable, "-c", f"import unittest, {module}"],
        cwd=ROOT,
        env=env,
        capture_output=True,
        timeout=120,
    )
    assert result.returncode == 0, result.stderr.decode("utf-8", "replace")
