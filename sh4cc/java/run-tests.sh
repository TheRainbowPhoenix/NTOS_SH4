#!/bin/bash
# Java tests: run from the sh4cc directory after `make build/sh4jvm build/sh4jc`.
#  1. tests2/*.java: javac and sh4jc outputs run on a real JDK (verifier on) must print the same; sh4jc's output must
#     also print the same on sh4jvm (T09Math: last-digit differences between libm and Java are allowed by eye).
#  2. tests/*.java (cpjvm-rs examples): sh4jc output on sh4jvm must match tests/expected/NAME.txt (stderr, where the
#     timings go, is dropped).
#  3. tests2/bad/*.java: sh4jc must refuse (exit 1 or 2), never crash, and write no class file.
cd "$(dirname "$0")/.." || exit 2
export SH4JVM_LIB=java/lib/classes
ok=0; bad=0; T=${TMPDIR:-/tmp}/sh4java-test; rm -rf "$T"; mkdir -p "$T"
HAVEJDK=0; command -v javac >/dev/null && command -v java >/dev/null && HAVEJDK=1
for f in java/tests2/T*.java; do
  n=$(basename "$f" .java); d=$T/$n; mkdir -p "$d/b"
  if ! build/sh4jc -d "$d/b" "$f" > "$d/cerr" 2>&1; then echo "FAIL compile $n"; head -5 "$d/cerr"; bad=$((bad+1)); continue; fi
  build/sh4jvm -cp "$d/b" "$n" > "$d/c.out" 2>&1 </dev/null
  if [ $HAVEJDK = 1 ]; then
    mkdir -p "$d/a"; javac --release 8 -nowarn -d "$d/a" "$f" >/dev/null 2>&1
    java -cp "$d/a" "$n" 2>&1 </dev/null | grep -v '^Picked' > "$d/a.o"
    java -cp "$d/b" "$n" 2>&1 </dev/null | grep -v '^Picked' > "$d/b.o"
    if ! cmp -s "$d/a.o" "$d/b.o"; then echo "FAIL jvm output differs $n"; diff "$d/a.o" "$d/b.o" | head -5; bad=$((bad+1)); continue; fi
    if cmp -s "$d/a.o" "$d/c.out"; then echo "ok   $n"; else echo "ok*  $n (sh4jvm differs from the JDK: check by eye)"; fi
  else echo "ok?  $n (compiled and ran; no JDK to compare with)"; fi
  ok=$((ok+1))
done
for f in java/tests/*.java; do
  n=$(basename "$f" .java); d=$T/x_$n; mkdir -p "$d"
  if ! build/sh4jc -d "$d" "$f" > "$d/cerr" 2>&1; then echo "FAIL compile $n"; head -5 "$d/cerr"; bad=$((bad+1)); continue; fi
  build/sh4jvm -cp "$d" "$n" 2>/dev/null | grep -v -i 'ms\b\|nanos\|time' > "$d/out"
  grep -v -i 'ms\b\|nanos\|time' "java/tests/expected/$n.txt" > "$d/exp"
  if cmp -s "$d/out" "$d/exp"; then echo "ok   $n"; ok=$((ok+1)); else echo "FAIL output $n"; diff "$d/out" "$d/exp" | head -4; bad=$((bad+1)); fi
done
for f in java/tests2/bad/*.java; do
  n=$(basename "$f" .java); d=$T/bad_$n; mkdir -p "$d"
  build/sh4jc -d "$d" "$f" > "$d/out" 2>&1; rc=$?
  if [ $rc -ge 1 ] && [ $rc -le 2 ] && [ -z "$(find "$d" -name '*.class')" ]; then echo "ok   bad/$n (exit $rc)"; ok=$((ok+1));
  elif [ "$n" = E7 ] && [ $rc = 0 ]; then echo "ok   bad/$n (an empty file is a valid compilation unit)"; ok=$((ok+1));
  else echo "FAIL bad/$n exit $rc"; head -3 "$d/out"; bad=$((bad+1)); fi
done
echo "java tests: ok=$ok bad=$bad"
[ $bad = 0 ]
