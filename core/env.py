"""Single implementation of the project-local ``.env`` loader.

Both FastAPI services used to carry their own copy with different override
rules. The rules are kept per caller (``force_keys``) so behaviour does not
change, but the parsing now lives in one place and tests can opt out with
``AOCIETY_SKIP_DOTENV=1`` so a developer's real keys never leak into a run.
"""

from __future__ import annotations

import os
from collections.abc import Iterable
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parent.parent
DOTENV_PATH = PROJECT_ROOT / ".env"


def parse_dotenv(text: str) -> dict[str, str]:
    values: dict[str, str] = {}
    for raw_line in text.splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = key.strip()
        if key:
            values[key] = value.strip()
    return values


def load_project_env(force_keys: Iterable[str] | None = None, path: Path | None = None) -> dict[str, str]:
    """Load ``.env`` into ``os.environ``.

    ``force_keys=None``: every key in the file overrides the process env.
    Otherwise only ``force_keys`` override; other keys use ``setdefault``.
    Returns the parsed values (empty when skipped or missing).
    """
    if os.environ.get("AOCIETY_SKIP_DOTENV", "").strip() in {"1", "true", "yes"}:
        return {}
    env_path = path or DOTENV_PATH
    if not env_path.exists():
        return {}
    values = parse_dotenv(env_path.read_text(encoding="utf-8"))
    forced = None if force_keys is None else set(force_keys)
    for key, value in values.items():
        if forced is None or key in forced:
            os.environ[key] = value
        else:
            os.environ.setdefault(key, value)
    return values
