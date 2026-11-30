#!/usr/bin/env bash
#
# mayhem/build.sh — build niagara's file-loader fuzz harnesses and the known-answer self-test.
#
# niagara is a Vulkan renderer with a single GUI executable (CMake + glfw + glslangValidator) and no
# library or tests. Its untrusted input is the asset files it loads (glTF/GLB scenes, OBJ meshes,
# .cache scene caches, DDS textures); those loaders in src/ build and run without a GPU. (SPIR-V
# shaders are not harnessed: niagara loads only the spirv/*.spv its own build compiles from
# src/shaders, and its reflection parser asserts on anything else.) So this compiles the loader translation units directly — the same sources and defines
# upstream's CMakeLists.txt uses, minus glfw/niagara.cpp/device code — into a static library:
#   - once with $SANITIZER_FLAGS $DEBUG_FLAGS (the fuzzed code is instrumented), linked into each
#     harness with libFuzzer and with the standalone driver;
#   - once with normal flags for mayhem/selftest.cpp (the test.sh oracle).
# The bundled dependencies are the repo's git submodules (extern/volk, meshoptimizer, glm, fast_obj,
# cgltf) and the vendored extern/bcdec.h, all in the checkout. The Vulkan headers come from apt
# (libvulkan-dev). Nothing is fetched: the build runs offline and is re-runnable
# (every object is rebuilt into mayhem/out/, which is gitignored).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
: "${STANDALONE_FUZZ_MAIN:=/opt/mayhem/StandaloneFuzzTargetMain.c}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

for d in extern/volk extern/meshoptimizer extern/glm extern/fast_obj extern/cgltf; do
  [ -n "$(ls -A "$d" 2>/dev/null)" ] || { echo "build.sh: submodule $d is empty (check out with --recursive)" >&2; exit 1; }
done

OUT="$SRC/mayhem/out"
mkdir -p "$OUT"

DEFS="-DVK_NO_PROTOTYPES -DGLFW_INCLUDE_NONE -DGLM_FORCE_XYZW_ONLY -DGLM_FORCE_QUAT_DATA_XYZW -DGLM_FORCE_QUAT_CTOR_XYZW"
INCS="-I$SRC/src -I$SRC/extern -I$SRC/extern/fast_obj -I$SRC/extern/cgltf -I$SRC/extern/glm -I$SRC/extern/volk -I$SRC/extern/meshoptimizer/src"

LIB_SRCS=(src/scene.cpp src/scenecache.cpp src/fileutils.cpp src/extern.cpp src/textures.cpp
          src/resources.cpp extern/volk/volk.c)
for f in extern/meshoptimizer/src/*.cpp; do LIB_SRCS+=("$f"); done

# build_lib <dir> <cflags...>: compile LIB_SRCS into <dir>/libniagara.a
build_lib() {
  local dir="$1"; shift
  local flags="$*"
  rm -rf "$dir"; mkdir -p "$dir"
  printf '%s\n' "${LIB_SRCS[@]}" | DIR="$dir" FLAGS="$flags" DEFS="$DEFS" INCS="$INCS" \
    xargs -P "$MAYHEM_JOBS" -I{} bash -c '
      f="{}"; o="$DIR/$(echo "$f" | tr / _).o"
      case "$f" in
        *.c) exec $CC $FLAGS $DEFS $INCS -c "$f" -o "$o" ;;
        *)   exec $CXX -std=c++17 $FLAGS $DEFS $INCS -c "$f" -o "$o" ;;
      esac'
  rm -f "$dir/libniagara.a"
  ar rcs "$dir/libniagara.a" "$dir"/*.o
}

# Two UBSan checks are relaxed because they fire on benign patterns on every ordinary input, which
# would stop each run before it reaches any deeper code (ASan and the rest of UBSan stay halting):
#  - nonnull-attribute: meshopt_opacityMapCompact does memcpy(dst, NULL, 0) for a scene with no
#    opacity-map data (extern/meshoptimizer/src/opacitymap.cpp), i.e. every scene without alpha masks;
#  - alignment: appendMeshlet reads the meshlet triangle bytes as unaligned uint32 groups
#    (src/scene.cpp:50), which happens for most meshes. The out-of-bounds part of that read is still
#    caught by ASan.
RELAX_FLAGS=""
[ -z "$SANITIZER_FLAGS" ] || RELAX_FLAGS="-fno-sanitize=nonnull-attribute,alignment"

# 1) Sanitized + DWARF-3 library, harnesses (libFuzzer) and standalone reproducers.
build_lib "$OUT/fuzz" -O1 -fsanitize=fuzzer-no-link $SANITIZER_FLAGS $RELAX_FLAGS $DEBUG_FLAGS
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

for h in gltf_scene scene_cache dds_texture; do
  $CXX -std=c++17 -O1 $SANITIZER_FLAGS $RELAX_FLAGS $DEBUG_FLAGS $DEFS $INCS -I"$SRC/mayhem/harnesses" \
    -c "$SRC/mayhem/harnesses/fuzz_$h.cpp" -o "$OUT/fuzz_$h.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/fuzz_$h.o" "$OUT/lsan_off.o" \
    "$OUT/fuzz/libniagara.a" -lm -lpthread -ldl -o "$OUT/fuzz_$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/standalone_main.o" "$OUT/fuzz_$h.o" "$OUT/lsan_off.o" \
    "$OUT/fuzz/libniagara.a" -lm -lpthread -ldl -o "$OUT/fuzz_$h-standalone"
done

# 2) OBJ meshes: an AFL file-input target (loadMesh crashes on the empty file, so libFuzzer could not
#    get past its first input). The library is rebuilt with afl-clang-fast; AFL targets are their own
#    reproducers, so there is no -standalone.
build_lib_with() { local cc="$1" cxx="$2"; shift 2; CC="$cc" CXX="$cxx" build_lib "$@"; }
build_lib_with afl-clang-fast afl-clang-fast++ "$OUT/afl" -O1 $SANITIZER_FLAGS $RELAX_FLAGS $DEBUG_FLAGS
afl-clang-fast++ $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off_afl.o"
afl-clang-fast++ -std=c++17 -O1 $SANITIZER_FLAGS $RELAX_FLAGS $DEBUG_FLAGS $DEFS $INCS \
  "$SRC/mayhem/harnesses/afl_obj_mesh.cpp" "$OUT/lsan_off_afl.o" "$OUT/afl/libniagara.a" \
  -lm -lpthread -ldl -o "$OUT/afl_obj_mesh"

# 3) Known-answer self-test with the project's normal flags (no sanitizers), run by test.sh.
build_lib "$OUT/test" -O2 $COVERAGE_FLAGS
$CXX -std=c++17 -O2 $COVERAGE_FLAGS $DEFS $INCS "$SRC/mayhem/selftest.cpp" "$OUT/test/libniagara.a" \
  -lm -lpthread -ldl -o "$OUT/niagara_selftest"

ls -l "$OUT"/fuzz_gltf_scene "$OUT"/fuzz_scene_cache "$OUT"/fuzz_dds_texture "$OUT"/afl_obj_mesh "$OUT"/niagara_selftest
