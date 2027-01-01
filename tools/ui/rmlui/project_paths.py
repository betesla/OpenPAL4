"""Paths to the authored game data used by the RmlUi resource tools."""

from pathlib import Path
import sys


ROOT = Path(sys._MEIPASS) if getattr(sys, "frozen", False) else Path(__file__).resolve().parents[3]
RMLUI_ASSETS = ROOT / "assets/rmlui"
