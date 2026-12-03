#!/usr/bin/env bash
#
# mayhem/build.sh — build the cactus engine (cactus-kernels -> cactus-graph -> cactus-engine) for x86_64,
# its fuzz harnesses, and the upstream graph test suite used as the functional oracle.
#
# Upstream only builds for AArch64 (-march=armv8.2-a+fp16+dotprod+i8mm, <arm_neon.h> everywhere).
# mayhem/neon_shim/arm_neon.h maps the NEON intrinsics onto SIMDe (libsimde-dev) so the UNMODIFIED
# upstream sources compile on x86_64; clang's -fnative-half-type lets __fp16 be used as a value type
# as on ARM. Upstream's CMake hardcodes the ARM -march and -flto, so the sources (the same lists the
# CMakeLists.txt files name) are compiled here directly.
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
OUT="$SRC/mayhem/build"          # gitignored by upstream's **/build/
mkdir -p "$OUT"

VERSION="$(tr -d '[:space:]' < CACTUS_VERSION)"
COMMON=(-std=c++20 -pthread -Xclang -fnative-half-type -Xclang -fnative-half-arguments-and-returns
        -I"$SRC/mayhem/neon_shim"
        -I"$SRC/cactus-kernels" -I"$SRC/cactus-kernels/src" -I"$SRC/cactus-kernels/libs"
        -I"$SRC/cactus-graph" -I"$SRC/cactus-graph/src"
        -I"$SRC/cactus-engine" -I"$SRC/cactus-engine/src" -I"$SRC/cactus-engine/libs"
        -DCACTUS_USE_CURL=1 "-DCACTUS_COMPILE_TIME_VERSION=\"$VERSION\"")

# Library sources, as listed by the three CMakeLists.txt (Linux: metal stubs, no .mm).
LIB_SRCS=(cactus-kernels/src/{attention,attention_hybrid,blas,conv,conv2d,dsp,fused,image,lstm,matmul,nn,norms_rope,quants,reduce,scalar,metal_backend_stub}.cpp
          cactus-graph/src/*.cpp
          cactus-engine/src/*.cpp)

# build_lib <objdir> <archive> <flags...>: compile every library source into <archive>.
build_lib() {
  local objdir="$1" lib="$2"; shift 2
  mkdir -p "$objdir"
  printf '%s\n' "${LIB_SRCS[@]}" | xargs -P "$MAYHEM_JOBS" -I{} sh -c \
    'o="$0/$(echo "{}" | tr / _).o"; case "{}" in cactus-engine/src/index.cpp|cactus-graph/src/io.cpp) set -- "$@" ${PACKED_IO_EXTRA_FLAGS:-};; cactus-engine/src/complete.cpp) set -- "$@" ${NONNULL_EXTRA_FLAGS:-};; esac; exec "$@" -c "{}" -o "$o"' "$objdir" "$CXX" "${COMMON[@]}" "$@"
  rm -f "$lib"
  llvm-ar rcs "$lib" "$objdir"/*.o
}

# 1) The project, instrumented: SanCov + ASan+UBSan (halting) + DWARF-3.
#    cactus-engine/src/index.cpp and cactus-graph/src/io.cpp read their packed on-disk formats (index
#    records; the CACT weight-file header) straight out of mmap'd files through pointer casts at
#    unaligned offsets, so UBSan's `alignment` check fires on EVERY valid file, including the ones
#    upstream itself writes (index.cpp:426 in compaction, io.cpp:1092 in MappedFile::parse_header), and
#    would stop those targets on their main path. Only that one check, only for those two files, is
#    relaxed; ASan and the rest of UBSan stay on and halting everywhere.
#    cactus-engine/src/complete.cpp: cactus_tokenize ends in memcpy(token_buffer, toks.data(),
#    toks.size()*4), and an empty token list (empty text) has toks.data() == nullptr, so UBSan's
#    `nonnull-attribute` fires on every empty string (a zero-byte copy). Only that check, only in
#    that file, is relaxed.
FUZZ_FLAGS=(-fsanitize=fuzzer-no-link $SANITIZER_FLAGS $DEBUG_FLAGS -O1)
case " $SANITIZER_FLAGS " in
  *undefined*) export PACKED_IO_EXTRA_FLAGS="-fno-sanitize=alignment" NONNULL_EXTRA_FLAGS="-fno-sanitize=nonnull-attribute" ;;
  *) export PACKED_IO_EXTRA_FLAGS="" NONNULL_EXTRA_FLAGS="" ;;
esac
build_lib "$OUT/obj-fuzz" "$OUT/libcactus_fuzz.a" "${FUZZ_FLAGS[@]}"
export PACKED_IO_EXTRA_FLAGS="" NONNULL_EXTRA_FLAGS=""

# 2) Harnesses: libFuzzer binary + standalone reproducer each, LSan off.
"$CXX" "${FUZZ_FLAGS[@]}" -c mayhem/lsan_off.cc -o "$OUT/lsan_off.o"
"$CC" $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"
for h in fuzz_graph_load fuzz_image fuzz_index fuzz_weights fuzz_wav fuzz_prompt fuzz_bundle; do
  "$CXX" "${COMMON[@]}" "${FUZZ_FLAGS[@]}" -Imayhem/harnesses -c "mayhem/harnesses/$h.cc" -o "$OUT/$h.o"
  "$CXX" "${FUZZ_FLAGS[@]}" $LIB_FUZZING_ENGINE "$OUT/$h.o" "$OUT/lsan_off.o" "$OUT/libcactus_fuzz.a" \
      -lcurl -pthread -lm -o "$SRC/$h"
  "$CXX" "${FUZZ_FLAGS[@]}" "$OUT/standalone_main.o" "$OUT/$h.o" "$OUT/lsan_off.o" "$OUT/libcactus_fuzz.a" \
      -lcurl -pthread -lm -o "$SRC/$h-standalone"
done

# 3) Oracle: upstream's own graph test programs, NORMAL flags (no sanitizers), against a clean build.
TEST_FLAGS=(-O2 $COVERAGE_FLAGS)
build_lib "$OUT/obj-test" "$OUT/libcactus_test.a" "${TEST_FLAGS[@]}"
mkdir -p "$OUT/tests"
for t in test_io test_graph test_ops; do
  "$CXX" "${COMMON[@]}" "${TEST_FLAGS[@]}" "cactus-graph/tests/$t.cpp" "$OUT/libcactus_test.a" \
      -lcurl -pthread -lm -o "$OUT/tests/$t"
done
echo "build.sh: done"
