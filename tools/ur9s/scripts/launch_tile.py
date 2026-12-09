#!/usr/bin/env python3
"""Thin wrapper delegating to tools/common/scripts/launch_tile.py."""
import os
import runpy
import sys

COMMON = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "common", "scripts", "launch_tile.py"))

if __name__ == "__main__":
    sys.argv[0] = COMMON
    runpy.run_path(COMMON, run_name="__main__")
