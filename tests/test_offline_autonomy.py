from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from services.offline_autonomy import OfflineAutonomyService


class TestOfflineAutonomy(unittest.TestCase):
    def test_offline_event_persists_and_enters_inbox(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            service = OfflineAutonomyService(Path(directory) / "state.json")
            started = service.start({"interests": ["flowers", "walking"], "traits": ["gentle"]})
            self.assertEqual(started["mode"], "offline_autonomous")
            event = service.tick()
            self.assertTrue(event["event_id"])
            self.assertIn(event["match_stage"], {"glance", "greeting", "conversation"})
            inbox = service.inbox()
            self.assertEqual(inbox[0]["event_id"], event["event_id"])
            saved = service.acknowledge(event["event_id"], saved=True)
            self.assertTrue(saved and saved["read"] and saved["saved"])

    def test_match_is_explainable(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            service = OfflineAutonomyService(Path(directory) / "state.json")
            match = service.match("npc_02", {"interests": ["flowers", "walking"], "traits": ["curious"]})
            self.assertGreater(match["score"], 0)
            self.assertIn("shared_interest:flowers", match["reasons"])


if __name__ == "__main__":
    unittest.main()
