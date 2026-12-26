#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# A local inventory of generated package outputs, not a signature.
set -eu
[ "$#" -eq 1 ] || exit 2
LC_ALL=C
export LC_ALL
for name in libai.a libai.pc .install-layout; do
    test -f "$1/$name" && test -s "$1/$name" || exit 1
    sum=$(cksum < "$1/$name") || exit 1
    printf '%s  %s\n' "$sum" "$name"
done
