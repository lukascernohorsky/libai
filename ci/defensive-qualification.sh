#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Explicit qualification of ordinary existing local test fixtures.
set -eu
[ "$#" = 1 ] || { echo 'Usage: sh ci/defensive-qualification.sh NEW_ABSOLUTE_OUTPUT_DIR' >&2; exit 2; }
out=$1
case "$out" in /*) ;; *) echo 'Use an absolute output directory' >&2; exit 2;; esac
case "$out" in *[!A-Za-z0-9_./-]*) echo 'Use a simple output path' >&2; exit 2;; esac
mkdir "$out"
cd "$(dirname "$0")/.."
export LC_ALL=C TCLSH=tclsh
ulimit -c 0
unset http_proxy https_proxy all_proxy HTTP_PROXY HTTPS_PROXY ALL_PROXY
export NO_PROXY=127.0.0.1,localhost no_proxy=127.0.0.1,localhost
run_logged() {
    log=$1; shift
    if "$@" >"$log" 2>&1; then cat "$log"; else rc=$?; cat "$log"; exit "$rc"; fi
}
export CPPFLAGS=''
export CC=gcc
export CFLAGS='-O2 -g -Wall -Wextra -Wpedantic -Werror -fstack-protector-strong -D_FORTIFY_SOURCE=2 -Wformat=2 -Werror=format-security -fstack-usage'
export LDFLAGS='-Wl,-z,relro,-z,now,-z,noexecstack'
run_logged "$out/gcc-hardened-build.log" make "BUILD_DIR=$out/gcc-hardened" all
: >"$out/stack-usage.tsv"
for src in src/*.c; do
    name=${src##*/}
    report="$out/gcc-hardened/${name%.c}.su"
    test -s "$report" || { echo "Missing production stack report: $name" >&2; exit 1; }
    cat "$report" >>"$out/stack-usage.tsv"
done
awk -F '\t' -v limit=16384 '
BEGIN { bad=0; count=0 }
{ count++; if(NF!=3 || $2 !~ /^[0-9]+$/ || ($3!="static" && $3!="dynamic,bounded") || $2>limit) {print "REVIEW: " $0; bad=1} }
END { print "Production frames=" count ", per-frame budget=" limit; if(!count || bad) exit 1 }
' "$out/stack-usage.tsv" >"$out/stack-gate.log" || { cat "$out/stack-gate.log"; exit 1; }
cat "$out/stack-gate.log"
run_logged "$out/gcc-hardened-tests.log" tclsh ci/run.tcl "--build-dir=$out/gcc-hardened" "--stage=$out/stage-hardened"
export CFLAGS='-O1 -g -Wall -Wextra -Wpedantic -Werror -fno-omit-frame-pointer -fstack-protector-strong -fsanitize=address,undefined -fno-sanitize-recover=all'
export LDFLAGS='-fsanitize=address,undefined -Wl,-z,relro,-z,now,-z,noexecstack'
export ASAN_OPTIONS='detect_leaks=1:halt_on_error=1' UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1'
for compiler in gcc clang; do
    export CC=$compiler
    run_logged "$out/$compiler-sanitized.log" tclsh ci/run.tcl "--build-dir=$out/$compiler-sanitized" "--stage=$out/stage-$compiler-sanitized"
done
