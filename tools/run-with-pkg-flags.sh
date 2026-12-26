#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Decode pkg-config's quoted/escaped words without evaluating shell source.
# The decoded options are appended as argv, and the compiler runs once.
set -eu
[ "$#" -ge 2 ] || { echo "usage: $0 PKG_CONFIG_FLAGS COMMAND [ARG ...]" >&2; exit 2; }
remaining=$1
shift
# Byte-wise parsing preserves arbitrary UTF-8 paths, independent of locale.
if [ "${LC_ALL+x}" = x ]; then had_locale=yes; original_locale=$LC_ALL; else had_locale=no; fi
LC_ALL=C
export LC_ALL
word=
quote=
escape=no
started=no
while [ -n "$remaining" ]; do
    rest=${remaining#?}
    c=${remaining%"$rest"}
    remaining=$rest
    if [ "$escape" = yes ]; then
        word=$word$c
        escape=no
        started=yes
        continue
    fi
    if [ "$quote" = "'" ]; then
        if [ "$c" = "'" ]; then quote=; else word=$word$c; fi
        continue
    fi
    if [ "$c" = '\' ]; then
        escape=yes
        started=yes
        continue
    fi
    if [ -n "$quote" ]; then
        if [ "$c" = "$quote" ]; then quote=; else word=$word$c; fi
        continue
    fi
    case "$c" in
        "'"|'"') quote=$c; started=yes;;
        [[:space:]])
            if [ "$started" = yes ]; then
                set -- "$@" "$word"
                word=
                started=no
            fi;;
        *) word=$word$c; started=yes;;
    esac
done
if [ "$escape" = yes ] || [ -n "$quote" ]; then
    echo 'Incomplete pkg-config argument' >&2
    exit 2
fi
if [ "$started" = yes ]; then set -- "$@" "$word"; fi
if [ "$had_locale" = yes ]; then LC_ALL=$original_locale; export LC_ALL; else unset LC_ALL; fi
exec "$@"
