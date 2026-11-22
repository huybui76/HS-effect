#!/bin/bash
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SDK="$HERE/ffgl-sdk"
SDK_REPO="https://github.com/resolume/ffgl"
SDK_COMMIT="5b6e07840277df9ec35a228b9eb067636316350f"

if [ ! -d "$SDK/.git" ]; then
  echo "cloning FFGL SDK..."
  git clone "$SDK_REPO" "$SDK"
fi

cd "$SDK"
git fetch --all --quiet
git checkout --quiet "$SDK_COMMIT"

if git apply --check "$HERE/patches/ffgl-macos-build.patch" 2>/dev/null; then
  git apply "$HERE/patches/ffgl-macos-build.patch"
  echo "SDK patched"
else
  echo "patch already applied or does not apply"
fi
