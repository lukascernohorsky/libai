# SPDX-License-Identifier: Apache-2.0
package require tcltest 2
namespace import ::tcltest::test
source [file join [file dirname [file normalize [info script]]] platform-qualification.tcl]

# Pure argument/host-gate regressions are not evidence of a native OS build.
test platform-options-1 {Preserve Windows and CMake arguments as literal lists} -body {
    set o [parse_options [list --os=Windows {--work=C:/test fixtures/next} --generator=Ninja {--cmake-prefix=C:/one;C:/two}]]
    list [dict get $o os] [dict get $o work] [dict get $o generator] [dict get $o cmake-prefix]
} -result {Windows {C:/test fixtures/next} Ninja {C:/one;C:/two}}
test platform-options-2 {Require OS and new work directory arguments} -body {
    lmap args {{--os=Linux} {--work=/tmp/test} {--os= --work=/tmp/test} {}} {
        catch {parse_options $args}
    }
} -result {1 1 1 1}
test platform-options-3 {Reject unsupported, unknown, and duplicate options} -body {
    lmap extra {--os=NetBSD --make=nmake --unknown=x --generator=} {
        catch {parse_options [list --os=Linux --work=/tmp/test $extra]}
    }
} -result {1 1 1 1}
test platform-host-1 {Accept only the matching POSIX host in each platform model} -body {
    lmap host {Linux FreeBSD NetBSD OpenBSD Darwin} {
        catch {verify_host $host $host unix make}
    }
} -result {0 0 0 0 0}
test platform-host-2 {BSD make on Linux is not evidence of a BSD host} -body {
    lmap host {FreeBSD NetBSD OpenBSD Darwin Windows} {
        catch {verify_host $host Linux unix bmake}
    }
} -result {1 1 1 1 1}
test platform-host-3 {Windows Tcl must be native; do not claim POSIX Make support} -body {
    list [catch {verify_host Windows {Windows NT} windows {}}] \
        [catch {verify_host Windows {Windows NT} unix {}}] \
        [catch {verify_host Windows {Windows NT} windows make}]
} -result {0 1 1}
test platform-host-4 {Actual Tcl host identification must agree with the platform gate} -body {
    set expected $::tcl_platform(os)
    if {$::tcl_platform(platform) eq "windows"} {set expected Windows}
    verify_host $expected $::tcl_platform(os) $::tcl_platform(platform) {}
    set ok 1
} -result 1
test platform-ctest-1 {Require exact inventory and actual execution} -body {
    verify_ctest_report {<testsuite tests="1" failures="0" disabled="0" skipped="0"><testcase name="a" status="run"></testcase></testsuite>} 1
    set ok 1
} -result 1
test platform-ctest-2 {Reject missing, disabled, skipped or unexecuted CTest cases} -body {
    set base {<testsuite tests="1" failures="0" disabled="0" skipped="0"><testcase name="a" status="run"></testcase></testsuite>}
    set result [list [catch {verify_ctest_report $base 2}] [catch {verify_ctest_report {} 1}]]
    foreach pair {{failures="0" failures="1"} {disabled="0" disabled="1"} {skipped="0" skipped="1"} {status="run" status="notrun"}} {
        lappend result [catch {verify_ctest_report [string map $pair $base] 1}]
    }
    set result
} -result {1 1 1 1 1 1}
test platform-generator-1 {BSD defaults to Ninja; native Make remains a separate input} -body {
    list [lmap os {FreeBSD NetBSD OpenBSD} {select_generator $os {}}] \
        [select_generator Linux {}] [select_generator FreeBSD {Unix Makefiles}] [select_generator Windows Ninja]
} -result {{Ninja Ninja Ninja} {} {Unix Makefiles} Ninja}
test platform-tools-1 {CMake-only Windows does not require POSIX Make tools} -body {
    list [qualification_tools {} Ninja] [expr {"cmp" in [qualification_tools make {}]}] \
        [expr {"cksum" in [qualification_tools make {}]}]
} -result {{cmake ctest ninja} 1 1}
test platform-tools-2 {A missing comparison utility fails before compile instead of resembling changed source inputs} -body {
    rename ::auto_execok ::qualification_real_auto_execok
    proc ::auto_execok {tool} {
        if {$tool eq "cmp"} {return {}}
        return $tool
    }
    try {
        list [catch {require_qualification_tools make {}} msg] $msg
    } finally {
        rename ::auto_execok {}
        rename ::qualification_real_auto_execok ::auto_execok
    }
} -result {1 {Required tool missing: cmp}}
set total $::tcltest::numTests(Total)
set passed $::tcltest::numTests(Passed)
set skipped $::tcltest::numTests(Skipped)
set failed $::tcltest::numTests(Failed)
::tcltest::cleanupTests
if {$total != 12 || $passed != $total || $skipped || $failed} {
    error "Platform guard qualification requires all twelve cases"
}
