"""Conversational personality assessment (offline heuristic path)."""

from __future__ import annotations

import time
import uuid
from typing import Any

from fastapi import APIRouter
from pydantic import BaseModel

from backend.assessment_engine import (
    build_final_profile,
    build_initial_session,
    fallback_next_question,
    fallback_turn_analysis,
    merge_scoring,
    should_finish,
)
from backend.runtime import CareRuntime


class AssessmentTurnIn(BaseModel):
    session_id: str = ""
    player_input: str = ""


def _now_ms() -> int:
    return int(time.time() * 1000)


def _progress(session: dict[str, Any]) -> float:
    max_turns = int(session.get("max_turns", 12) or 12)
    return min(1.0, int(session.get("turn_count", 0) or 0) / max_turns)


def _question_payload(question: dict[str, Any]) -> dict[str, Any]:
    return {"question": str(question.get("prompt") or ""), "dimension": str(question.get("focus") or "")}


def build_router(rt: CareRuntime) -> APIRouter:
    router = APIRouter()

    @router.post("/assessment/start")
    def start_assessment(player_id: str = "") -> dict[str, Any]:
        now = _now_ms()
        session = build_initial_session(now)
        session_id = str(uuid.uuid4())
        question = fallback_next_question(session)
        session.update(
            session_id=session_id,
            player_id=player_id,
            current_question=question,
            latest_question=str(question.get("prompt") or ""),
            last_question_id=str(question.get("id") or ""),
        )
        rt.assessment_sessions[session_id] = session
        return {"session_id": session_id, "message": "评估已开始", **_question_payload(question)}

    @router.post("/assessment/turn")
    def assessment_turn(
        body: AssessmentTurnIn | None = None, session_id: str = "", player_input: str = ""
    ) -> dict[str, Any]:
        # UE sends a JSON body; older callers/tests used query parameters.
        sid = (body.session_id if body and body.session_id else session_id).strip()
        answer = body.player_input if body and body.session_id else player_input
        session = rt.assessment_sessions.get(sid)
        if not session:
            return {"error": "session not found"}

        now = _now_ms()
        question = dict(session.get("current_question") or fallback_next_question(session))
        analysis = fallback_turn_analysis(question, session, answer)
        scoring = {**analysis, "stable_enough": analysis["should_finish"], "next_focus": analysis["missing_area"]}
        session = {**merge_scoring(session, question, answer, scoring, now), "session_id": sid}

        finished, reason = should_finish(session)
        if finished:
            session.update(status="completed", completed_at_ms=now, finish_reason=reason)
            rt.assessment_sessions[sid] = session
            return {
                "finished": True,
                "reason": reason,
                "scores": session.get("scores", {}),
                "progress": 1.0,
                "profile_preview": session.get("profile_preview", {}),
            }

        next_question = dict(analysis.get("next_question") or fallback_next_question(session))
        session.update(
            current_question=next_question,
            latest_question=str(next_question.get("prompt") or ""),
            last_question_id=str(next_question.get("id") or ""),
        )
        rt.assessment_sessions[sid] = session
        return {"finished": False, "progress": _progress(session), **_question_payload(next_question)}

    @router.get("/assessment/state/{session_id}")
    def assessment_state(session_id: str) -> dict[str, Any]:
        session = rt.assessment_sessions.get(session_id, {})
        return {
            "progress": _progress(session) if session else 0.0,
            "scores": session.get("scores", {}),
            "turns": len(session.get("dialogue_turns", [])),
        }

    @router.post("/assessment/finish/{session_id}")
    def finish_assessment(session_id: str) -> dict[str, Any]:
        session = rt.assessment_sessions.get(session_id)
        if not session:
            return {"error": "session not found"}
        return {"profile": build_final_profile(session)}

    return router
