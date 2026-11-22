#!/bin/bash
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
DEST="$HOME/Documents/Resolume Arena/Extra Effects"

echo "=== HS EFFECTS — cai dat (macOS) ==="
echo "Dich: $DEST"
echo

mkdir -p "$DEST"
count=0
for bundle in "$HERE"/*.bundle; do
  [ -e "$bundle" ] || continue
  name="$(basename "$bundle")"
  rm -rf "$DEST/$name"
  cp -R "$bundle" "$DEST/"
  echo "  + $name"
  count=$((count + 1))
done

if [ "$count" -eq 0 ]; then
  echo "Khong tim thay .bundle nao trong thu muc nay."
else
  echo
  echo "Da cai $count effect."
  echo "Mo lai Resolume Arena de nap effect (tab Effects)."
fi

echo
read -n 1 -s -r -p "Bam phim bat ky de dong..."
echo
