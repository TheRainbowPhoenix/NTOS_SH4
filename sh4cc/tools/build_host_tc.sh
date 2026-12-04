#!/usr/bin/env bash
# Build the PC tools natively for the requested 32-bit host ABI.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p ../host-bin
flags=(-O2 -fsigned-char -fwrapv -Werror=implicit-function-declaration)
case "$1" in
  linux) flags+=(-m32); ext= ;;
  windows) flags+=(-static); ext=.exe ;;
  *) exit 2 ;;
esac
build() {
  local name="$1"; shift
  gcc "${flags[@]}" "$@" -o "../host-bin/$name$ext"
}
build sh4cc sh4cc.c
build shlink shlink.c
build asmsh_lite asm/asmsh_lite.c
cp "../host-bin/asmsh_lite$ext" "../host-bin/asmsh$ext"
build sh4sim sh4sim.c
build sh4cpp cpp/sh4cpp.c
build sh4jc java/sh4jc.c
build rc -x c neptune/tc/RC.C
build cc tools/host_cc.c
build sh4cxx -DSH4CXX tools/host_cc.c
