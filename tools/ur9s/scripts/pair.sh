#!/usr/bin/env bash
# Thin wrapper — shared implementation lives in tools/common/scripts/pair.sh.
set -uo pipefail
COMMON="$(cd "$(dirname "$0")/../../common" && pwd)"
exec bash "$COMMON/scripts/pair.sh" "$@"
