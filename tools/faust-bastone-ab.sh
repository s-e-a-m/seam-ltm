#!/usr/bin/env bash
# Do the Faust specification (stt.bastone in seam.st.lib) and the hand-written
# C++ engine (plugins/_common/seam_decoder.h) describe the same decoder?
# Compares impulse responses sample by sample, in static configuration (the
# Faust has no glides; bastone-ir-dump sets everything before prepare).
# At 48 kHz: body 1/2 x case empty/full x test 0..4 x flat 0/1, with the
# impulse on a0 and, for test 0, also on a1, a2, a3, on each of the 4 faces
# (256 cases); then body 1, case full, test 0, flat 0 and 1 at 96 kHz (32 cases).
# FLAT's gains gw, gf are the engine's (bastone-ir-dump ... gains), passed to
# the Faust as arguments: the Faust says what FLAT does, the engine how loud.
# A full run builds one Faust program per case: about ten minutes.
set -euo pipefail
cd "$(dirname "$0")"
LIBS=../../faust-libraries/src
N=8192
FC=160
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

clang++ -O2 -std=c++17 -I../plugins/_common -I../plugins/bamodulex/source -I../plugins/strx/source \
    -o "$TMP/cppir" bastone-ir-dump.cpp

faust_case() {   # case -> the Faust arguments after (body, fc, test, flat, gw, gf)
  if [ "$1" = full ]; then
    echo "-1.5, (1,300,1.5,2), -6.0, (2,65.5,0.7,-15, 1,1516,2,-4, 3,16000,0.7,6), (1,3150,4,-3), 1, 80"
  else
    echo "0, (0,0,0,0), 0, (0,0,0,0), (0,0,0,0), 0, 80"
  fi
}

status=0
one() {   # body case test flat in face fs
  local BODY=$1 CASE=$2 T=$3 B=$4 IN=$5 F=$6 FS=$7 ROUTE GAINS
  case $IN in
    0) ROUTE="(_,0,0,0)";; 1) ROUTE="(0,_,0,0)";;
    2) ROUTE="(0,0,_,0)";; 3) ROUTE="(0,0,0,_)";;
  esac
  GAINS=$("$TMP/cppir" "$BODY" "$FC" "$FS" "$N" "$T" "$B" "$IN" "$F" "$CASE" gains | tr ' ' ',')
  cat > "$TMP/e.dsp" <<DSP
import("stdfaust.lib");
import("seam.st.lib");
process = _ : $ROUTE : stt.bastone($BODY, $FC, $T, $B, $GAINS, $(faust_case "$CASE")) : ba.selector($F, 4);
DSP
  faust -double -lang cpp -I "$LIBS" -a faust-ab-arch.cpp -o "$TMP/e.cpp" "$TMP/e.dsp"
  clang++ -O2 -std=c++17 -I/usr/local/include -I/opt/homebrew/include -o "$TMP/faustir" "$TMP/e.cpp"
  "$TMP/faustir" "$FS" "$N" > "$TMP/faust.txt"
  "$TMP/cppir" "$BODY" "$FC" "$FS" "$N" "$T" "$B" "$IN" "$F" "$CASE" > "$TMP/cpp.txt"
  python3 - "$TMP/faust.txt" "$TMP/cpp.txt" "$BODY" "$CASE" "$T" "$B" "$IN" "$F" "$FS" <<'PY' || status=1
import sys
a=[float(x) for x in open(sys.argv[1])]
b=[float(x) for x in open(sys.argv[2])]
assert len(a)==len(b), "different lengths: %d vs %d" % (len(a),len(b))
worst=max(abs(x-y) for x,y in zip(a,b))
peak=max(abs(x) for x in a)
ok = worst <= 1e-12
print("%s bastone body=%s case=%s test=%s flat=%s in=a%s face=%s fs=%s worst=%.3e peak=%.3g"
      % ("PASS" if ok else "FAIL", *sys.argv[3:10], worst, peak))
sys.exit(0 if ok else 1)
PY
}

for BODY in 1 2; do
  for CASE in empty full; do
    for T in 0 1 2 3 4; do
      if [ "$T" = 0 ]; then INS="0 1 2 3"; else INS="0"; fi
      for B in 0 1; do
        for IN in $INS; do
          for F in 0 1 2 3; do one $BODY $CASE $T $B $IN $F 48000; done
        done
      done
    done
  done
done
for IN in 0 1 2 3; do
  for F in 0 1 2 3; do one 1 full 0 0 $IN $F 96000; one 1 full 0 1 $IN $F 96000; done
done
exit $status
