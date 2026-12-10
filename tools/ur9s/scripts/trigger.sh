#!/usr/bin/env bash
# Thin wrapper — shared implementation lives in tools/common/scripts/trigger.sh.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
COMMON="$(cd "$ROOT/../common" && pwd)"
export MODEL_ROOT="$ROOT"
exec bash "$COMMON/scripts/trigger.sh" "$@"
