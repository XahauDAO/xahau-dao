#!/bin/sh
# Build the 7 Xahau DAO v0.1 hooks and compare them with hooks/wasm/hashes.csv.
# Author: @Handy_4ndy
#
# Usage: ./build.sh [output_dir]      default output_dir: build/
#
# Toolchain (xrpl-hooks-compiler v1.27: clang-15, wasm-ld, hook-cleaner,
# guard_checker, plus wasm-opt):
#   XAHAU_TOOLCHAIN  folder with tc/ and musl/   default /workspace/xahau_toolchain
# Steps: clang -O3 -> wasm-ld -> wasm-opt -O3 -> wasm-opt (shrink list) -O3
#        -> hook-cleaner -> guard_checker
set -eu
export LC_ALL=C SOURCE_DATE_EPOCH=0 TZ=UTC

HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$HERE/hooks/src
INC=$HERE/hooks/include
REF=$HERE/hooks/wasm/hashes.csv
OUT=${1:-$HERE/build}
TC_ROOT=${XAHAU_TOOLCHAIN:-/workspace/xahau_toolchain}

L=$TC_ROOT/musl/lib/ld-musl-x86_64.so.1
LP=$TC_ROOT/musl/lib:$TC_ROOT/musl/usr/lib
S=$TC_ROOT/tc/bin/wasi-sdk
T=$TC_ROOT/tc

if [ ! -x "$L" ] || [ ! -x "$S/bin/clang-15" ]; then
  echo "Toolchain not found in $TC_ROOT. Set XAHAU_TOOLCHAIN."
  exit 2
fi

run() { "$L" --library-path "$LP" "$@"; }

LIST="--shrink-level=100000000 --coalesce-locals-learning --vacuum --merge-blocks --merge-locals --flatten --ignore-implicit-traps -ffm --const-hoisting --code-folding --code-pushing --dae-optimizing --dce --simplify-globals-optimizing --simplify-locals-nonesting --reorder-locals --rereloop --precompute-propagate --local-cse --remove-unused-brs --memory-packing -c --avoid-reinterprets -O3"

mkdir -p "$OUT"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/src"
cp "$SRC"/*.c "$INC"/*.h "$WORK/src/"

HOOKS="dao_router dao_subscription dao_propose dao_vote dao_payout dao_refund dao_autoclaim"
FAIL=0

printf '%-17s %6s %-64s %-64s %-5s %s\n' hook bytes sha256 hookhash guard result
for h in $HOOKS; do
  cd "$WORK/src"
  log=$WORK/$h.log
  if ! {
    run "$S/bin/clang-15" -resource-dir "$S/lib/clang/15.0.0" -Wno-builtin-macro-redefined '-D__DATE__="Jan  1 1970"' '-D__TIME__="00:00:00"' '-D__TIMESTAMP__="Thu Jan  1 00:00:00 1970"' \
      -O3 --sysroot="$S/share/wasi-sysroot" -xc -ffile-prefix-map=$WORK/src/= -fdiagnostics-print-source-range-info -Werror=implicit-function-declaration --no-standard-libraries -c -o "$WORK/o.o" "$h.c" &&
    run "$S/bin/wasm-ld" -m wasm32 -L"$S/share/wasi-sysroot/lib/wasm32-wasi" --allow-undefined --no-entry --export-all "$WORK/o.o" -o "$WORK/out.wasm" &&
    "$T/wasm-opt" "$WORK/out.wasm" -O3 -o "$WORK/out.wasm" &&
    "$T/wasm-opt" $LIST -o "$WORK/opt.wasm" "$WORK/out.wasm"
  } > "$log" 2>&1; then
    echo "$h: compile or link failed"; cat "$log"; exit 3
  fi
  if grep -qiE 'warning|error' "$log"; then
    echo "$h: compiler warnings"; cat "$log"; exit 3
  fi
  run "$T/bin/hook-cleaner" "$WORK/opt.wasm" > "$WORK/clean.log" 2>&1
  if run "$T/bin/guard_checker" "$WORK/opt.wasm" > "$WORK/guard.log" 2>&1; then guard=pass; else guard=FAIL; FAIL=1; fi
  cp "$WORK/opt.wasm" "$OUT/$h.wasm"

  bytes=$(wc -c < "$OUT/$h.wasm" | tr -d ' ')
  sha=$(sha256sum "$OUT/$h.wasm" | cut -c1-64)
  hh=$(sha512sum "$OUT/$h.wasm" | cut -c1-64 | tr a-f A-F)
  ref=$(grep "^$h," "$REF" || true)
  if [ -n "$ref" ] && [ "$ref" = "$h,$bytes,$sha,$hh,pass" ] && [ "$guard" = pass ]; then
    res=match
  else
    res=MISMATCH; FAIL=1
  fi
  printf '%-17s %6s %s %s %-5s %s\n' "$h" "$bytes" "$sha" "$hh" "$guard" "$res"
done

if [ "$FAIL" = 0 ]; then
  echo "All 7 hooks match hooks/wasm/hashes.csv"
else
  echo "BUILD CHECK FAILED"
  exit 1
fi
