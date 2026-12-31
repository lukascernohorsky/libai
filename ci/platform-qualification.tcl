# SPDX-License-Identifier: Apache-2.0
# Native platform qualification: existing Make/CTest suites and relocated SDK.
set root [file dirname [file dirname [file normalize [info script]]]]
source [file join $root ci freebsd-release.tcl]

proc parse_options {argv} {
    set options [dict create os {} work {} make {} generator {} cmake-prefix {}]
    set seen {}
    foreach arg $argv {
        if {![regexp {^--([a-z-]+)=(.+)$} $arg -> key value] ||
            ![dict exists $options $key] || $key in $seen} {
            error "Unknown or duplicate option: $arg"
        }
        dict set options $key $value
        lappend seen $key
    }
    if {[dict get $options os] ni {Linux FreeBSD NetBSD OpenBSD Darwin Windows} ||
        [dict get $options work] eq {} ||
        [dict get $options make] ni {{} make bmake gmake}} {
        error "Usage: tclsh ci/platform-qualification.tcl --os=<actual OS> --work=<new directory> ?--make=make|bmake|gmake? ?--generator=Ninja? ?--cmake-prefix=<CMake prefix list>?"
    }
    return $options
}
proc select_generator {os requested} {
    # CMake's Unix Makefiles generator escapes dependency paths with spaces
    # in a form rejected by BSD make. Preserve the actual spaced SDK path;
    # CMake/Ninja is independent of the native Make qualification.
    if {$requested eq {} && $os in {FreeBSD NetBSD OpenBSD}} {
        return Ninja
    }
    return $requested
}
# The Make build and its freshness/inventory checks call these utilities
# by literal name. Minimal containers may lack one (notably cmp).
proc qualification_tools {make generator} {
    set tools {cmake ctest}
    if {$make ne {}} {
        lappend tools $make sh awk cmp cksum sed cat basename mkdir cp mv rm rmdir
    }
    if {$generator eq "Ninja"} {lappend tools ninja}
    return $tools
}
proc require_qualification_tools {make generator} {
    foreach tool [qualification_tools $make $generator] {
        if {[auto_execok $tool] eq {}} {error "Required tool missing: $tool"}
    }
}
proc verify_host {expected actual platform make} {
    # Tcl's Windows os value includes the Windows family name, e.g. Windows NT.
    if {$expected eq "Windows"} {
        if {$platform ne "windows" || ![string match "Windows*" $actual]} {
            error "Expected native Windows; got $platform/$actual"
        }
        if {$make ne {}} {error "Use the native CMake build on Windows; POSIX Make is not qualified here"}
    } elseif {$platform ne "unix" || $actual ne $expected} {
        error "Expected native $expected; got $platform/$actual"
    }
}
proc run {args} {
    puts [list {*}$args]
    exec {*}$args >@stdout 2>@stderr
}
proc contents {path} {
    set in [open $path rb]
    try {return [read $in]} finally {close $in}
}
proc verify_ctest_report {report expected} {
    # CTest's documented JUnit output distinguishes passed, disabled and
    # skipped cases even when CTest would return success for a partial suite.
    if {![regexp {<testsuite[[:space:]][^>]*>} $report suite]} {
        error "Missing CTest JUnit suite"
    }
    foreach {attribute required} [list tests $expected failures 0 disabled 0 skipped 0] {
        set pattern [format {[[:space:]]%s="([0-9]+)"} $attribute]
        if {![regexp $pattern $suite -> actual] || $actual != $required} {
            error "Incomplete CTest qualification: $attribute must equal $required"
        }
    }
    set cases [regexp -all -inline {<testcase[[:space:]][^>]*>} $report]
    if {[llength $cases] != $expected} {error "Wrong number of executed CTest cases"}
    foreach entry $cases {
        if {![regexp {[[:space:]]status="run"} $entry]} {error "CTest case did not run"}
    }
    puts "PASS exact CTest inventory: $expected/$expected, no failed/disabled/skipped cases"
}
proc verify_package {root prefix version} {
    set headerdir [file join $prefix include libai]
    set expected [lsort [glob -tails -directory [file join $root src] *.h]]
    set actual [lsort [glob -tails -directory $headerdir *.h]]
    if {$expected ne $actual} {error "Installed header inventory differs"}
    foreach name $expected {
        if {[contents [file join $root src $name]] ne [contents [file join $headerdir $name]]} {
            error "Installed public header changed: $name"
        }
    }
    if {[contents [file join $root LICENSE]] ne [contents [file join $prefix share doc libai LICENSE]]} {
        error "Installed LICENSE differs from source"
    }
    set pc [file join $prefix lib pkgconfig libai.pc]
    if {![regexp -line {^Version: ([0-9.]+)\r?$} [contents $pc] -> found] || $found ne $version} {
        error "Installed pkg-config metadata has the wrong version"
    }
    foreach name {libaiConfig.cmake libaiConfigVersion.cmake libaiTargets.cmake} {
        if {![file isfile [file join $prefix lib cmake libai $name]]} {
            error "Missing installed CMake package file: $name"
        }
    }
    puts "PASS [llength $expected] byte-identical public headers, LICENSE and package version $version"
}
proc platform_qualification {options} {
    global root
    set os [dict get $options os]
    set make [dict get $options make]
    verify_host $os $::tcl_platform(os) $::tcl_platform(platform) $make
    ::libai_ci::require_freebsd_release
    set work [file normalize [dict get $options work]]
    if {[file exists $work] || ![file isdirectory [file dirname $work]]} {
        error "Use a new work directory under an existing directory"
    }
    if {[info exists ::env(DESTDIR)] && $::env(DESTDIR) ne ""} {
        error "Unset DESTDIR before native platform qualification"
    }
    if {$make ne {} && [regexp {\s} $work]} {error "POSIX Make requires a work directory without whitespace"}
    set generator [select_generator $os [dict get $options generator]]
    require_qualification_tools $make $generator
    run [info nameofexecutable] [file join $root ci test-platform-qualification.tcl]
    file mkdir $work
    puts "QUALIFICATION native OS=$::tcl_platform(os) release=$::tcl_platform(osVersion) machine=$::tcl_platform(machine) Tcl=[info patchlevel]"
    if {$make ne {}} {
        run [info nameofexecutable] [file join $root ci run.tcl] --make=$make \
            --build-dir=[file join $work native] --stage=[file join $work native-stage]
    }
    set configure {}
    if {$generator ne {}} {lappend configure -G $generator}
    set dependencies [dict get $options cmake-prefix]
    if {$dependencies ne {}} {lappend configure -DCMAKE_PREFIX_PATH=$dependencies}
    set build [file join $work cmake-build]
    set stage [file join $work sdk-original]
    set installed [file join $work "sdk relocated"]
    set consumer [file join $work consumer]
    set versionfile [file join $work api-version]
    run cmake -DLIBAI_VERSION_HEADER=[file join $root src version.h] \
        -DLIBAI_VERSION_OUTPUT=$versionfile -P [file join $root cmake PrintApiVersion.cmake]
    set version [string trim [contents $versionfile]]
    run cmake -S $root -B $build {*}$configure -DCMAKE_BUILD_TYPE=Release \
        -DLIBAI_BUILD_TESTING=ON -DLIBAI_INSTALL=ON -DLIBAI_TCLSH=[info nameofexecutable] \
        -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_INCLUDEDIR=include -DCMAKE_INSTALL_DOCDIR=share/doc/libai
    run cmake --build $build --config Release --parallel 2
    # No filtering and no 'continue on error': all C/loopback/Tcl tests must pass.
    set report [file join $work native-ctest.xml]
    run ctest --test-dir $build -C Release --output-on-failure --no-tests=error --output-junit $report
    verify_ctest_report [contents $report] [expr {[llength [glob -directory [file join $root tests] *.c]] + 1}]
    run cmake --install $build --config Release --prefix $stage
    verify_package $root $stage $version
    file rename -- $stage $installed
    if {[file exists $stage]} {error "Original SDK prefix still exists after relocation"}
    verify_package $root $installed $version
    set package [file join $installed lib cmake libai]
    run cmake -S [file join $root tests cmake-consumer] -B $consumer {*}$configure \
        -DCMAKE_BUILD_TYPE=Release -Dlibai_DIR=$package -DLIBAI_EXPECTED_PACKAGE_DIR=$package \
        -DLIBAI_REQUIRED_VERSION=$version -DLIBAI_EXPECTED_INCLUDEDIR=[file join $installed include]
    run cmake --build $consumer --config Release --parallel 2
    set report [file join $work consumer-ctest.xml]
    run ctest --test-dir $consumer -C Release --output-on-failure --no-tests=error --output-junit $report
    verify_ctest_report [contents $report] 1
    puts "PASS native $os SDK built, tested, relocated and consumed"
}
if {[file normalize [info script]] eq [file normalize $::argv0]} {
    platform_qualification [parse_options $::argv]
}
