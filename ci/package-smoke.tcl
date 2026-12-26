# SPDX-License-Identifier: Apache-2.0
# Optional local POSIX qualification of alternative package build systems.
set root [file dirname [file dirname [file normalize [info script]]]]
source [file join $root ci freebsd-release.tcl]
::libai_ci::require_freebsd_release
if {$::tcl_platform(platform) ne "unix"} {error "This package comparison requires POSIX make, nm and pkg-config"}
if {[llength $argv] != 1} {error "Usage: tclsh ci/package-smoke.tcl <new-work-directory>"}
set work [file normalize [lindex $argv 0]]
if {[info exists env(DESTDIR)] && $env(DESTDIR) ne ""} {error "Unset DESTDIR before package qualification"}
if {[file exists $work] || ![file isdirectory [file dirname $work]]} {error "Use a new work directory under an existing directory"}
# Existing make recipes expand pkg-config flags in a POSIX shell.
if {[regexp {\s} $work]} {error "Use a work directory without whitespace"}
foreach tool {gmake bmake cmake ctest nm pkg-config awk} {
    if {[auto_execok $tool] eq {}} {error "Required package qualification tool missing: $tool"}
}
file mkdir $work
cd $root
proc run {args} {
    puts [list {*}$args]
    exec {*}$args >@stdout 2>@stderr
}
proc contents {path} {
    set in [open $path rb]
    try {return [read $in]} finally {close $in}
}
proc inventory {archive} {
    if {![file isfile $archive]} {error "Missing archive: $archive"}
    set symbols {}
    foreach line [split [exec nm -g -P $archive] \n] {
        # POSIX nm: name, type, value, size. Ignore archive/member headings
        # and undefined entries; retain duplicate definitions in the list.
        if {[regexp {^(\S+)\s+([A-Za-z?])(?:\s|$)} $line -> name type] && $type ne "U" && $type ne "w" && $type ne "v"} {
            lappend symbols [list $name $type]
        }
    }
    if {[llength $symbols] == 0} {error "No defined global symbols: $archive"}
    return [lsort $symbols]
}
proc verify {prefix libdir incdir docdir} {
    global root version
    set license [file join $prefix $docdir LICENSE]
    if {![file isfile $license] || [contents $license] ne [contents [file join $root LICENSE]]} {error "Missing or changed license at $prefix"}
    puts "PASS byte-identical license at $prefix"
    set headerdir [file join $prefix $incdir libai]
    set expected [lsort [glob -tails -directory [file join $root src] *.h]]
    set actual [lsort [glob -tails -directory $headerdir *.h]]
    if {$expected ne $actual} {error "Header inventory differs at $prefix"}
    foreach header $expected {
        if {[contents [file join $root src $header]] ne [contents [file join $headerdir $header]]} {error "Installed header differs: $header"}
    }
    set pc [file join $prefix $libdir pkgconfig libai.pc]
    if {![file isfile $pc] || ![regexp -line {^Version: (.+)$} [contents $pc] -> found] || $found ne $version} {error "Wrong package version: $pc"}
    puts "PASS [llength $expected] byte-identical public headers, version $version at $prefix"
    return [inventory [file join $prefix $libdir libai.a]]
}
proc consume {prefix builddir libdir incdir} {
    run gmake BUILD_DIR=$builddir INSTALLED_PREFIX=$prefix INSTALLED_LIBDIR=$libdir INSTALLED_INCLUDEDIR=$incdir check-installed check-installed-headers check-pkgconfig
}
set version [string trim [exec awk -f tools/api-version.awk src/version.h]]
set reference {}
foreach make {gmake bmake} {
    set build [file join $work build-$make]
    set stage [file join $work stage-$make]
    # Native package build; full C/Tcl suite remains ci/run.tcl's job.
    # BSD make treats DESTDIR as a compiler sysroot; build first.
    run $make BUILD_DIR=$build all
    run $make BUILD_DIR=$build install DESTDIR=$stage PREFIX=/opt/libai
    set prefix [file join $stage opt libai]
    set symbols [verify $prefix lib include share/doc/libai]
    if {$reference eq {}} {set reference $symbols} elseif {$symbols ne $reference} {error "GNU make and bmake archive symbols differ"}
    set moved [file join $work "relocated $make"]
    file rename $prefix $moved
    if {[file exists $prefix]} {error "Old prefix unexpectedly remains: $prefix"}
    if {[verify $moved lib include share/doc/libai] ne $reference} {error "Relocated make package differs"}
    consume $moved $build lib include
}
# One CMake build with unusual *relative* layout; direct and DESTDIR installs
# are separate copies. CMake consumer config is pinned to each moved package.
set build [file join $work build-cmake]
set configured [file join $work cmake-original]
set libdir lib/target
set incdir headers
set docdir share/docs/libai
# Absolute or escaping document destinations cannot preserve the package.
foreach invalid {/outside ../outside} {
    set bad [file join $work bad-[string map {/ _ . _} $invalid]]
    if {![catch {exec cmake -S . -B $bad -DCMAKE_INSTALL_DOCDIR=$invalid 2>@1} output] ||
        ![string match {*CMAKE_INSTALL_DOCDIR must be a nonempty relative path*} $output]} {error "Invalid docdir accepted or failed for wrong reason: $output"}
}
# Exercise real CMake reconfiguration on an isolated source copy.
# Removing a synthetic public header must remove its generated copy,
# not unrelated files in the build-tree include directory.
set fixture [file join $work header-fixture]
file mkdir $fixture
foreach name {CMakeLists.txt cmake src libai.pc.in LICENSE} {
    file copy -- [file join $root $name] $fixture
}
set fixtureBuild [file join $work header-fixture-build]
set added [file join $fixture src temporary_fixture.h]
set fd [open $added w]
puts $fd {#define LIBAI_FIXTURE_VALUE 42}
close $fd
run cmake -S $fixture -B $fixtureBuild -DBUILD_TESTING=OFF
set generated [file join $fixtureBuild include libai temporary_fixture.h]
if {[contents $generated] ne [contents $added]} {error "Generated header differs"}
set unrelated [file join $fixtureBuild include libai unrelated.txt]
set fd [open $unrelated w]; puts $fd {unrelated fixture}; close $fd
file delete -- $added
run cmake -S $fixture -B $fixtureBuild -DBUILD_TESTING=OFF
if {[file exists $generated] || [contents $unrelated] ne "unrelated fixture\n"} {
    error "Generated header cleanup did not preserve the exact scope"
}
set expected [lsort [glob -tails -directory [file join $fixture src] *.h]]
set actual [lsort [glob -tails -directory [file join $fixtureBuild include libai] *.h]]
if {$actual ne $expected} {error "Reconfigured build-tree headers differ"}
foreach header $expected {
    if {[contents [file join $fixture src $header]] ne [contents [file join $fixtureBuild include libai $header]]} {
        error "Reconfigured header differs: $header"
    }
}
puts "PASS removed generated header, preserved unrelated file and exact remaining header inventory"
run cmake -S . -B $build -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$configured -DCMAKE_INSTALL_LIBDIR=$libdir -DCMAKE_INSTALL_INCLUDEDIR=$incdir -DCMAKE_INSTALL_DOCDIR=$docdir
run cmake --build $build --config Release
run cmake --install $build --config Release
if {[info exists env(DESTDIR)]} {set oldDest $env(DESTDIR)}
set stage [file join $work cmake-stage]
# Use a small absolute logical prefix for the staged copy; no host files touched.
set env(DESTDIR) $stage
try {run cmake --install $build --config Release --prefix /opt/libai} finally {
    if {[info exists oldDest]} {set env(DESTDIR) $oldDest} else {unset env(DESTDIR)}
}
foreach {label prefix} [list direct $configured staged [file join $stage opt libai]] {
    if {[verify $prefix $libdir $incdir $docdir] ne $reference} {error "CMake $label archive symbols differ from make"}
    set moved [file join $work "relocated cmake $label"]
    file rename $prefix $moved
    if {[file exists $prefix]} {error "Old prefix unexpectedly remains: $prefix"}
    if {[verify $moved $libdir $incdir $docdir] ne $reference} {error "Relocated CMake package differs"}
    consume $moved [file join $work checks-$label] $libdir $incdir
    set consumer [file join $work consumer-$label]
    set package [file join $moved $libdir cmake libai]
    foreach file {libaiConfig.cmake libaiConfigVersion.cmake libaiTargets.cmake} {
        if {![file isfile [file join $package $file]]} {error "Missing CMake metadata: $file"}
    }
    run cmake -S tests/cmake-consumer -B $consumer -DCMAKE_BUILD_TYPE=Release -Dlibai_DIR=$package -DLIBAI_EXPECTED_PACKAGE_DIR=$package -DLIBAI_REQUIRED_VERSION=$version
    run cmake --build $consumer --config Release
    run ctest --test-dir $consumer -C Release --output-on-failure --no-tests=error
}
puts "PASS all four relocated packages; [llength $reference] matching defined global archive symbols"
# Independent build-tree consumer with no installed libai package path.
set treeConsumer [file join $work build-tree-consumer]
run cmake -S tests/cmake-build-consumer -B $treeConsumer -DCMAKE_BUILD_TYPE=Release -DLIBAI_EXPECTED_VERSION=$version
run cmake --build $treeConsumer --config Release
run ctest --test-dir $treeConsumer -C Release --output-on-failure --no-tests=error
puts "PASS build-tree consumer using public libai::libai target"
