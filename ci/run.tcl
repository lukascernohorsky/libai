# SPDX-License-Identifier: Apache-2.0
# Provider-independent native CI entry point.
set root [file dirname [file dirname [file normalize [info script]]]]
set make make
set stage {}
foreach arg $argv {
    if {[regexp {^--make=(make|bmake|gmake)$} $arg -> value]} {set make $value
    } elseif {[regexp {^--stage=(.+)$} $arg -> value]} {set stage [file normalize $value]
    } else {error "Unknown option: $arg"}
}
cd $root
proc run {args} {
    puts [list {*}$args]
    if {[catch {exec {*}$args >@stdout 2>@stderr} message options]} {
        puts stderr "CI command failed: [list {*}$args]"
        return -options $options $message
    }
}
run $make check
run [info nameofexecutable] tests/native.test
if {$stage ne {}} {
    run $make install DESTDIR=$stage PREFIX=/usr/local
    foreach path {lib/libai.a lib/pkgconfig/libai.pc include/libai/libai.h include/libai/provider.h
        include/libai/http.h include/libai/ollama_tags.h include/libai/llama_provider.h
        include/libai/context_policy.h include/libai/context_session.h} {
        if {![file isfile [file join $stage usr local $path]]} {error "Missing installed artifact: $path"}
    }
    run $make check-installed INSTALLED_PREFIX=[file join $stage usr local]
    run $make check-pkgconfig INSTALLED_PREFIX=[file join $stage usr local]
}
