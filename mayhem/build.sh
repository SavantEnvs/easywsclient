#!/usr/bin/env bash
#
# mayhem/build.sh — builds the two fuzz harnesses (sanitized, DWARF 3), their -standalone
# reproducers, and the oracle test (normal flags). easywsclient is a single translation unit with no
# dependencies, so the build is offline and re-runnable by construction. Build output goes to
# build/ (gitignored upstream) so `git clean -ffdX` removes it.
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
mkdir -p build/test

# 1) The project, sanitized, with SanCov so the fuzzers see coverage inside easywsclient.cpp.
CXXF="-std=gnu++17 $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -I$SRC -I$SRC/mayhem"
$CXX $CXXF -c easywsclient.cpp -o build/easywsclient.o
$CXX $CXXF -c mayhem/mock_net.cpp -o build/mock_net.o
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o build/lsan_off.o

# 2) Harnesses: libFuzzer binary + standalone reproducer each.
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o build/standalone_main.o
for t in easyws_fuzzer easyws_response_fuzzer; do
  $CXX $CXXF -c "mayhem/$t.cpp" -o "build/$t.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "build/$t.o" build/easywsclient.o \
      build/mock_net.o build/lsan_off.o -o "/mayhem/$t"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "build/$t.o" build/standalone_main.o build/easywsclient.o \
      build/mock_net.o build/lsan_off.o -o "/mayhem/$t-standalone"
done

# 3) The oracle test, with the project's NORMAL flags (no sanitizers, no -gdwarf-3).
$CXX -std=gnu++17 -O1 $COVERAGE_FLAGS -I"$SRC" -I"$SRC/mayhem" \
    easywsclient.cpp mayhem/mock_net.cpp mayhem/oracle_test.cpp -o build/test/oracle_test
