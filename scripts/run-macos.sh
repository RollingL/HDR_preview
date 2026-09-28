#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
export QT_PLUGIN_PATH="$PWD/.tools/env/plugins"
exec "$PWD/build/HDRShelf" "$@"
