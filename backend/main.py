"""Aociety hardware-care service (port 8010) — composition root only.

Domains live in ``backend/routes/*``; shared state lives on ``CareRuntime``
(``backend/runtime.py``). Architecture and module boundaries:
docs/ARCHITECTURE.md.

    UE5 / emotion_pipeline ──HTTP/WS──► routes ──► CareRuntime
                                                    ├─ AffectRuntime + local_affect (vision/ASR, optional)
                                                    ├─ GlmEmotionAdapter / ArkClient (cloud models)
                                                    ├─ TTSService
                                                    └─ LegacyWorld (lazy, compatibility only)
"""

from __future__ import annotations

import os

from core.env import load_project_env

# The project-local .env wins over stale user/session keys for this service.
load_project_env()

from fastapi import FastAPI  # noqa: E402
from fastapi.middleware.cors import CORSMiddleware  # noqa: E402

from backend.routes import assessment, emotion, legacy_world, memory, tts  # noqa: E402
from backend.runtime import CareRuntime  # noqa: E402

VERSION = "1.1.0"


def create_app(rt: CareRuntime) -> FastAPI:
    app = FastAPI(title="Aociety Hardware Care Service", version=VERSION)
    app.add_middleware(
        CORSMiddleware,
        allow_origins=["*"],
        allow_credentials=True,
        allow_methods=["*"],
        allow_headers=["*"],
    )

    @app.get("/health")
    def health() -> dict:
        return {
            "status": "ok",
            "version": VERSION,
            "emotion_enabled": rt.enable_emotion,
            "glm_enabled": rt.emotion_model.enabled,
            "world_glm_enabled": rt.care_client.enabled,
            "legacy_world_started": rt.legacy.started,
        }

    for module in (emotion, tts, assessment, memory, legacy_world):
        app.include_router(module.build_router(rt))
    return app


runtime = CareRuntime()
app = create_app(runtime)


if __name__ == "__main__":
    import uvicorn

    port = int(os.environ.get("HARDWARE_CARE_PORT", "8010"))
    uvicorn.run("backend.main:app", host="127.0.0.1", port=port, reload=True)
