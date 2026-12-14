"""GardenControl Server: central management of GardenControl controllers (docs/HYBRID_ARCHITECTURE.md)."""
import os
from pathlib import Path


def _find_version() -> str:
    """GC_VERSION wins; otherwise the nearest VERSION file above the package: server/VERSION in the repository
    (the server has its own version, ADR-038; the root VERSION belongs to the firmware), /app/VERSION in the image."""
    env = os.environ.get("GC_VERSION", "").strip()
    if env:
        return env
    for d in Path(__file__).resolve().parents[1:]:
        f = d / "VERSION"
        if f.is_file():
            return f.read_text().strip()
    return "unknown"


__version__ = _find_version()
