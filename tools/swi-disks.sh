#!/bin/sh
# Writes the instrument library as SID-Wizard instrument disks: one or more D64 per category,
# at most 144 instruments a disk (the directory of a 1541 disk holds 144 files).
# Usage: tools/swi-disks.sh LIBRARY/8580 OUTDIR [groovegoat binary]
# Needs c1541 (VICE).
set -e
LIB="$1"; OUT="$2"; GG="${3:-$(dirname "$0")/../build/macnative/groovegoat}"
[ -d "$LIB" ] && [ -n "$OUT" ] || { echo "usage: $0 LIBRARY/8580 OUTDIR [groovegoat]"; exit 1; }
CHIP=$(basename "$LIB")
TMP=$(mktemp -d)
mkdir -p "$OUT"
ls "$LIB" | while IFS= read -r CAT; do
  [ -d "$LIB/$CAT" ] || continue
  rm -f "$TMP"/*.swi "$TMP/names"
  find "$LIB/$CAT" -name '*.ins' | sort | while IFS= read -r INS; do
    # 12 characters for the C64 name: lower case letters and digits, made unique
    base=$(basename "$INS" .ins | tr 'A-Z' 'a-z' | tr -c 'a-z0-9\n' '-' | tr -s '-' | sed 's/^-//; s/-$//' | cut -c1-12)
    name="$base"; n=2
    while grep -qx "$name" "$TMP/names" 2>/dev/null; do name="$(echo "$base" | cut -c1-$((11 - ${#n})))-$n"; n=$((n + 1)); done
    echo "$name" >> "$TMP/names"
    HOME="$TMP" "$GG" "$INS" --export="$TMP/$name.swi" > /dev/null 2>&1 || echo "skipped: $INS" >&2
  done
  total=$(ls "$TMP"/*.swi 2>/dev/null | wc -l | tr -d ' ')
  [ "$total" -gt 0 ] || continue
  disks=$(( (total + 143) / 144 ))
  d=1
  ls "$TMP"/*.swi | split -l 144 - "$TMP/part."
  for part in "$TMP"/part.*; do
    label=$(echo "$CAT" | tr 'A-Z' 'a-z' | tr -c 'a-z0-9\n' ' ' | cut -c1-13)
    file=$(echo "$CAT" | tr 'A-Z ' 'a-z-' | tr -c 'a-z0-9\n-' '-')
    [ "$disks" -gt 1 ] && { label="$(echo "$label" | cut -c1-11) $d"; file="$file-$d"; }
    img="$OUT/$CHIP-$file.d64"
    set -- -format "$label,$(echo "$CHIP" | cut -c1-2)" d64 "$img"
    while IFS= read -r swi; do set -- "$@" -write "$swi" "$(basename "$swi")"; done < "$part"
    c1541 "$@" > /dev/null 2>&1
    echo "$img: $(wc -l < "$part" | tr -d ' ') instruments"
    d=$((d + 1))
  done
  rm -f "$TMP"/part.*
done
rm -rf "$TMP"
