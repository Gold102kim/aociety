"""Conversational personality assessment (offline heuristic path).

Session contract:
* A blank answer is rejected (``accepted=false``) and changes nothing; the
  same question is returned so it is never lost.
* ``progress`` is the share of required areas that already have signal, kept
  below 1.0 until the session completes; a completed session always reports 1.0.
* A completed session is read-only: further turns return the stored result.
"""

from __future__ import annotations

import threading
import time
import uuid
from typing import Any

from fastapi import APIRouter
from pydantic import BaseModel

from backend.assessment_engine import (
    FALLBACK_QUESTION_BANK,
    build_final_profile,
    build_initial_session,
    fallback_next_question,
    fallback_turn_analysis,
    merge_scoring,
    should_finish,
)
from backend.runtime import CareRuntime

REQUIRED_AREAS = tuple(dict.fromkeys(item["focus"] for item in FALLBACK_QUESTION_BANK))
UNFINISHED_PROGRESS_CAP = 0.95


class AssessmentTurnIn(BaseModel):
    session_id: str = ""
    player_input: str = ""


def _now_ms() -> int:
    return int(time.time() * 1000)


def _is_completed(session: dict[str, Any]) -> bool:
    return session.get("status") == "completed"


def _progress(session: dict[str, Any]) -> float:
    if not session:
        return 0.0
    if _is_completed(session):
        return 1.0
    preview = session.get("profile_preview") or {}
    covered = sum(1 for area in REQUIRED_AREAS if preview.get(area))
    return round(min(UNFINISHED_PROGRESS_CAP, covered / len(REQUIRED_AREAS)), 4)


def _question_payload(question: dict[str, Any]) -> dict[str, Any]:
    return {"question": str(question.get("prompt") or ""), "dimension": str(question.get("focus") or "")}


def _completed_payload(session: dict[str, Any], *, accepted: bool) -> dict[str, Any]:
    return {
        "finished": True,
        "accepted": accepted,
        "reason": str(session.get("finish_reason") or ""),
        "scores": session.get("scores", {}),
        "progress": 1.0,
        "profile_preview": session.get("profile_preview", {}),
    }


def build_router(rt: CareRuntime) -> APIRouter:
    router = APIRouter()
    # Sync routes run in a thread pool; serialise turns so a late duplicate
    # cannot slip past the completed check.
    turn_lock = threading.Lock()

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
        with turn_lock:
            session = rt.assessment_sessions.get(sid)
            if not session:
                return {"error": "session not found"}
            if _is_completed(session):
                return _completed_payload(session, accepted=False)

            question = dict(session.get("current_question") or fallback_next_question(session))
            if not str(answer or "").strip():
                return {
                    "finished": False,
                    "accepted": False,
                    "reason": "empty_answer",
                    "progress": _progress(session),
                    **_question_payload(question),
                }

            now = _now_ms()
            analysis = fallback_turn_analysis(question, session, answer)
            scoring = {**analysis, "stable_enough": analysis["should_finish"], "next_focus": analysis["missing_area"]}
            session = {**merge_scoring(session, question, answer, scoring, now), "session_id": sid}

            finished, reason = should_finish(session)
            if finished:
                session.update(status="completed", completed_at_ms=now, finish_reason=reason)
                rt.assessment_sessions[sid] = session
                return _completed_payload(session, accepted=True)

            next_question = dict(analysis.get("next_question") or fallback_next_question(session))
            session.update(
                current_question=next_question,
                latest_question=str(next_question.get("prompt") or ""),
                last_question_id=str(next_question.get("id") or ""),
            )
            rt.assessment_sessions[sid] = session
            return {
                "finished": False,
                "accepted": True,
                "progress": _progress(session),
                **_question_payload(next_question),
            }

    @router.get("/assessment/state/{session_id}")
    def assessment_state(session_id: str) -> dict[str, Any]:
        session = rt.assessment_sessions.get(session_id, {})
        return {
            "progress": _progress(session),
            "finished": _is_completed(session),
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
