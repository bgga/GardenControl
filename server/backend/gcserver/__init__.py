"""GardenControl Server: central management of GardenControl controllers (docs/HYBRID_ARCHITECTURE.md)."""
from pathlib import Path

_root_version = Path(__file__).resolve().parents[3] / "VERSION"
__version__ = _root_version.read_text().strip() if _root_version.exists() else "0.3.0-dev"
