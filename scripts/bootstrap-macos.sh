#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
[[ "$(uname -sm)" == 'Darwin arm64' ]] || { echo 'This bootstrap targets Apple Silicon macOS.'; exit 1; }
xcrun --find clang++ >/dev/null 2>&1 && xcrun --show-sdk-path >/dev/null 2>&1 || {
  echo 'Install Xcode Command Line Tools with xcode-select --install, then retry.'; exit 1;
}
[[ -f scripts/environment-osx-arm64.lock ]] || { echo 'Missing scripts/environment-osx-arm64.lock; restore it from Git before installing.'; exit 1; }
mkdir -p .tools
if [[ ! -x .tools/bin/micromamba ]]; then
  curl --retry 3 -fLsS https://micro.mamba.pm/api/micromamba/osx-arm64/latest -o .tools/micromamba.tar.bz2
  tar -xjf .tools/micromamba.tar.bz2 -C .tools bin/micromamba
fi
.tools/bin/micromamba create -y -r "$PWD/.tools/mamba" -p "$PWD/.tools/env" -f scripts/environment-osx-arm64.lock

./scripts/repair-macos-environment.sh
