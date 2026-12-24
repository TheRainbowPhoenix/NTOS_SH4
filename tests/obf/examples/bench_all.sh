#!/bin/bash
# bench_all.sh : verify correctness and measure cycles for every protection
# level on two workloads, using the DSP/cache-accurate ExQlem.
set -e
H=../harness
cd "$(dirname "$0")"
Q(){ MACH=classpad ICOUNT= TMO=8 python3 $H/run.py "$1"; }      # correctness (fast)
QC(){ MACH=classpad,cache-model=on ICOUNT=shift=0,sleep=off TMO=25 python3 $H/run.py "$1"; } # cycles

levels=( "plain|" "subst|-obf-subst" "opaque-sat|-obf-sat" \
  "dsp60|-obf-dsp -obf-dsp-rate 60" "dsp100|-obf-dsp -obf-dsp-rate 100" \
  "shuffle|-obf-shuffle" "flatten|-obf-flatten" \
  "L1|-obf1" "L2|-obf2" "L3|-obf3" )

echo "=== ARC4 (memory-bound) — correctness vs plain, then cycles ==="
./bw.sh ba_plain.elf arc4b.c -DFLAG='"CTF{bench}"' 2>/dev/null
REF=$(Q ba_plain.elf | grep -o 'CHK=0x[0-9a-f]*')
printf "%-11s %-12s %-10s %s\n" level CHK cycles ratio
base=0
for spec in "${levels[@]}"; do
  name=${spec%%|*}; flags=${spec#*|}
  ./bw.sh ba_$name.elf arc4b.c -DFLAG='"CTF{bench}"' $flags 2>/dev/null
  chk=$(Q ba_$name.elf | grep -o 'CHK=0x[0-9a-f]*')
  cyc=$(QC ba_$name.elf | grep -o 'cycles=[0-9]*' | cut -d= -f2)
  [ "$name" = plain ] && base=$cyc
  ok=OK; [ "$chk" = "$REF" ] || ok=BAD
  ratio=$(awk "BEGIN{printf \"%.2fx\", $cyc/$base}")
  printf "%-11s %-12s %-10s %s %s\n" "$name" "$chk" "$cyc" "$ratio" "$ok"
done

echo; echo "=== keyed hash (compute-bound) — cycles ==="
hlevels=( "plain|" "opaque-sat|-obf-sat" "dsp100|-obf-dsp -obf-dsp-rate 100" "L2|-obf2" "L3|-obf3" )
./bw.sh hb_plain.elf hashb.c 2>/dev/null
HREF=$(Q hb_plain.elf | grep -o 'H=0x[0-9a-f]*'); hbase=0
printf "%-11s %-12s %-10s %s\n" level H cycles ratio
for spec in "${hlevels[@]}"; do
  name=${spec%%|*}; flags=${spec#*|}
  ./bw.sh hb2_$name.elf hashb.c $flags 2>/dev/null
  h=$(Q hb2_$name.elf | grep -o 'H=0x[0-9a-f]*')
  cyc=$(QC hb2_$name.elf | grep -o 'cycles=[0-9]*' | cut -d= -f2)
  [ "$name" = plain ] && hbase=$cyc
  ok=OK; [ "$h" = "$HREF" ] || ok=BAD
  ratio=$(awk "BEGIN{printf \"%.2fx\", $cyc/$hbase}")
  printf "%-11s %-12s %-10s %s %s\n" "$name" "$h" "$cyc" "$ratio" "$ok"
done
