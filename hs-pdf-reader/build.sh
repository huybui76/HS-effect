#!/bin/bash
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SDK="$HERE/ffgl-sdk"
THIRD="$HERE/third_party"
SRC="$HERE/src"
OUT="$HERE/out"
NAME="HS PDF Reader"
BUNDLE="$OUT/$NAME.bundle"

if [ ! -f "$SDK/source/lib/FFGLSDK.cpp" ]; then
  echo "FFGL SDK missing. Run ./setup.sh first."
  exit 1
fi
if [ ! -f "$THIRD/pdfium/lib/libpdfium.dylib" ]; then
  echo "pdfium missing in third_party/pdfium"
  exit 1
fi

rm -rf "$BUNDLE"
mkdir -p "$BUNDLE/Contents/MacOS" "$BUNDLE/Contents/Frameworks"

SOURCES=(
  "$SDK/source/lib/FFGLSDK.cpp"
  "$SRC/PdfReader.cpp"
  "$SRC/Media.cpp"
)

clang++ -std=c++17 -O3 -DGL_SILENCE_DEPRECATION \
  -arch arm64 -arch x86_64 -mmacosx-version-min=11.0 \
  -bundle -undefined dynamic_lookup \
  -I"$SDK/source/lib" -I"$SDK/source/lib/ffgl" \
  -I"$THIRD" -I"$THIRD/pdfium/include" \
  -framework OpenGL -framework CoreFoundation -framework CoreGraphics -framework CoreText -framework AppKit \
  "${SOURCES[@]}" \
  -o "$BUNDLE/Contents/MacOS/$NAME"

cp "$THIRD/pdfium/lib/libpdfium.dylib" "$BUNDLE/Contents/Frameworks/"
cp "$THIRD/pdfium/LICENSE" "$BUNDLE/Contents/Frameworks/pdfium-LICENSE.txt" 2>/dev/null || true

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
	<string>com.local.hspdfreader</string>
	<key>CFBundleInfoDictionaryVersion</key>
	<string>6.0</string>
	<key>CFBundleName</key>
	<string>$NAME</string>
	<key>CFBundlePackageType</key>
	<string>BNDL</string>
	<key>CFBundleShortVersionString</key>
	<string>1.1.0</string>
	<key>CFBundleVersion</key>
	<string>1.1.0</string>
	<key>CFBundleSignature</key>
	<string>????</string>
	<key>LSMinimumSystemVersion</key>
	<string>11.0</string>
</dict>
</plist>
PLIST

codesign --force --deep --sign - "$BUNDLE" >/dev/null 2>&1 || true

echo "Built: $BUNDLE"
file "$BUNDLE/Contents/MacOS/$NAME"
