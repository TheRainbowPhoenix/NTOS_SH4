#!/bin/bash
# java.net against a real HTTP server on this machine (nettest/server.py): the PC build of the VM and the JDK must print the same.
cd "$(dirname "$0")/.." || exit 1
ROOT=$PWD
command -v python3 >/dev/null || { echo "net-test: no python3, skipped"; exit 0; }
T=${TMPDIR:-/tmp}/sh4java-net; rm -rf "$T"; mkdir -p "$T/b" "$T/a"
python3 java/nettest/server.py > "$T/port" 2>/dev/null & SRV=$!
trap 'kill $SRV 2>/dev/null' EXIT
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$T/port" ] && break; sleep 0.3; done
PORT=$(cat "$T/port"); [ -n "$PORT" ] || { echo "FAIL net-test: server did not start"; exit 1; }
export SH4JVM_LIB=$PWD/java/lib/classes
build/sh4jc -d "$T/b" java/nettest/HttpTest.java > "$T/cerr" 2>&1 || { echo "FAIL compile HttpTest"; head -5 "$T/cerr"; exit 1; }
(cd "$T" && "$ROOT/build/sh4jvm" -cp b HttpTest "$PORT" > c.out 2>&1)
if command -v javac >/dev/null && command -v java >/dev/null; then
  javac --release 8 -nowarn -d "$T/a" java/nettest/HttpTest.java >/dev/null 2>&1
  (cd "$T" && java -cp a HttpTest "$PORT" 2>&1 | grep -v '^Picked' > a.o)
  if cmp -s "$T/a.o" "$T/c.out"; then echo "ok   HttpTest (identical to the JDK)"; else echo "FAIL HttpTest differs from the JDK"; diff "$T/a.o" "$T/c.out" | head -10; exit 1; fi
else cat "$T/c.out"; fi
