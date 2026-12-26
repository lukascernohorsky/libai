# SPDX-License-Identifier: Apache-2.0
# Provider-independent native CI entry point.
set root [file dirname [file dirname [file normalize [info script]]]]
source [file join $root ci freebsd-release.tcl]
set make make
set stage {}
set builddir [file join $root build]
foreach arg $argv {
    if {[regexp {^--make=(make|bmake|gmake)$} $arg -> value]} {set make $value
    } elseif {[regexp {^--stage=(.+)$} $arg -> value]} {set stage [file normalize $value]
    } elseif {[regexp {^--build-dir=(.+)$} $arg -> value]} {set builddir [file normalize [file join $root $value]]
    } else {error "Unknown option: $arg"}
}
cd $root
::libai_ci::require_freebsd_release
proc run {args} {
    puts [list {*}$args]
    if {[catch {exec {*}$args >@stdout 2>@stderr} message options]} {
        puts stderr "CI command failed: [list {*}$args]"
        return -options $options $message
    }
}
set env(LIBAI_BUILD_DIR) $builddir
unset -nocomplain env(LIBAI_TEST_CMAKE)
run $make BUILD_DIR=$builddir TCLSH=[info nameofexecutable] check
run [info nameofexecutable] tests/native.test
if {$stage ne {}} {
    run $make BUILD_DIR=$builddir install DESTDIR=$stage PREFIX=/usr/local
    foreach path {lib/libai.a lib/pkgconfig/libai.pc share/doc/libai/LICENSE include/libai/libai.h include/libai/version.h include/libai/provider.h
        include/libai/http.h include/libai/ollama_tags.h include/libai/llama_provider.h
        include/libai/context_policy.h include/libai/context_session.h} {
        if {![file isfile [file join $stage usr local $path]]} {error "Missing installed artifact: $path"}
    }
    foreach {variable file} [list source [file join $root LICENSE] installed [file join $stage usr local share doc libai LICENSE]] {
        set handle [open $file rb]
        try {set $variable [read $handle]} finally {close $handle}
    }
    if {$source ne $installed} {error "Installed LICENSE differs from source"}
    puts "PASS byte-identical installed LICENSE"
    run $make BUILD_DIR=$builddir TCLSH=[info nameofexecutable] check-installed INSTALLED_PREFIX=[file join $stage usr local]
    run $make BUILD_DIR=$builddir TCLSH=[info nameofexecutable] check-installed-headers INSTALLED_PREFIX=[file join $stage usr local]
    run $make BUILD_DIR=$builddir TCLSH=[info nameofexecutable] check-pkgconfig INSTALLED_PREFIX=[file join $stage usr local]
}
