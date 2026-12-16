#!/usr/bin/env bash
#
# mayhem/build.sh — build ygopro-core's fuzz harnesses and its functional self-test.
#
# Upstream builds with premake (static lib "ocgcore" = every *.cpp at the repo root, C++14,
# LUA_USE_LINUX, against Lua 5.4 compiled as C++). premake is not packaged, so this compiles the
# same file set directly. Lua comes prebuilt from /opt/toolchains/deps/lua-5.4.8 (mayhem/Dockerfile).
# Everything is written under build/ (gitignored upstream), and the build is re-runnable offline.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

LUA=/opt/toolchains/deps/lua-5.4.8
[ -f "$LUA/lib/liblua.a" ] || { echo "missing $LUA/lib/liblua.a (built by mayhem/Dockerfile)" >&2; exit 1; }
cd "$SRC"
OUT="$SRC/build/mayhem"
mkdir -p "$OUT/fuzz-obj" "$OUT/test-obj"

# compile_lib <objdir> <flags...>: every upstream *.cpp -> <objdir>/libocgcore.a
compile_lib() {
  local objdir="$1"; shift
  rm -f "$objdir"/*.o "$objdir/libocgcore.a"
  ls ./*.cpp | xargs -P "$MAYHEM_JOBS" -I{} sh -c \
    'f="$1"; shift; d="$1"; shift; exec "$CXX" "$@" -c "$f" -o "$d/$(basename "$f" .cpp).o"' \
    _ {} "$objdir" -std=c++14 -DLUA_USE_LINUX -I"$LUA/include" "$@"
  ar rcs "$objdir/libocgcore.a" "$objdir"/*.o
}

# 1) The project itself, sanitized + coverage-instrumented, DWARF 3.
# shellcheck disable=SC2086
compile_lib "$OUT/fuzz-obj" $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link

# 2) Harnesses: libFuzzer binary + standalone reproducer each, LSan off at build time.
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"
for h in fuzz_script fuzz_responses fuzz_card_script; do
  # shellcheck disable=SC2086
  $CXX -std=c++14 $SANITIZER_FLAGS $DEBUG_FLAGS -I. -I"$LUA/include" -c "mayhem/harnesses/$h.cpp" -o "$OUT/$h.o"
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/$h.o" "$OUT/lsan_off.o" \
    "$OUT/fuzz-obj/libocgcore.a" "$LUA/lib/liblua.a" -ldl -lm -o "$OUT/$h"
  # shellcheck disable=SC2086
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/$h.o" "$OUT/standalone_main.o" "$OUT/lsan_off.o" \
    "$OUT/fuzz-obj/libocgcore.a" "$LUA/lib/liblua.a" -ldl -lm -o "$OUT/$h-standalone"
done

# 3) Functional self-test with the project's normal flags (upstream ships no tests).
# shellcheck disable=SC2086
compile_lib "$OUT/test-obj" -O2 $COVERAGE_FLAGS
# shellcheck disable=SC2086
$CXX -std=c++14 -O2 $COVERAGE_FLAGS -I. -I"$LUA/include" mayhem/tests/ocg_selftest.cpp \
  "$OUT/test-obj/libocgcore.a" "$LUA/lib/liblua.a" -ldl -lm -o "$OUT/ocg_selftest"
echo "build OK: $(ls "$OUT")"
