#!/usr/bin/env bash
# run_ghidra_lift.sh - Ghidra headless analysis + PPC64 -> AArch64 lifting.
#
# Given a *decrypted* XEX (raw PPC64 image), this:
#   1. runs Ghidra headless to discover functions (tools/ghidra/ghidra_lift.py)
#   2. lifts every discovered function with rottr_ppc2arm
#   3. writes build/ir/*.arm64 + build/ir/manifest.txt
#
# Environment:
#   GHIDRA_DIR   path to an unpacked Ghidra install (required)
#   DECRYPTED    path to the decrypted XEX/raw PPC64 image (required)
#   BUILD        build dir with rottr_ppc2arm (default: build/host)
#   OUT          output dir (default: build/ir)
set -euo pipefail

: "${GHIDRA_DIR:?set GHIDRA_DIR to an unpacked Ghidra install}"
: "${DECRYPTED:?set DECRYPTED to a decrypted XEX / raw PPC64 image}"
BUILD="${BUILD:-build/host}"
OUT="${OUT:-build/ir}"
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
ANALYZE="$GHIDRA_DIR/support/analyzeHeadless"

mkdir -p "$OUT" "$OUT/ppc" "$OUT/arm64"
PROJ="$(mktemp -d)"

echo "== Ghidra headless analysis =="
"$ANALYZE" "$PROJ" rottr -import "$DECRYPTED" \
    -scriptPath "$REPO/tools/ghidra" \
    -postScript ghidra_lift.py "$OUT/ppc" \
    -deleteProject

echo "== Lifting functions with rottr_ppc2arm =="
P2A="$BUILD/rottr_ppc2arm"
[ -x "$P2A" ] || P2A="$REPO/$BUILD/rottr_ppc2arm"
n=0
: > "$OUT/manifest.txt"
for f in "$OUT"/ppc/*.ppc; do
    [ -e "$f" ] || continue
    base="$(basename "$f" .ppc)"
    if "$P2A" "$f" "$OUT/arm64/$base.arm64" 2>>"$OUT/lift.log"; then
        echo "$base" >> "$OUT/manifest.txt"
        n=$((n+1))
    else
        echo "SKIP $base" | tee -a "$OUT/lift.log"
    fi
done
echo "lifted $n functions -> $OUT/arm64"
rm -rf "$PROJ"