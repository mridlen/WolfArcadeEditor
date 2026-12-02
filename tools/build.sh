#!/bin/sh
#
# WolfArcade Editor -- one-command build for Unix-like systems.
#
# Detects the OS, the distribution family and the CPU, checks that everything
# needed to compile is present (CMake, a C++20 compiler, Qt 6), configures
# CMake, builds, and then tells you whether it can find the Wolfenstein 3D
# data the editor draws its textures from.  If something is missing it says
# which package to install and stops, rather than failing halfway through a
# compile with a header error.
#
#   ./tools/build.sh                 detect, check, build
#   ./tools/build.sh --deps          only say what is needed and how to get it
#   ./tools/build.sh --install-deps  run the install command (asks for sudo)
#   ./tools/build.sh --reconfigure   throw away the CMake cache and configure again
#   ./tools/build.sh --clean         clean first
#   ./tools/build.sh --debug         debug build, into build/<os>-debug
#   ./tools/build.sh --jobs N        parallel compile jobs (default: what memory allows)
#   ./tools/build.sh --test          after building, run the test suites
#   ./tools/build.sh --run [ARGS]    after building, start the editor; anything
#                                    after --run is passed to it (a map file ...)
#
# Each Qt source file takes around half a gigabyte or more to compile, so the
# default job count is the smaller of the CPU count and one job per GB of
# available memory.  Running every core at once on a machine with little free
# memory can make the whole system unresponsive.
#
# The editor lands in build/<os>-release/ (or -debug).  Each platform gets its
# own build directory, so a tree shared between machines through a synced
# folder never mixes Linux and Windows objects.
#
# Written for /bin/sh: it has to run on a machine that may not have bash.
# tools/build.ps1 (via build.bat) is the Windows equivalent.

set -eu

# --------------------------------------------------------------------------
# Where we are.  The script may be invoked from anywhere.
# --------------------------------------------------------------------------
script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
top_dir=$(CDPATH= cd -- "$script_dir/.." && pwd)

[ -f "$top_dir/CMakeLists.txt" ] && [ -f "$top_dir/src/ui/MainWindow.cpp" ] || {
    echo "error: $top_dir does not look like a WolfArcade Editor checkout" >&2
    echo "       (no CMakeLists.txt / src/ui/MainWindow.cpp).  Run tools/build.sh" >&2
    echo "       from inside the source tree." >&2
    exit 1
}

# --------------------------------------------------------------------------
# Options
# --------------------------------------------------------------------------
do_deps_only=0
do_install_deps=0
do_reconfigure=0
do_clean=0
do_debug=0
do_test=0
do_run=0
jobs=""

while [ $# -gt 0 ]; do
    case "$1" in
      --deps)          do_deps_only=1 ;;
      --install-deps)  do_install_deps=1 ;;
      --reconfigure)   do_reconfigure=1 ;;
      --clean)         do_clean=1 ;;
      --debug)         do_debug=1 ;;
      --test)          do_test=1 ;;
      --jobs)          shift; jobs="${1:-}" ;;
      --jobs=*)        jobs="${1#--jobs=}" ;;
      # Everything after --run belongs to the editor, not to this script.
      --run)           do_run=1; shift; break ;;
      # Print the comment block at the top of this file, stopping at the first
      # line that is not a comment, so the help never goes stale.
      -h|--help)       awk 'NR>1 { if (!/^#/) exit; sub(/^# ?/, ""); print }' "$0"; exit 0 ;;
      *) echo "error: unknown option '$1' (try --help)" >&2; exit 1 ;;
    esac
    shift
done

case "$jobs" in
  ''|*[!0-9]*) [ -z "$jobs" ] || { echo "error: --jobs needs a number, got '$jobs'" >&2; exit 1; } ;;
esac
[ "$jobs" != 0 ] || { echo "error: --jobs needs a number above 0" >&2; exit 1; }

say()  { printf '%s\n' "$*"; }
step() { printf '\n== %s\n' "$*"; }
warn() { printf 'warning: %s\n' "$*" >&2; }
die()  { printf 'error: %s\n' "$*" >&2; exit 1; }
have_cmd() { command -v "$1" >/dev/null 2>&1; }

# The executable is named in CMakeLists.txt (qt_add_executable).  Read it
# rather than hardcode it, so renaming the target does not break this.
binary_name=$(sed -n 's/^[[:space:]]*qt_add_executable(\([A-Za-z0-9_-]*\).*/\1/p' "$top_dir/CMakeLists.txt" | head -n 1)
[ -n "$binary_name" ] || binary_name=wolfarcade-editor

# --------------------------------------------------------------------------
# Detect the machine
# --------------------------------------------------------------------------
step "Detecting this machine"

uname_s=$(uname -s)
uname_m=$(uname -m)

os_family=""       # linux | macos | freebsd
distro_family=""   # debian | fedora | arch | suse | unknown  (linux only)
distro_pretty=""

case "$uname_s" in
  Linux)   os_family=linux ;;
  Darwin)  os_family=macos ;;
  FreeBSD) os_family=freebsd ;;
  MINGW*|MSYS*|CYGWIN*)
      die "this is an MSYS2/Cygwin shell on Windows.
       Use build.bat (or tools/build.ps1) from Windows instead -- it finds
       MSYS2 itself, checks the right toolchain and copies the Qt DLLs." ;;
  *) die "unsupported system '$uname_s'.  This script covers Linux, macOS and
       FreeBSD.  Elsewhere, configure by hand:
           cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j2" ;;
esac

if [ "$os_family" = linux ]; then
    if [ -r /etc/os-release ]; then
        # shellcheck disable=SC1091
        . /etc/os-release
        distro_pretty="${PRETTY_NAME:-${NAME:-Linux}}"
        # ID_LIKE is what makes derivatives work: Mint says debian, Manjaro
        # says arch, Rocky says rhel/fedora.  Check ID first, then ID_LIKE.
        for id in ${ID:-} ${ID_LIKE:-}; do
            case "$id" in
              debian|ubuntu|raspbian)       distro_family=debian; break ;;
              fedora|rhel|centos)           distro_family=fedora; break ;;
              arch|archlinux)               distro_family=arch;   break ;;
              opensuse*|suse|sles)          distro_family=suse;   break ;;
            esac
        done
        [ -n "$distro_family" ] || distro_family=unknown
    else
        distro_pretty="Linux (no /etc/os-release)"
        distro_family=unknown
    fi
fi

# CPU count and the memory free to compile with.  The editor is a desktop
# tool that is copied between machines, so unlike the game it is built
# without -march=native.
cpus=$( (nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2) )
mem_mb=""
if [ -r /proc/meminfo ]; then
    mem_mb=$(awk '/^MemAvailable:/ { print int($2 / 1024); exit }' /proc/meminfo)
elif [ "$os_family" = macos ]; then
    # No "available" figure on macOS; count half the RAM as usable.
    mem_mb=$(( $(sysctl -n hw.memsize 2>/dev/null || echo 0) / 1048576 / 2 ))
elif [ "$os_family" = freebsd ]; then
    pagesize=$(sysctl -n hw.pagesize 2>/dev/null || echo 4096)
    free_pages=$(( $(sysctl -n vm.stats.vm.v_free_count 2>/dev/null || echo 0) + $(sysctl -n vm.stats.vm.v_inactive_count 2>/dev/null || echo 0) ))
    mem_mb=$(( free_pages * pagesize / 1048576 ))
fi

say "  system      : ${distro_pretty:-$uname_s}"
say "  cpu         : $uname_m, $cpus cores"
if [ -n "$mem_mb" ] && [ "$mem_mb" -gt 0 ]; then
    say "  memory free : $mem_mb MB"
else
    mem_mb=""
    say "  memory free : unknown"
fi

# --------------------------------------------------------------------------
# What the build needs, and how to ask for it
# --------------------------------------------------------------------------
#
# Required: CMake 3.21+, a C++20 compiler, ninja or make, and Qt 6.2+ with the
# Widgets module.  Recommended: the Qt Test module, for the UI tests (without
# it only the format tests are built).
#
# Everything is *probed* -- the compiler by compiling and linking, Qt by
# asking CMake to find it exactly as the real build will -- rather than looked
# up in the package database.  Package names drift between distributions and
# releases; the lists below are hints printed on a miss.

pkg_refresh=""
qt_prefix=""
case "$distro_family" in
  debian) pkg_refresh="sudo apt-get update"
          pkg_install="sudo apt-get install -y"
          pkg_list="build-essential cmake ninja-build qt6-base-dev libgl-dev" ;;
  fedora) pkg_install="sudo dnf install -y"
          pkg_list="gcc-c++ make cmake ninja-build qt6-qtbase-devel" ;;
  arch)   pkg_install="sudo pacman -S --needed"
          pkg_list="base-devel cmake ninja qt6-base" ;;
  suse)   pkg_install="sudo zypper install -y"
          pkg_list="gcc-c++ make cmake ninja qt6-base-devel qt6-widgets-devel qt6-test-devel" ;;
  *)      pkg_install=""
          pkg_list="" ;;
esac
if [ "$os_family" = macos ]; then
    pkg_install="brew install"
    pkg_list="cmake ninja qt"
    # Homebrew's Qt is keg-only: CMake does not find it without a hint.
    if have_cmd brew; then
        qt_prefix=$(brew --prefix qt 2>/dev/null || true)
        [ -d "$qt_prefix" ] || qt_prefix=""
    fi
elif [ "$os_family" = freebsd ]; then
    pkg_install="sudo pkg install -y"
    pkg_list="cmake ninja qt6-base"
fi

# --------------------------------------------------------------------------
# Probe
# --------------------------------------------------------------------------
step "Checking what is installed"

CXX="${CXX:-c++}"; have_cmd "$CXX" || CXX=g++
missing=""
soft_missing=""
need()      { missing="$missing $1"; }
need_soft() { soft_missing="$soft_missing $1"; }

probe_tmp=$(mktemp -d 2>/dev/null || { mkdir -p "/tmp/waebuild.$$" && echo "/tmp/waebuild.$$"; })
trap 'rm -rf "$probe_tmp"' EXIT INT TERM

# -- tools --
cmake_ok=0
if have_cmd cmake; then
    cmake_ver=$(cmake --version 2>/dev/null | sed -n 's/^cmake version \([0-9][0-9.]*\).*/\1/p')
    cmake_major=$(printf '%s' "$cmake_ver" | cut -d. -f1)
    cmake_minor=$(printf '%s' "$cmake_ver" | cut -d. -f2)
    if [ "${cmake_major:-0}" -gt 3 ] || { [ "${cmake_major:-0}" -eq 3 ] && [ "${cmake_minor:-0}" -ge 21 ]; }; then
        say "  ok   : cmake $cmake_ver"
        cmake_ok=1
    else
        say "  MISS : cmake ${cmake_ver:-(version unknown)} -- 3.21 or newer is required"
        need "cmake>=3.21"
    fi
else
    say "  MISS : cmake"; need "cmake"
fi

generator=""
if have_cmd ninja; then
    generator="Ninja"; say "  ok   : ninja"
elif have_cmd ninja-build; then
    generator="Ninja"; say "  ok   : ninja (as ninja-build)"
elif have_cmd make || have_cmd gmake; then
    generator="Unix Makefiles"; say "  ok   : make (ninja not found -- fine, just slower to start)"
else
    say "  MISS : ninja or make"; need "ninja"
fi

# C++20: GCC 10+, Clang 10+.  An older compiler is the usual trap on an LTS
# release, and its error ("unrecognized command-line option -std=c++20") is
# easy to misread, so the probe uses the features the editor relies on.
have_cxx=0
cat > "$probe_tmp/probe.cpp" <<'EOF'
#include <concepts>
#include <cstdio>
#include <span>
template <std::integral T> T twice(T v) { return v * 2; }
int main() { int a[2] = {1, 2}; std::span<int> s(a); std::printf("%d", twice(int(s.size()))); return 0; }
EOF
if have_cmd "$CXX" && "$CXX" -std=c++20 "$probe_tmp/probe.cpp" -o "$probe_tmp/probe" >"$probe_tmp/err" 2>&1; then
    say "  ok   : C++20 compiler ($CXX)"
    have_cxx=1
elif have_cmd "$CXX"; then
    say "  MISS : C++20 compiler ($CXX is too old, or incomplete -- GCC 10 / Clang 10 or newer needed)"
    need "C++20 compiler"
else
    say "  MISS : C++ compiler"
    need "C++ compiler"
fi

# Qt: ask CMake, which is what will have to find it for real.  This also
# catches a Qt that is installed but missing a piece CMake needs (OpenGL
# headers on Debian, for instance), which a package query would not.
if [ "$cmake_ok" = 1 ] && [ "$have_cxx" = 1 ] && [ -n "$generator" ]; then
    mkdir -p "$probe_tmp/qt"
    cat > "$probe_tmp/qt/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.21)
project(qtprobe CXX)
find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets)
message(STATUS "QTPROBE version ${Qt6_VERSION}")
find_package(Qt6 COMPONENTS Test QUIET)
if(Qt6Test_FOUND)
    message(STATUS "QTPROBE test yes")
endif()
EOF
    qt_hint=""
    [ -z "$qt_prefix" ] || qt_hint="-DCMAKE_PREFIX_PATH=$qt_prefix"
    # shellcheck disable=SC2086
    if CXX="$CXX" cmake -S "$probe_tmp/qt" -B "$probe_tmp/qt/b" -G "$generator" $qt_hint >"$probe_tmp/qt.log" 2>&1; then
        qt_ver=$(sed -n 's/^-- QTPROBE version //p' "$probe_tmp/qt.log" | head -n 1)
        say "  ok   : Qt ${qt_ver:-6} Widgets"
        if grep -q '^-- QTPROBE test yes' "$probe_tmp/qt.log"; then
            say "  ok   : Qt Test (UI tests will be built)"
        else
            say "  MISS : Qt Test (recommended; without it only the format tests are built)"
            need_soft "Qt6 Test"
        fi
    else
        say "  MISS : Qt 6.2+ Widgets"
        # The last few lines usually name the missing package or file.
        grep -iE 'could not find|not found|qt6.*config|error' "$probe_tmp/qt.log" | head -n 4 | sed 's/^/         /'
        need "Qt6"
    fi
else
    say "         (Qt cannot be checked until CMake and a C++20 compiler are installed)"
    need "Qt6"
fi

print_install_hint() {
    if [ -n "$pkg_list" ]; then
        say "Install with:"
        [ -z "$pkg_refresh" ] || say "    $pkg_refresh"
        say "    $pkg_install $pkg_list"
    else
        say "This script does not know the package names for this system.  You need:"
        say "CMake 3.21+, a C++20 compiler (GCC 10+ or Clang 10+), ninja or make, and"
        say "the *development* packages for Qt 6.2+ (Widgets, and ideally Test)."
    fi
}

run_install() {
    step "Installing dependencies"
    if [ -n "$pkg_refresh" ]; then
        say "  refreshing the package index"
        # A stale apt index asks the mirror for superseded .debs and 404s.
        # shellcheck disable=SC2086
        $pkg_refresh || warn "could not refresh the package index; the install may 404"
    fi
    # shellcheck disable=SC2086
    $pkg_install $pkg_list || die "the install command failed (see above)."
    say ""
    say "Dependencies installed.  Run the script again to build."
    exit 0
}

if [ -n "$missing" ]; then
    say ""
    say "Missing:$missing"
    [ -z "$soft_missing" ] || say "Recommended, also missing:$soft_missing"
    say ""
    print_install_hint
    say ""
    if [ "$do_install_deps" = 1 ] && [ -n "$pkg_list" ]; then
        run_install
    fi
    say "Re-run with --install-deps to install them, then build."
    exit 1
fi

if [ -n "$soft_missing" ]; then
    say ""
    say "  Recommended but missing:$soft_missing.  The editor builds without it."
    if [ "$do_install_deps" = 1 ] && [ -n "$pkg_list" ]; then
        run_install
    fi
fi

if [ "$do_deps_only" = 1 ]; then
    say ""
    say "All required dependencies present."
    [ -z "$soft_missing" ] || { say ""; print_install_hint; }
    exit 0
fi
[ "$do_install_deps" = 0 ] || say "  nothing to install."

# --------------------------------------------------------------------------
# Configure
# --------------------------------------------------------------------------
step "Configuring"

build_type=RelWithDebInfo      # -O2 -g: a crash report then has file and line.
config_name=release
if [ "$do_debug" = 1 ]; then
    build_type=Debug
    config_name=debug
fi
build_dir="$top_dir/build/$os_family-$config_name"
cache="$build_dir/CMakeCache.txt"

cache_get() { sed -n "s/^$1:[A-Z]*=//p" "$cache" 2>/dev/null | head -n 1; }

# A cache is only reusable if it was made for *this* source tree.  CMake
# records absolute paths, so a tree that was moved, or a build directory that
# arrived from another machine through a synced folder, refuses to configure
# with an error that names neither cause.
if [ -f "$cache" ] && [ "$do_reconfigure" = 0 ]; then
    cached_home=$(cache_get CMAKE_HOME_DIRECTORY)
    if [ -n "$cached_home" ] && [ "$cached_home" != "$top_dir" ]; then
        say "  the CMake cache was made for $cached_home,"
        say "  not this tree -- it was moved or synced here.  Reconfiguring."
        do_reconfigure=1
    fi
    cached_gen=$(cache_get CMAKE_GENERATOR)
    [ -z "$cached_gen" ] || generator="$cached_gen"
fi

if [ "$do_reconfigure" = 1 ] && [ -d "$build_dir" ]; then
    say "  discarding the old CMake cache"
    rm -rf "$build_dir/CMakeCache.txt" "$build_dir/CMakeFiles"
    do_clean=0     # a fresh configure rebuilds everything anyway
fi

mkdir -p "$build_dir"
if [ -f "$cache" ]; then
    # Never re-pass flags into an existing cache: someone may have tuned it
    # with ccmake.  --reconfigure is the way to start over.
    say "  using the existing cache in build/$os_family-$config_name"
    say "  (pass --reconfigure to start over)"
    cmake_args=""
else
    say "  build dir   : build/$os_family-$config_name"
    say "  generator   : $generator"
    say "  build type  : $build_type"
    cmake_args="new"
fi

# ("$@" still holds the arguments for --run, so no `set --` here.)
run_cmake_configure() {
    if [ -n "$cmake_args" ]; then
        if [ -n "$qt_prefix" ]; then
            cmake -S "$top_dir" -B "$build_dir" -G "$generator" \
                  -DCMAKE_BUILD_TYPE="$build_type" -DCMAKE_PREFIX_PATH="$qt_prefix"
        else
            cmake -S "$top_dir" -B "$build_dir" -G "$generator" \
                  -DCMAKE_BUILD_TYPE="$build_type"
        fi
    else
        cmake -S "$top_dir" -B "$build_dir"
    fi
}
if ! run_cmake_configure >"$build_dir/configure.log" 2>&1; then
    cat "$build_dir/configure.log"
    say ""
    die "CMake could not configure the build -- its output is above (and in
       build/$os_family-$config_name/configure.log).  If it names a missing
       package, run this script with --deps.  If it complains about the cache
       or the generator, run it with --reconfigure."
fi

# --------------------------------------------------------------------------
# Build
# --------------------------------------------------------------------------
jobs_note=""
if [ -z "$jobs" ]; then
    jobs=$cpus
    if [ -n "$mem_mb" ]; then
        by_mem=$(( mem_mb / 1024 ))
        [ "$by_mem" -ge 1 ] || by_mem=1
        if [ "$by_mem" -lt "$jobs" ]; then
            jobs=$by_mem
            jobs_note=" -- limited by free memory; close other programs or pass --jobs to change"
        fi
    fi
fi

if [ "$jobs" = 1 ]; then jobs_word=job; else jobs_word=jobs; fi
step "Building ($jobs $jobs_word$jobs_note)"
if [ "$do_clean" = 1 ]; then
    say "  cleaning"
    cmake --build "$build_dir" --target clean >/dev/null 2>&1 || true
fi
if ! cmake --build "$build_dir" --parallel "$jobs"; then
    say ""
    die "the build failed.  The compiler output above says why.
       If it mentions a missing header, run:  tools/build.sh --deps
       If the compiler was killed (signal 9, 'Killed'), memory ran out:
                                              tools/build.sh --jobs 1
       If the error makes no sense, try:      tools/build.sh --reconfigure --clean"
fi

if [ "$os_family" = macos ]; then
    binary="$build_dir/$binary_name.app/Contents/MacOS/$binary_name"
else
    binary="$build_dir/$binary_name"
fi
[ -x "$binary" ] || die "the build reported success but $binary is missing."

# --------------------------------------------------------------------------
# Tests
# --------------------------------------------------------------------------
if [ "$do_test" = 1 ]; then
    step "Testing"
    # Offscreen, so the UI tests never open a window on the desktop.
    if ! (cd "$build_dir" && QT_QPA_PLATFORM=offscreen ctest --output-on-failure --timeout 120); then
        die "tests failed (output above)."
    fi
fi

# --------------------------------------------------------------------------
# Game data
#
# The editor works without game data, but draws coloured squares instead of
# textures and sprites until it has a VSWAP file.  Look where the editor
# itself looks (candidateDataDirs in src/ui/Dialogs.cpp), and for a built
# WolfArcade next to this checkout for Map > Test Map.
# --------------------------------------------------------------------------
step "Looking for game data"

xdg_data="${XDG_DATA_HOME:-$HOME/.local/share}"
if [ "$os_family" = macos ]; then
    data_dirs="$HOME/Library/Application Support/wolfarcade/wolf3d_files"
else
    data_dirs="$xdg_data/wolfarcade/wolf3d_files|$HOME/.local/share/ecwolf|$HOME/.config/ecwolf|$HOME/.wine/drive_c/GOG Games/Wolfenstein 3D"
fi

found_any=0
old_ifs=$IFS; IFS='|'
for d in $data_dirs; do
    IFS=$old_ifs
    if [ -d "$d" ]; then
        for f in "$d"/*; do
            [ -f "$f" ] || continue
            case "$(basename "$f" | tr '[:upper:]' '[:lower:]')" in
              vswap.wl6|vswap.wl1|vswap.sod|vswap.sdm)
                  say "  found $(basename "$f") in $d"
                  found_any=1 ;;
            esac
        done
    fi
    IFS='|'
done
IFS=$old_ifs

if [ "$found_any" = 0 ]; then
    say "  no VSWAP file found in the usual places."
    say ""
    say "  The editor runs without one, but shows coloured squares instead of"
    say "  textures.  Point Edit > Settings > VSWAP file at your VSWAP.WL6 (or"
    say "  .SOD / .WL1).  Game data is not included with the editor."
fi

game_bin=""
for g in "$top_dir/../WolfArcade/build/$os_family-release/wolfarcade" \
         "$top_dir/../WolfArcade/build/wolfarcade"; do
    if [ -x "$g" ]; then game_bin=$(CDPATH= cd -- "$(dirname -- "$g")" && pwd)/wolfarcade; break; fi
done
if [ -n "$game_bin" ]; then
    say "  WolfArcade for Map > Test Map: $game_bin"
elif have_cmd wolfarcade; then
    say "  WolfArcade for Map > Test Map: $(command -v wolfarcade)"
else
    say "  WolfArcade not found beside this checkout.  To use Map > Test Map,"
    say "  build it (WolfArcade/tools/build.sh) or set Edit > Settings > Game executable."
fi

# --------------------------------------------------------------------------
# Done
# --------------------------------------------------------------------------
step "Done"
say "  built: $binary"
say ""
say "  Run it:"
say ""
if [ "$os_family" = macos ]; then
    say "      open \"$build_dir/$binary_name.app\""
else
    say "      \"$binary\" [map.wad]"
fi
say ""
say "  Useful options: --help, --check FILE.wad:MAP01 (validate a map and exit)."
[ "$do_test" = 1 ] || say "  Run the tests with:  tools/build.sh --test"

if [ "$do_run" = 1 ]; then
    step "Running"
    rm -rf "$probe_tmp"     # exec skips the EXIT trap
    exec "$binary" "$@"
fi
