#!/bin/bash
set -euo pipefail

SDK="${WIPE_FFGL_SDK:-$(cd "$(dirname "$0")" && pwd)/../hs-wipe-pro/ffgl-sdk}"
SRC="$(cd "$(dirname "$0")" && pwd)/src"
OUT="$(cd "$(dirname "$0")" && pwd)/out"
NAME="HS Wipe Pro 1"
BUNDLE="$OUT/$NAME.bundle"

mkdir -p "$BUNDLE/Contents/MacOS"

SOURCES=(
  "$SDK/source/lib/FFGLSDK.cpp"
  "$SRC/WipePro.cpp"
)

clang++ -std=c++17 -O3 \
  -arch arm64 -arch x86_64 -mmacosx-version-min=10.13 \
  -bundle -undefined dynamic_lookup \
  -I"$SDK/source/lib" \
  -framework OpenGL -framework Carbon -framework AppKit \
  "${SOURCES[@]}" \
  -o "$BUNDLE/Contents/MacOS/$NAME"

cat > "$BUNDLE/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleDevelopmentRegion</key>
	<string>English</string>
	<key>CFBundleExecutable</key>
	<string>$NAME</string>
	<key>CFBundleIdentifier</key>
	<string>com.local.wipepro1</string>
	<key>CFBundleInfoDictionaryVersion</key>
	<string>6.0</string>
	<key>CFBundleName</key>
	<string>$NAME</string>
	<key>CFBundlePackageType</key>
	<string>BNDL</string>
	<key>CFBundleShortVersionString</key>
	<string>1.0.0</string>
	<key>CFBundleVersion</key>
	<string>1.0.0</string>
	<key>CFBundleSignature</key>
	<string>????</string>
	<key>LSMinimumSystemVersion</key>
	<string>10.13</string>
</dict>
</plist>
PLIST

codesign --force --sign - "$BUNDLE"
codesign --verify "$BUNDLE"

echo "Built: $BUNDLE"
file "$BUNDLE/Contents/MacOS/$NAME"
