#!/usr/bin/env bash
#
# mayhem/build.sh — GPaste: the daemon library (storage backends, items, clipboard
# content) built with the sanitizers + libFuzzer coverage, the harnesses linked against
# it, and upstream's GLib test suite built separately with normal flags for test.sh.
# Runs inside the commit image as `mayhem` in /mayhem. Re-runnable and offline: every
# dependency is an apt package in the image; meson reconfigures an existing build dir.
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

# Build dirs live under build/, which upstream's .gitignore already ignores (SPEC §6.2 item 16).
FUZZ_BUILD="$SRC/build/fuzz"
TEST_BUILD="$SRC/build/tests"

# Only what the libraries need: no gnome-shell (libmutter), introspection, vapi,
# systemd/completions; the install dirs that would otherwise come from pkg-config files
# the image doesn't need are given directly (nothing is installed).
COMMON_OPTS=(
  -Dgnome-shell=false -Dintrospection=false -Dvapi=false -Dsystemd=false
  -Dbash-completion=false -Dfish-completion=false -Dzsh-completion=false -Dpwquality=disabled
  -Dcontrol-center-keybindings-dir=/tmp/gpaste-kb -Ddbus-services-dir=/tmp/gpaste-ds
  -Ddbus-interfaces-dir=/tmp/gpaste-di
)

meson_setup() {
  local dir="$1"; shift
  if [ -f "$dir/build.ninja" ]; then
    meson setup --reconfigure "$dir" "$@"
  else
    meson setup "$dir" "$@"
  fi
}

# 1) Sanitized + coverage-instrumented static libraries (the fuzzed code).
FUZZ_CFLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link"
meson_setup "$FUZZ_BUILD" "${COMMON_OPTS[@]}" -Ddefault_library=static -Dbuildtype=plain \
  -Db_lundef=false -Dc_args="$FUZZ_CFLAGS" -Dc_link_args="$SANITIZER_FLAGS"
ninja -C "$FUZZ_BUILD" -j"$MAYHEM_JOBS" \
  src/libgpaste/libgpaste-daemon.a src/libgpaste/libgpaste-3.a data/gsettings/gschemas.compiled

# The compiled GSettings schema the harnesses point GSETTINGS_SCHEMA_DIR at.
SCHEMA_DIR="$SRC/mayhem/schemas"
mkdir -p "$SCHEMA_DIR"
cp -f "$FUZZ_BUILD/data/gsettings/gschemas.compiled" "$SCHEMA_DIR/"

# 2) Harnesses: libFuzzer binary + standalone reproducer each.
PKGS="gtk4 gtk4-x11 gcr-4 gio-unix-2.0 libsodium sqlite3 libsecret-1 libadwaita-1 xfixes"
read -r -a PKG_CFLAGS <<<"$(pkg-config --cflags $PKGS)"
read -r -a PKG_LIBS <<<"$(pkg-config --libs $PKGS)"
HARNESS_CFLAGS=(
  $SANITIZER_FLAGS $DEBUG_FLAGS -std=gnu17
  -I"$SRC/src/libgpaste" -I"$FUZZ_BUILD/src/libgpaste" -I"$SRC/mayhem/harnesses"
  "${PKG_CFLAGS[@]}"
  -DG_PASTE_ENABLE_ENCRYPTION -DG_PASTE_ENABLE_SQLITE -DG_PASTE_ENABLE_LIBSECRET
  -DG_PASTE_COMPILATION '-DG_LOG_DOMAIN="GPaste"' '-DGETTEXT_PACKAGE="GPaste"' '-DPACKAGE="gpaste"' '-DPACKAGE_NAME="GPaste"'
  -DGLIB_VERSION_MIN_REQUIRED=GLIB_VERSION_2_90 -DGDK_VERSION_MIN_REQUIRED=GDK_VERSION_4_24
  "-DFUZZ_SCHEMA_DIR=\"$SCHEMA_DIR\""
)
LIBS=(
  "$FUZZ_BUILD/src/libgpaste/libgpaste-daemon.a" "$FUZZ_BUILD/src/libgpaste/libgpaste-3.a"
  "${PKG_LIBS[@]}" -lm -pthread
)

$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.c" -o "$FUZZ_BUILD/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$FUZZ_BUILD/standalone_main.o"

for t in file_history sqlite_history encrypted_history clipboard_content history_load add_file; do
  extra=()
  # Upstream's test shim: crypto_pwhash at libsodium's minimum cost (see the harness).
  [ "$t" = encrypted_history ] && extra=("$SRC/tests/gpaste-test-pwhash.c")
  $CC "${HARNESS_CFLAGS[@]}" -fsanitize=fuzzer-no-link -c "$SRC/mayhem/harnesses/fuzz_$t.c" -o "$FUZZ_BUILD/fuzz_$t.o"
  objs=("$FUZZ_BUILD/fuzz_$t.o" "$FUZZ_BUILD/lsan_off.o")
  if [ ${#extra[@]} -gt 0 ]; then
    $CC "${HARNESS_CFLAGS[@]}" -c "${extra[0]}" -o "$FUZZ_BUILD/pwhash_$t.o"
    objs+=("$FUZZ_BUILD/pwhash_$t.o")
  fi
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "${objs[@]}" "${LIBS[@]}" -o "$SRC/fuzz_$t"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS "$FUZZ_BUILD/standalone_main.o" "${objs[@]}" "${LIBS[@]}" \
    -o "$SRC/fuzz_$t-standalone"
done

# 3) Upstream's test suite, normal flags, shared libraries (the configuration its
#    history suites need), run whole by mayhem/test.sh.
(
  unset CFLAGS LDFLAGS
  meson_setup "$TEST_BUILD" "${COMMON_OPTS[@]}" -Dbuildtype=debugoptimized \
    -Dc_args="$COVERAGE_FLAGS" -Dc_link_args="$COVERAGE_FLAGS"
  # Everything: every test target meson registers, and what they depend on.
  ninja -C "$TEST_BUILD" -j"$MAYHEM_JOBS"
)
