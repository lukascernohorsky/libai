# SPDX-License-Identifier: Apache-2.0
# Test-only consumer: preserve pkg-config's quoted/escaped argument boundaries.
# Do not evaluate pkg-config output as shell code.
source [file join [file dirname [file normalize [info script]]] freebsd-release.tcl]
::libai_ci::require_freebsd_release
proc words {input} {
    set result {}; set word ""; set quote ""; set started 0
    set escape 0
    foreach c [split $input ""] {
        if {$escape} {append word $c; set started 1; set escape 0; continue}
        if {$c eq "\\" && $quote ne "'"} {set escape 1; set started 1; continue}
        if {$quote ne ""} {
            if {$c eq $quote} {set quote ""} else {append word $c}
            continue
        }
        if {$c eq "'" || $c eq "\""} {set quote $c; set started 1; continue}
        if {[string is space $c]} {
            if {$started} {lappend result $word; set word ""; set started 0}
            continue
        }
        append word $c; set started 1
    }
    if {$escape || $quote ne ""} {error "Incomplete pkg-config argument"}
    if {$started} {lappend result $word}
    return $result
}
proc verifyDir {reported expected} {
    # pkgconf escapes variable output, some pkg-config implementations do not.
    if {[file isdirectory $reported] && [file normalize $reported] eq [file normalize $expected]} {return}
    set decoded [words $reported]
    set candidates {}
    if {[llength $decoded] == 1} {lappend candidates [lindex $decoded 0]}
    foreach candidate $candidates {
        if {[file isdirectory $candidate] && [file normalize $candidate] eq [file normalize $expected]} {return}
    }
    error "Unexpected pkg-config directory: $reported (expected $expected)"
}
if {[llength $argv] < 8} {error "Usage: check-pkgconfig.tcl prefix libdir incdir builddir pkg-config... -- compiler... -- linker-flags..."}
lassign $argv prefix libdir incdir build
if {$prefix eq "" || $libdir eq "" || $incdir eq "" || $build eq ""} {error "Explicit package and build directories required"}
set rest [lrange $argv 4 end]
set split [lsearch -exact $rest --]
if {$split <= 0} {error "Missing pkg-config command"}
set pkg [lrange $rest 0 $split-1]
set rest [lrange $rest $split+1 end]
set split [lsearch -exact $rest --]
if {$split <= 0} {error "Missing compiler command"}
set compiler [lrange $rest 0 $split-1]
set linker [lrange $rest $split+1 end]
set pcdir [file normalize [file join $prefix $libdir pkgconfig]]
if {![file isfile [file join $pcdir libai.pc]]} {error "Missing installed libai.pc"}
set ::env(PKG_CONFIG_PATH) "$pcdir[expr {[info exists ::env(PKG_CONFIG_PATH)] && $::env(PKG_CONFIG_PATH) ne "" ? ":$::env(PKG_CONFIG_PATH)" : ""}]"
verifyDir [exec {*}$pkg --variable=pcfiledir libai] $pcdir
verifyDir [exec {*}$pkg --variable=libdir libai] [file join $prefix $libdir]
verifyDir [exec {*}$pkg --variable=includedir libai] [file join $prefix $incdir]
set version [exec {*}$pkg --modversion libai]
if {$version eq ""} {error "Empty version"}
set cflags [words [exec {*}$pkg --cflags libai]]
set libs [words [exec {*}$pkg --libs libai]]
if {[llength $cflags] == 0 || [llength $libs] == 0} {error "Empty package compiler or linker arguments"}
file mkdir $build
set output [file join $build test_pkgconfig_public_api]
exec {*}$compiler -std=c17 -DLIBAI_TEST_INSTALLED_HEADERS \
    "-DLIBAI_TEST_PACKAGE_VERSION=\"$version\"" {*}$cflags tests/public_api.c \
    {*}$linker {*}$libs -UNDEBUG -o $output >@stdout 2>@stderr
exec $output >@stdout 2>@stderr
puts "PASS pkg-config installed public consumer"
