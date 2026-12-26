#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# A package may add new public headers, but must never retain obsolete ones.
set -eu
mode=$1
destination=$2
case "$mode" in install|verify) ;; *) exit 2 ;; esac
for installed in "$destination"/*.h; do
    if ! test -e "$installed" && ! test -L "$installed"; then
        continue
    fi
    name=${installed##*/}
    if ! test -f "src/$name" || ! test -f "$installed"; then
        echo "Unexpected installed libai header: $installed; use a fresh package prefix or remove the obsolete package first" >&2
        exit 1
    fi
done
if test "$mode" = verify; then
    for source in src/*.h; do
        name=${source##*/}
        if ! cmp -s "$source" "$destination/$name"; then
            echo "Missing or differing installed libai header: $name" >&2
            exit 1
        fi
    done
fi
