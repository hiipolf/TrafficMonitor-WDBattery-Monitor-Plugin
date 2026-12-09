#!/usr/bin/env bash
# run-upstream-tests.sh
#
# Runs the upstream test suite of Wireless-Device-Battery-Monitor (the tests/*
# tree driven by the root Makefile targets "test", "test-update-core",
# "test-update-win" and "test-update-signature") WITHOUT GNU make, using a
# MinGW-w64 g++ toolchain.
#
# Why this exists: the plugin fork keeps the upstream tree byte-identical, and
# the upstream regression guarantee is "all upstream tests still pass".  The
# upstream suite is only wired into GNU make, which is not part of the plugin
# build, so this script parses the Makefile recipes and replays them one test
# at a time with the same compiler and flags.
#
# Usage:
# It runs the tests the upstream Makefile wires plus the upstream tests the
# Makefile leaves unwired (see upstream-extra-tests.tsv).
#
#   ./run-upstream-tests.sh                  run every test
#   ./run-upstream-tests.sh <pattern> ...    only the tests whose name matches
#   ./run-upstream-tests.sh --list           print the test names and exit
#
# Every test is compiled into build/ and executed.  A failing test does not
# stop the run: the script prints one PASS / RUN_FAIL / COMPILE_FAIL / SKIP
# line per test plus a final tally, and exits non-zero when at least one
# selected test failed to build or failed at run time.
#
# All paths are relative to the repository root (the directory that holds the
# Makefile and the tests/ directory), so the script works from any clone.

set -u

# ---------------------------------------------------------------- repository root
find_root() {
    local d
    d="$(cd "$(dirname "$0")" && pwd)"
    while [ -n "$d" ] && [ "$d" != "/" ] && [ "$d" != "." ]; do
        if [ -f "$d/Makefile" ] && [ -d "$d/tests" ]; then
            printf '%s\n' "$d"
            return 0
        fi
        d="$(dirname "$d")"
    done
    return 1
}

ROOT="$(find_root)" || {
    echo "run-upstream-tests.sh: cannot locate the repository root (a directory holding Makefile and tests/)" >&2
    exit 2
}
cd "$ROOT" || exit 2

# The upstream update tests write into the temporary directory. Where that directory is
# not writable (sandboxes, locked-down profiles), the test fails for that reason alone,
# so the suite gets a temporary directory of its own.
mkdir -p build/tmp
TMP_NATIVE="$(cygpath -w "$ROOT/build/tmp" 2>/dev/null || printf '%s' "$ROOT/build/tmp")"

# ---------------------------------------------------------------- toolchain
CXX="${CXX:-g++}"
WINDRES="${WINDRES:-windres}"
CXXFLAGS="${CXXFLAGS:--std=c++17 -Os -Wall -Wno-missing-field-initializers -ffunction-sections -fdata-sections -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00}"
LDFLAGS="${LDFLAGS:--municode -mwindows -static -s -Wl,--gc-sections}"
LIBS="${LIBS:--lhid -lsetupapi -lcfgmgr32 -lole32 -loleaut32 -lcomctl32 -lgdi32 -lruntimeobject -lws2_32 -lwinhttp -lbcrypt -lversion -lbluetoothapis -ld3d11 -ldxgi -ld2d1 -ldcomp -ldwmapi}"

MAKEFILE="Makefile"
LOG_DIR="build/test-logs"
RESULTS="build/test-results.tsv"

# ---------------------------------------------------------------- Makefile parsing
# Prints the recipe of one target: the tab-indented command lines, with the
# leading tab removed and backslash continuations joined.
make_recipe() {
    awk -v want="$1" '
        { s = $0; sub(/\r$/, "", s) }
        /^[ \t]/ {
            if (cur != want) next
            body = s
            sub(/^[ \t]+/, "", body)
            if (n > 0 && cont) { buf[n] = buf[n] " " body }
            else { n++; buf[n] = body }
            cont = (body ~ /\\$/)
            if (cont) { sub(/\\$/, "", buf[n]); buf[n] = buf[n] " " }
            next
        }
        {
            if (cur == want) { for (i = 1; i <= n; i++) print buf[i] }
            n = 0
            cont = 0
            cur = ""
            if (s !~ /^#/ && s ~ /:/) {
                cur = s
                sub(/:.*$/, "", cur)
                gsub(/[ \t]/, "", cur)
            }
        }
        END { if (cur == want) { for (i = 1; i <= n; i++) print buf[i] } }
    ' "$MAKEFILE"
}

# Expands the make variables used by the recipes.
expand() {
    local s="$1"
    s="${s//'\$(CXX)'/$CXX}"
    s="${s//'\$(CXXFLAGS)'/$CXXFLAGS}"
    s="${s//'\$(LDFLAGS)'/$LDFLAGS}"
    s="${s//'\$(LIBS)'/$LIBS}"
    s="${s//'\$(WINDRES)'/$WINDRES}"
    s="${s//'\$(VERSION)'/0.0.0}"
    s="${s//'\$(CHANNEL)'/dev}"
    printf '%s' "$s"
}

# ---------------------------------------------------------------- prerequisites
ensure_version_h() {
    [ -f build/version.h ] && return 0
    mkdir -p build
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File scripts/generate-version.ps1 -Version "0.0.0" -Channel "dev" \
        >"$LOG_DIR/version_h.log" 2>&1 || return 1
    [ -f build/version.h ]
}

ensure_languages_txt() {
    [ -f build/languages.txt ] && return 0
    mkdir -p build
    : > build/languages.txt
    for f in lang/*.txt; do
        printf '@file %s\n' "$(basename "$f" .txt)" >> build/languages.txt
        cat "$f" >> build/languages.txt
        printf '\n' >> build/languages.txt
    done
    [ -f build/languages.txt ]
}

ensure_app_res_o() {
    [ -f build/app_res.o ] && return 0
    mkdir -p build
    ensure_version_h || return 1
    ensure_languages_txt || return 1
    "$WINDRES" -i res/app.rc -o build/app_res.o --include-dir res --include-dir build \
        >"$LOG_DIR/app_res.log" 2>&1 || return 1
    [ -f build/app_res.o ]
}

# ---------------------------------------------------------------- test table
# One line per test: name, target, compile command, run command.
collect_tests() {
    local target line compile name
    for target in test test-update-core test-update-win test-update-signature; do
        compile=""
        while IFS= read -r line; do
            [ -z "$line" ] && continue
            line="$(expand "$line")"
            case "$line" in
                '@mkdir'*) continue ;;
                "./build/"*)
                    if [ -z "$compile" ]; then
                        echo "run-upstream-tests.sh: run line without a compile line in target '$target'" >&2
                        return 1
                    fi
                    name="$(printf '%s\n' "$compile" | sed -n 's/.*-o \(build\/[^ ]*\.exe\).*/\1/p')"
                    name="$(basename "$name" .exe)"
                    if [ -z "$name" ]; then
                        echo "run-upstream-tests.sh: could not read the test name in target '$target'" >&2
                        return 1
                    fi
                    printf '%s\t%s\t%s\t%s\n' "$name" "$target" "$compile" "$line"
                    compile=""
                    ;;
                "$CXX "*|"$CXX") compile="$line" ;;
            esac
        done <<< "$(make_recipe "$target")"
        if [ -n "$compile" ]; then
            echo "run-upstream-tests.sh: compile line without a run line in target '$target'" >&2
            return 1
        fi
    done
}

# The upstream Makefile wires 87 of the 111 upstream test files. The rest are
# unwired upstream (three of them no longer compile against the current upstream
# code, one is Linux-only). They are still upstream tests, so the fork runs them
# too: the source set of each one is listed in upstream-extra-tests.tsv.
collect_extra_tests() {
    local list="upstream-extra-tests.tsv"
    [ -f "$list" ] || return 0
    local name sources
    while IFS=$'\t' read -r name sources; do
        [ -z "$name" ] && continue
        case "$name" in '#'*) continue ;; esac
        local compile="$CXX $CXXFLAGS tests/$name.cpp"
        [ -n "$sources" ] && compile="$compile $sources"
        compile="$compile -o build/$name.exe"
        printf '%s\t%s\t%s\t%s\n' "$name" "extra" "$compile" "./build/$name.exe"
    done < "$list"
}

# ---------------------------------------------------------------- argument handling
LIST_ONLY=0
FILTER=()
for arg in "$@"; do
    case "$arg" in
        --list) LIST_ONLY=1 ;;
        -h|--help) sed -n '2,30p' "$0"; exit 0 ;;
        *) FILTER+=("$arg") ;;
    esac
done

selected() {
    local name="$1" pat
    [ "${#FILTER[@]}" -eq 0 ] && return 0
    for pat in "${FILTER[@]}"; do
        case "$name" in
            *"$pat"*) return 0 ;;
        esac
    done
    return 1
}

mkdir -p build "$LOG_DIR"

TABLE="build/test-table.tsv"
collect_tests > "$TABLE" || exit 2
collect_extra_tests >> "$TABLE"

if [ "$LIST_ONLY" -eq 1 ]; then
    cut -f1 "$TABLE"
    exit 0
fi

echo "=============================================================="
echo " upstream test suite - repository root: $ROOT"
echo " CXX        : $CXX"
echo " WINDRES    : $WINDRES"
echo " CXXFLAGS   : $CXXFLAGS"
echo " LDFLAGS    : $LDFLAGS"
echo " LIBS       : $LIBS"
echo "=============================================================="
echo

total=0; passed=0; run_fail=0; compile_fail=0; skipped=0
: >"$RESULTS"
printf 'test\tstatus\treason\n' >>"$RESULTS"

exec 3< "$TABLE"
while IFS=$'\t' read -u 3 -r name target compile run || [ -n "$name" ]; do
    [ -z "$name" ] && continue
    total=$((total + 1))
    if ! selected "$name"; then
        skipped=$((skipped + 1))
        printf 'SKIP    %-46s (not selected)\n' "$name"
        printf '%s\tSKIP\tnot selected\n' "$name" >>"$RESULTS"
        continue
    fi

    case "$compile" in
        *"build/app_res.o"*) ensure_app_res_o || echo "run-upstream-tests.sh: build/app_res.o could not be produced" >&2 ;;
    esac
    case "$compile" in
        *"build/version.h"*) ensure_version_h || echo "run-upstream-tests.sh: build/version.h could not be produced" >&2 ;;
    esac

    log="$LOG_DIR/$name.log"
    if ! eval "$compile" >"$log" 2>&1 </dev/null; then
        reason="$(grep -m1 -E 'error:|fatal error:|undefined reference|cannot find|ld:|collect2:' "$log" | head -1)"
        [ -z "$reason" ] && reason="$(head -1 "$log")"
        compile_fail=$((compile_fail + 1))
        printf 'COMPILE_FAIL %-40s %s\n' "$name" "$reason"
        printf '%s\tCOMPILE_FAIL\t%s\n' "$name" "$reason" >>"$RESULTS"
        continue
    fi

    if ( export TEMP="$TMP_NATIVE"; export TMP="$TMP_NATIVE"; eval "$run" ) >"$log" 2>&1 </dev/null; then
        passed=$((passed + 1))
        printf 'PASS    %-46s\n' "$name"
        printf '%s\tPASS\t\n' "$name" >>"$RESULTS"
    else
        rc=$?
        reason="$(tail -3 "$log" | tr '\n' ' ' | sed 's/  */ /g')"
        [ -z "$reason" ] && reason="exit code $rc"
        run_fail=$((run_fail + 1))
        printf 'RUN_FAIL %-40s exit=%s %s\n' "$name" "$rc" "$reason"
        printf '%s\tRUN_FAIL\t%s\n' "$name" "$reason" >>"$RESULTS"
    fi
done < "$TABLE"

echo
echo "=============================================================="
echo " total   : $total"
echo " passed  : $passed"
echo " failed  : $((run_fail + compile_fail))  (run: $run_fail, compile: $compile_fail)"
echo " skipped : $skipped"
echo " results : $RESULTS"
echo " logs    : $LOG_DIR"
echo "=============================================================="

[ "$((run_fail + compile_fail))" -eq 0 ]
