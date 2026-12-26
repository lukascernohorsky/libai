#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Detect changed build inputs, including changes retaining old timestamps.
# This is a local freshness check, not a cryptographic signature.
set -eu
LC_ALL=C
export LC_ALL
cksum Makefile tools/api-version.awk tools/build-inputs.sh tools/build-outputs.sh tools/check-installed-header-inventory.sh tools/run-with-pkg-flags.sh tools/install-layout.sh libai.pc.in LICENSE src/*.c src/*.h
