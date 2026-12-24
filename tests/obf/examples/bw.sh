#!/bin/bash
# bw.sh OUT.elf SRC.c [sh4cc flags...] - build a bare-metal test ELF (boot + prog)
set -e
S=${SH4CC_DIR:-../../..}; H=../harness
out=$1; src=$2; shift 2
[ -f $H/boot.o ] || $S/asmsh_lite $H/boot.src -object $H/boot.o
$S/sh4cc "$@" $src -o /tmp/_o.o
$S/shlink -f elf -base 0x8c010000 -e _start -o $out $H/boot.o /tmp/_o.o
