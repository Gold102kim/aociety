"""Lazy holder for the legacy hackathon ``WorldEngine``.

The forest-town demo does not use the stock-market/district simulation in
``services/engine.py`` (see HANDOVER.md), but its HTTP endpoints remain for
compatibility. Neither service may construct the engine at import or startup:
it is created on the first legacy request, and the background pulse only runs
once something has actually used it. A failure inside the legacy engine can
therefore no longer take down resident dialogue or hardware care.
"""

from __future__ import annotations

import threading
import time
from typing import TYPE_CHECKING, Any

if TYPE_CHECKING:  # pragma: no cover
    from .engine import WorldEngine


class LegacyWorld:
    def __init__(self, pulse_interval_seconds: int = 60) -> None:
        self.pulse_interval_seconds = pulse_interval_seconds
        self._engine: WorldEngine | None = None
        self._lock = threading.Lock()

    @property
    def started(self) -> bool:
        return self._engine is not None

    @property
    def engine(self) -> "WorldEngine":
        if self._engine is None:
            with self._lock:
                if self._engine is None:
                    from .engine import WorldEngine

                    engine = WorldEngine(pulse_interval_seconds=self.pulse_interval_seconds)
                    engine.reset()
                    self._engine = engine
        return self._engine

    def find_npc(self, npc_id: str) -> dict[str, Any] | None:
        for npc in self.engine.state.get("npcs", []):
            if npc.get("id") == npc_id:
                return npc
        return None

    def scheduled_pulse(self) -> None:
        """One background tick; a no-op until the legacy engine is in use."""
        engine = self._engine
        if engine is None:
            return
        if engine._route_choice_required():
            engine.state["last_tick_at"] = time.time()
            return
        engine.ai_pulse(trigger="scheduled", allow_live_llm=False)
