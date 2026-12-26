#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Keep Make's installed package metadata relocatable.
set -eu
[ "$#" -eq 4 ] || { echo "usage: $0 manifest|pc LIBDIR INCLUDEDIR DOCDIR" >&2; exit 2; }
mode=$1; libdir=$2; includedir=$3; docdir=$4
LC_ALL=C
export LC_ALL
validate()
{
    case "$1" in
      ''|/*|*/|*//*|*[!A-Za-z0-9._/-]*|.|..|./*|../*|*/./*|*/../*|*/.|*/..)
        echo "Install directories must be simple relative paths inside PREFIX: $1" >&2; exit 1;;
    esac
}
validate "$libdir"; validate "$includedir"; validate "$docdir"
case "$mode" in
  manifest) printf '%s\n' "$libdir" "$includedir" "$docdir";;
  pc)
    version=$(awk -f tools/api-version.awk src/version.h) || {
        echo "Invalid libai API version definitions" >&2; exit 1
    }
    # pkgconfig is one directory below libdir; each libdir component adds
    # another level from pcfiledir back to the installation prefix.
    rel=..
    rest=$libdir
    while :; do
        rel=$rel/..
        case "$rest" in */*) rest=${rest#*/};; *) break;; esac
    done
    sed -e "s|@LIBAI_VERSION@|$version|" -e "s|@LIBAI_PC_PREFIX_REL@|$rel|" \
        -e "s|@LIBAI_INSTALL_LIBDIR@|$libdir|" -e "s|@LIBAI_INSTALL_INCLUDEDIR@|$includedir|" libai.pc.in
    ;;
  *) exit 2;;
esac
