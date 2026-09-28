#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
[[ "$(uname -sm)" == 'Darwin arm64' ]] || { echo 'This bootstrap targets Apple Silicon macOS.'; exit 1; }
mkdir -p .tools
if [[ ! -x .tools/bin/micromamba ]]; then
  curl -fLsS https://micro.mamba.pm/api/micromamba/osx-arm64/latest -o .tools/micromamba.tar.bz2
  tar -xjf .tools/micromamba.tar.bz2 -C .tools bin/micromamba
fi
if [[ -f docs/environment-osx-arm64.lock ]]; then
  .tools/bin/micromamba create -y -r "$PWD/.tools/mamba" -p "$PWD/.tools/env" -f docs/environment-osx-arm64.lock
else
  .tools/bin/micromamba create -y -r "$PWD/.tools/mamba" -p "$PWD/.tools/env" -c conda-forge cmake ninja qt6-main=6.11.2 openimageio=3.1.17.0 fmt gh
fi

./scripts/repair-macos-environment.sh
