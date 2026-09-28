#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
# conda-forge libheif 1.23.5 contains an absolute Homebrew reference.
# Use the already-installed matching SONAME in this isolated environment.
lib="$PWD/.tools/env/lib/libheif.1.dylib"
if [[ -f "$lib" ]] && otool -L "$lib" | grep -q '/opt/homebrew/opt/webp/lib/libsharpyuv.0.dylib'; then
  install_name_tool -change /opt/homebrew/opt/webp/lib/libsharpyuv.0.dylib @rpath/libsharpyuv.0.dylib "$lib"
  codesign --force --sign - "$lib"
fi
