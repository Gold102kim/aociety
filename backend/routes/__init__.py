"""HTTP/WebSocket routers of the hardware-care service, one per domain.

Each module exposes ``build_router(rt: CareRuntime) -> APIRouter``; routes read
shared state from ``rt`` at call time and never hold module-level singletons.
"""
