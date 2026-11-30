"""In-memory key/value memory (placeholder until a real memory store exists)."""

from __future__ import annotations

from typing import Any

from fastapi import APIRouter, Body

from backend.runtime import CareRuntime


def build_router(rt: CareRuntime) -> APIRouter:
    router = APIRouter()

    @router.get("/memory/search")
    def search_memory(query: str = "", limit: int = 10) -> dict[str, Any]:
        return {"results": rt.memory.search(query, limit)}

    @router.post("/memory/store")
    def store_memory(key: str = "", value: str = "", tags: list[str] = Body(default=[])) -> dict[str, str]:
        rt.memory.store(key, value, tags)
        return {"status": "ok"}

    return router
