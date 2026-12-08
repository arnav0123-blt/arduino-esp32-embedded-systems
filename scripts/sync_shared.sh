#!/usr/bin/env bash
# Copies the canonical headers in docs/shared/ into every sketch folder that
# already contains a copy of the same file.
set -euo pipefail
cd "$(dirname "$0")/.."
for h in Filters.h Debounce.h EnvSensor.h; do
  find . -name "$h" -not -path "./docs/*" | while read -r f; do
    cp "docs/shared/$h" "$f"
    echo "updated $f"
  done
done
