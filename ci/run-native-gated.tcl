# SPDX-License-Identifier: Apache-2.0
# Test-only native runtime gate; the build host may have changed since configure.
source [file join [file dirname [file normalize [info script]]] freebsd-release.tcl]
::libai_ci::require_freebsd_release
if {[llength $argv] == 0} {error "Usage: run-native-gated.tcl executable ?arguments?"}
exec {*}$argv >@stdout 2>@stderr
