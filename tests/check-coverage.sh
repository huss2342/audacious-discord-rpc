#!/usr/bin/env bash
set -euo pipefail

gcovr --root "$(cd "$(dirname "$0")/.." && pwd)" \
  --filter 'include/(cover-cache|covers|cover-worker)\.hpp$' \
  --filter 'src/fetch-curl\.cpp$' \
  --print-summary --fail-under-line 96
