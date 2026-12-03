#!/usr/bin/env bash
set -euo pipefail

gcovr --root "$(cd "$(dirname "$0")/.." && pwd)" \
  --filter 'include/(cover-cache|covers|cover-worker)\.hpp$' \
  --print-summary --fail-under-line 95
