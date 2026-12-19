"""Grove Town contract tests. No device, cloud account or real player data required."""
import importlib
import json
import os
import tempfile
import threading
import unittest
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from unittest.mock import patch

from fastapi.testclient import TestClient

from services.ark_client import DEEPSEEK_MODEL_ID, DEEPSEEK_PROVIDER
from services.hardware_bridge import HardwareCareBridge
from services.offline_autonomy import OfflineAutonomyService, RESIDENT_PROFILES


class GroveIntegration(unittest.TestCase):
    def setUp(self):
        with patch.dict(os.environ, {}, clear=True), patch.object(Path, "exists", return_value=False):
            self.api = importlib.import_module("services.app")
        folder = self.enterContext(tempfile.TemporaryDirectory())
        self.enterContext(patch.dict(os.environ, AOCIETY_AUTONOMY_DIR=folder, AOCIETY_HARDWARE_URL=""))
        self.client = TestClient(self.api.app)
        self.addCleanup(self.client.close)
        self.scope = {"X-Aociety-Scope": "a" * 32}
        self.path = Path(folder) / ("a" * 32 + ".json")
        self.bridge = HardwareCareBridge(self.api.forest_ark)
        self.enterContext(patch.object(self.api, "hardware_bridge", self.bridge))
        self.reply = self.enterContext(patch.object(self.api.forest_ark, "generate_forest_resident_reply"))
        self.reply.return_value = {
            "reply": "一起看看花吧。", "mood": "开心", "_meta_source": "llm",
            "_meta_model": DEEPSEEK_MODEL_ID, "_meta_provider": DEEPSEEK_PROVIDER,
        }

    def test_inbox_restart_stop_isolation_and_followup(self):
        for headers in ({}, {"X-Aociety-Scope": "../bad"}):
            self.assertEqual(self.client.get("/forest/inbox", headers=headers).status_code, 422)
        self.client.headers.update(self.scope)
        post = self.client.post
        self.assertFalse(post("/forest/autonomy/tick").json()["ok"])
        post("/forest/autonomy/start", json={"profile": {"interests": ["flowers"], "secret": "omitted"}})
        event = post("/forest/autonomy/tick").json()["event"]
        post("/forest/autonomy/tick")
        post("/forest/autonomy/stop")
        self.assertFalse(post("/forest/autonomy/tick").json()["ok"])
        self.assertNotIn("omitted", self.path.read_text(encoding="utf-8"))
        self.assertEqual(self.client.get("/forest/inbox?limit=1").json()["unread_count"], 2)
        path = "/forest/inbox/" + event["event_id"]
        other = {"X-Aociety-Scope": "b" * 32}
        self.assertEqual(self.client.get("/forest/inbox", headers=other).json()["events"], [])
        for suffix in ("/acknowledge", "/follow_up"):
            self.assertFalse(post(path + suffix, headers=other).json()["ok"])
        self.reply.assert_not_called()
        post(path + "/acknowledge?saved=true")
        self.assertTrue(OfflineAutonomyService(self.path).inbox()[1]["saved"])
        answer = post(path + "/follow_up").json()
        self.assertEqual((answer["npc_id"], answer["source"]), ("npc_02", "llm"))
        self.assertIn(event["summary"], self.reply.call_args.args[0]["live_event"])

    def test_boot_and_reset_do_not_contact_the_model(self):
        with patch.object(self.api.WorldEngine, "_apply_llm_pulse_brief") as brief, \
             patch.object(self.api.WorldEngine, "_apply_scene_director_note") as director:
            engine = self.api.WorldEngine()
            self.addCleanup(engine.ark.close)
            engine.reset()
            brief.assert_not_called()
            director.assert_not_called()

    def test_corrupt_save_is_not_overwritten(self):
        self.path.write_bytes(b"corrupt")
        response = self.client.post("/forest/autonomy/tick?once=true", headers=self.scope)
        self.assertEqual(response.status_code, 503)
        self.assertEqual(self.path.read_bytes(), b"corrupt")

    def test_concurrent_manual_walks_and_ue_roster(self):
        def walk(_):
            return self.client.post("/forest/autonomy/tick?once=true", headers=self.scope).json()["event"]

        with ThreadPoolExecutor(6) as pool:
            events = list(pool.map(walk, range(12)))
        state = OfflineAutonomyService(self.path)
        self.assertEqual(len(state.inbox()), 12)
        self.assertEqual(len({row["event_id"] for row in events}), 12)
        self.assertEqual(state.status()["mode"], "player_controlled")
        self.assertEqual(state.status()["unread_count"], 0)
        self.assertEqual({row["npc_id"] for row in events}, set(self.api.RESIDENTS))
        self.assertEqual(RESIDENT_PROFILES.keys(), self.api.RESIDENTS.keys())
        self.reply.assert_not_called()
        roster = Path("ue5_project/Source/Aociety/Private/AocietyResidents.h").read_text(encoding="utf-8")
        for npc, item in self.api.RESIDENTS.items():
            self.assertIn(f'TEXT("{npc}"), TEXT("{item["name"]}")', roster)
            counterpart = "npc_03" if npc == "npc_01" else "npc_01"
            response = self.client.post("/forest/resident_chat", json={
                "npc_id": npc, "counterpart_id": counterpart, "mode": "ambient",
                "conversation_scope": "c" * 32,
            }).json()["dialogue"]
            self.assertEqual((response["npc_id"], response["counterpart_id"]), (npc, counterpart))
            self.assertEqual(response["source"], "llm")

    def test_invites_and_wake_cannot_mislabel_an_error(self):
        self.client.headers.update(self.scope)
        invite = "/forest/social/invite"
        data = {"npc_id": "npc_04", "player_input": "今天有点烦，可以聊聊吗？"}
        unknown = self.client.post(invite, json={**data, "npc_id": "npc_99"}).json()
        self.assertEqual(unknown["error_code"], "resident_not_found")
        self.assertEqual(self.client.post(invite, json={**data, "player_input": "闭嘴"}).json()["source"], "policy")
        self.reply.assert_not_called()
        self.assertEqual(self.client.post(invite, json=data).json()["source"], "llm")
        for bad in (None, {"reply": "unverified"}, {"reply": None}):
            self.reply.return_value = bad
            for route in (invite, "/forest/hardware/wake_chat"):
                result = self.client.post(route, json=data).json()
                self.assertEqual((result["source"], result["error_code"]), ("error", "llm_unavailable"))

    def test_jetson_loopback_newest_once_and_minimised_context(self):
        self.assertEqual(self.client.post("/forest/hardware/care").json()["error_code"], "hardware_not_configured")

        class Feed(BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

            def do_GET(self):
                if self.path != "/events?limit=50":
                    return self.send_error(404)
                self.send_response(200)
                self.end_headers()
                self.wfile.write(json.dumps(self.server.feed).encode())

        server = ThreadingHTTPServer(("127.0.0.1", 0), Feed)
        self.addCleanup(server.server_close)
        server.feed = {"events": [
            {"type": "RiskUpdate", "timestamp_ms": 3, "payload": {"V": "bad", "A": 0.2}},
            {"type": "CarePlanReady", "timestamp_ms": 4, "payload": {"care_plan": {"decision": "CARE"}}},
            {"event_type": "care", "timestamp_ms": 1, "tags": None},
            {"type": "CarePlanReady", "timestamp_ms": "bad"},
        ]}
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.shutdown)
        self.bridge.hardware_url = "http://127.0.0.1:%d" % server.server_port
        self.client.post("/forest/hardware/game_context", json={
            "nearby_residents": [{"npc_id": "npc_03"}], "last_npc_dialogues": [{"text": "private"}],
            "recent_offline_events": [{"summary": "private"}], "player_location": {"x": 12},
        })
        self.assertTrue(self.client.get("/forest/hardware/status").json()["care_pending"])
        care = lambda: self.client.post("/forest/hardware/care").json()
        result = care()
        self.assertEqual(result["event_id"], "CarePlanReady:4")
        self.assertEqual(result["risk"], {"A": 0.2})
        scene = self.reply.call_args.args[0]["scene"]
        self.assertEqual(scene, {"world_time": "", "weather": "", "nearby_residents": ["npc_03"]})
        self.assertFalse(care()["triggered"])
        self.reply.assert_called_once()
        server.feed = {"events": [{"event_type": "manual", "timestamp_ms": 5, "tags": None}]}
        self.assertEqual(care()["event_id"], "manual:5")
        server.feed = {"events": [{"type": "CarePlanReady", "timestamp_ms": 6, "payload": {}}]}
        self.client.get("/forest/hardware/status")
        server.feed = {"events": "broken"}
        self.assertEqual(care()["error_code"], "hardware_unavailable")
        self.assertFalse(self.bridge.status()["care_pending"])
        self.assertEqual(self.reply.call_count, 2)

    def test_tts_failure_scrubs_output(self):
        files = []

        def fail(text, output):
            files.append(output)
            output.write_bytes(b"partial")
            raise OSError("private")

        with patch.object(self.api, "_synthesize_voice", side_effect=fail):
            response = self.client.post("/forest/hardware/tts", json={"text": "你好"})
        self.assertEqual(response.status_code, 503)
        self.assertNotIn("private", response.text)
        self.assertFalse(files[0].parent.exists())
