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
    # Also exercise the documented POSIX argument decoder, not only the
    # independent Tcl pkg-config test, against the physically moved package.
    set hadPath [info exists ::env(PKG_CONFIG_PATH)]
    set oldPath [expr {$hadPath ? $::env(PKG_CONFIG_PATH) : ""}]
    set ::env(PKG_CONFIG_PATH) "[file join $prefix $libdir pkgconfig][expr {$oldPath eq "" ? "" : ":$oldPath"}]"
    try {
        set flags [exec pkg-config --cflags --libs libai]
        set output [file join $builddir test_pkgconfig_posix_api]
        run sh tools/run-with-pkg-flags.sh $flags cc -std=c17 -DLIBAI_TEST_INSTALLED_HEADERS tests/public_api.c -UNDEBUG -o $output
        run $output
    } finally {
        if {$hadPath} {set ::env(PKG_CONFIG_PATH) $oldPath} else {unset ::env(PKG_CONFIG_PATH)}
    }
    puts "PASS relocated package consumed through actual POSIX argv decoder"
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
foreach invalid {/outside ../outside} {
    set bad [file join $work bad-override-[string map {/ _ . _} $invalid]]
    if {![catch {exec cmake -S . -B $bad -DLIBAI_INSTALL_DOCDIR=$invalid 2>@1} output] ||
        ![string match {*LIBAI_INSTALL_DOCDIR must be a nonempty relative path*} $output]} {error "Invalid libai docdir override accepted or failed for wrong reason: $output"}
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
run cmake -S $fixture -B $fixtureBuild -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
set generated [file join $fixtureBuild include libai temporary_fixture.h]
if {[contents $generated] ne [contents $added]} {error "Generated header differs"}
set unrelated [file join $fixtureBuild include libai unrelated.txt]
set fd [open $unrelated w]; puts $fd {unrelated fixture}; close $fd
file delete -- $added
run cmake -S $fixture -B $fixtureBuild -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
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
# Reproduce CMake's live-header/stale-archive installation mismatch.
# Check the actual installation command, not just generated metadata.
proc staleInstall {build destination pattern} {
    if {![catch {exec cmake --install $build --config Release --prefix $destination 2>@1} output] ||
        ![string match $pattern $output]} {
        error "Stale installation accepted or failed for wrong reason: $output"
    }
}
run cmake --build $fixtureBuild --config Release
set originalStage [file join $work freshness-original]
run cmake --install $fixtureBuild --config Release --prefix $originalStage
set fixtureVersion [file join $fixture src version.h]
set installedVersion [file join $originalStage include libai version.h]
set installedPC [file join $originalStage lib pkgconfig libai.pc]
set oldHeader [contents $installedVersion]
set oldPC [contents $installedPC]
set oldArchive [contents [file join $originalStage lib libai.a]]
set mtime [file mtime $fixtureVersion]
if {![regexp {(?m)^#define LIBAI_API_VERSION_PATCH ([0-9]+)$} $oldHeader -> patch]} {
    error "Fixture version header does not match expected format"
}
set changed [regsub {(?m)^#define LIBAI_API_VERSION_PATCH [0-9]+$} $oldHeader "#define LIBAI_API_VERSION_PATCH [expr {$patch+1}]"]
set fd [open $fixtureVersion wb]; puts -nonewline $fd $changed; close $fd
file mtime $fixtureVersion $mtime
staleInstall $fixtureBuild $originalStage {*build inputs changed*}
if {[contents $installedVersion] ne $oldHeader || [contents $installedPC] ne $oldPC ||
    [contents [file join $originalStage lib libai.a]] ne $oldArchive} {
    error "Rejected installation changed existing package"
}
set emptyStage [file join $work freshness-destdir]
set env(DESTDIR) $emptyStage
try {
    staleInstall $fixtureBuild /opt/libai {*build inputs changed*}
} finally {unset env(DESTDIR)}
if {[file exists $emptyStage]} {error "Rejected DESTDIR created package files"}
run cmake -S $fixture -B $fixtureBuild -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
staleInstall $fixtureBuild $originalStage {*archive is stale*}
run cmake --build $fixtureBuild --config Release
set newStage [file join $work freshness-rebuilt]
run cmake --install $fixtureBuild --config Release --prefix $newStage
lassign [split $version .] major minor oldpatch
set newVersion "$major.$minor.[expr {$patch+1}]"
if {[contents [file join $newStage include libai version.h]] ne $changed ||
    ![regexp -line {^Version: (.+)$} [contents [file join $newStage lib pkgconfig libai.pc]] -> actualVersion] ||
    $actualVersion ne $newVersion} {error "Rebuilt CMake package version mismatch"}
run cmake -S tests/cmake-consumer -B [file join $work freshness-consumer] -DCMAKE_BUILD_TYPE=Release -Dlibai_DIR=[file join $newStage lib cmake libai] -DLIBAI_EXPECTED_PACKAGE_DIR=[file join $newStage lib cmake libai] -DLIBAI_REQUIRED_VERSION=$newVersion
run cmake --build [file join $work freshness-consumer] --config Release
run ctest --test-dir [file join $work freshness-consumer] -C Release --output-on-failure --no-tests=error
puts "PASS CMake same-mtime version change rejects direct/DESTDIR/configure-only staging and rebuilt package version agrees"
# Valid package metadata from the previous release or a different
# install layout must not be mixed with this configuration's archive.
set oldConfigVersion [contents [file join $originalStage lib cmake libai libaiConfigVersion.cmake]]
set alternateBuild [file join $work alternate-layout-build]
run cmake -S $fixture -B $alternateBuild -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib/target
set alternateConfig [contents [file join $alternateBuild libaiConfig.cmake]]
set originalNewArchive [contents [file join $newStage lib libai.a]]
set originalNewPC [contents [file join $newStage lib pkgconfig libai.pc]]
set originalNewConfig [contents [file join $newStage lib cmake libai libaiConfig.cmake]]
set originalNewVersion [contents [file join $newStage lib cmake libai libaiConfigVersion.cmake]]
foreach {name alternate expected} [list libai.pc $oldPC $originalNewPC libaiConfig.cmake $alternateConfig $originalNewConfig libaiConfigVersion.cmake $oldConfigVersion $originalNewVersion] {
    if {$alternate eq $expected} {error "Unchanged alternate metadata: $name"}
    set path [file join $fixtureBuild $name]
    set oldTime [file mtime $path]
    set fd [open $path wb]; puts -nonewline $fd $alternate; close $fd
    file mtime $path $oldTime
    set missing [file join $work "mixed-$name"]
    staleInstall $fixtureBuild $missing {*package metadata is stale*}
    staleInstall $fixtureBuild $newStage {*package metadata is stale*}
    set env(DESTDIR) $missing
    try {staleInstall $fixtureBuild /opt/libai {*package metadata is stale*}} finally {unset env(DESTDIR)}
    if {[file exists $missing] || [contents $path] ne $alternate ||
        [contents [file join $newStage lib libai.a]] ne $originalNewArchive ||
        [contents [file join $newStage lib pkgconfig libai.pc]] ne $originalNewPC ||
        [contents [file join $newStage lib cmake libai libaiConfig.cmake]] ne $originalNewConfig ||
        [contents [file join $newStage lib cmake libai libaiConfigVersion.cmake]] ne $originalNewVersion} {
        error "Rejected mixed CMake metadata changed staging/build: $name"
    }
    run cmake -S $fixture -B $fixtureBuild -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
    if {[contents $path] ne $expected} {error "Reconfigure did not restore $name"}
    run cmake --install $fixtureBuild --config Release --prefix $newStage
}
file delete -- [file join $fixtureBuild libai.pc]
set missing [file join $work missing-generated-pc]
staleInstall $fixtureBuild $missing {*package metadata is missing*}
if {[file exists $missing]} {error "Missing metadata changed installation"}
run cmake -S $fixture -B $fixtureBuild -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
run cmake --install $fixtureBuild --config Release --prefix $newStage
puts "PASS CMake three alternate generated metadata files and missing metadata rejected; reconfigure repairs"
set fd [open $added w]; puts $fd {#define LIBAI_FIXTURE_VALUE 42}; close $fd
staleInstall $fixtureBuild $newStage {*build inputs changed*}
run cmake --build $fixtureBuild --config Release
set addedStage [file join $work freshness-added]
run cmake --install $fixtureBuild --config Release --prefix $addedStage
if {[contents [file join $addedStage include libai temporary_fixture.h]] ne [contents $added]} {
    error "Rebuilt package omitted added header"
}
set obsoleteHeader [file join $addedStage include libai temporary_fixture.h]
set unrelated [file join $addedStage include libai keep.txt]
set fd [open $unrelated w]; puts $fd keep; close $fd
set addedArchive [contents [file join $addedStage lib libai.a]]
set addedPC [contents [file join $addedStage lib pkgconfig libai.pc]]
set addedHeader [contents $obsoleteHeader]
run cmake --install $fixtureBuild --config Release --prefix $addedStage
file delete -- $added
staleInstall $fixtureBuild $addedStage {*build inputs changed*}
run cmake --build $fixtureBuild --config Release
staleInstall $fixtureBuild $addedStage {*Unexpected installed libai header:*temporary_fixture.h*}
set env(DESTDIR) $work
try {staleInstall $fixtureBuild /freshness-added {*Unexpected installed libai header:*temporary_fixture.h*}} finally {unset env(DESTDIR)}
if {[contents [file join $addedStage lib libai.a]] ne $addedArchive ||
    [contents [file join $addedStage lib pkgconfig libai.pc]] ne $addedPC ||
    [contents $obsoleteHeader] ne $addedHeader || [contents $unrelated] ne "keep\n"} {
    error "Rejected upgrade modified the prior package or unrelated file"
}
# The standard direct Make verification also rejects the obsolete header.
if {![catch {exec gmake INSTALLED_PREFIX=$addedStage check-installed-headers 2>@1} output] ||
    ![string match {*Unexpected installed libai header:*temporary_fixture.h*} $output]} {error "Header inventory test did not reject stale public API: $output"}
puts "PASS CMake direct/DESTDIR upgrades reject obsolete headers before modifying prior package"
set removedStage [file join $work freshness-removed]
run cmake --install $fixtureBuild --config Release --prefix $removedStage
if {[file exists [file join $removedStage include libai temporary_fixture.h]]} {error "Removed header was installed"}
puts "PASS CMake source header membership changes require rebuild before staging"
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
# Independent build-tree consumer: parent-owned tests may be ON and
# the parent may use an absolute install layout. By default the dependency
# should neither register its tests nor add its package to parent installs.
set treeConsumer [file join $work build-tree-consumer]
set parentInclude [file join $work parent-absolute-include]
run cmake -S tests/cmake-build-consumer -B $treeConsumer -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_INSTALL_INCLUDEDIR=$parentInclude -DLIBAI_EXPECTED_VERSION=$version
run cmake --build $treeConsumer --config Release
run ctest --test-dir $treeConsumer -C Release --output-on-failure --no-tests=error
set parentInstall [file join $work parent-install]
run cmake --install $treeConsumer --config Release --prefix $parentInstall
if {[glob -tails -directory $parentInstall *] ne {share} ||
    [glob -tails -directory [file join $parentInstall share] *] ne {libai-embedding-test} ||
    [glob -tails -directory [file join $parentInstall share libai-embedding-test] *] ne {parent-install.txt} ||
    [contents [file join $parentInstall share libai-embedding-test parent-install.txt]] ne "parent package\n" ||
    [file exists $parentInclude]} {
    error "A library-only dependency unexpectedly changed the parent installation"
}
puts "PASS build-tree consumer using public libai::libai target and isolated parent installation"

# Force CMake's cross-compilation configure path with the same system
# name/compiler. This proves the dependency does not demand native tests;
# it is compile-only, not a claim about a different target architecture.
set crossConsumer [file join $work cross-tree-consumer]
run cmake -S tests/cmake-build-consumer -B $crossConsumer -DCMAKE_SYSTEM_NAME=$::tcl_platform(os) -DBUILD_TESTING=ON -DLIBAI_EXPECTED_VERSION=$version
run cmake --build $crossConsumer --config Release --target libai_build_consumer
set crossReject [file join $work cross-native-test-reject]
if {![catch {exec cmake -S tests/cmake-build-consumer -B $crossReject -DCMAKE_SYSTEM_NAME=$::tcl_platform(os) -DBUILD_TESTING=ON -DLIBAI_BUILD_TESTING=ON -DLIBAI_EXPECTED_VERSION=$version 2>@1} output] ||
    ![string match {*Native libai tests require a native build*} $output]} {
    error "Explicit native test opt-in in a cross build accepted or failed for wrong reason: $output"
}
puts "PASS embedded cross-model build and explicit native-test rejection (no target execution)"

# Parent projects can request the actual libai package and native test
# targets explicitly. Both the parent and dependency own tests with the
# same base names; run only the selected ordinary non-network tests.
set optIn [file join $work embedded-opt-in]
set optInInstall [file join $work embedded-opt-in-install]
run cmake -S tests/cmake-build-consumer -B $optIn -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DLIBAI_BUILD_TESTING=ON -DLIBAI_EXPECT_DEPENDENCY_TESTS=ON -DLIBAI_INSTALL=ON -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_INCLUDEDIR=include -DLIBAI_EXPECTED_VERSION=$version
run cmake --build $optIn --config Release --target libai_build_consumer test_json test_public_api libai_test_json libai_test_public_api
set selection {^(native-json|native-public_api|libai-native-json|libai-native-public_api|build-tree-public-api)$}
set selected [exec ctest --test-dir $optIn -C Release -N -R $selection 2>@1]
if {![regexp {Total Tests: 5([^0-9]|$)} $selected]} {
    error "Expected five independent parent and libai tests: $selected"
}
run ctest --test-dir $optIn -C Release -R $selection --output-on-failure --no-tests=error
set fullList [exec ctest --test-dir $optIn -C Release -N 2>@1]
if {![string match {*libai-native-tcl*} $fullList]} {
    error "Namespaced native Tcl test registration missing"
}
run cmake --install $optIn --config Release --prefix $optInInstall
if {[verify $optInInstall lib include share/doc/libai] ne $reference ||
    ![file isfile [file join $optInInstall lib cmake libai libaiConfig.cmake]] ||
    ![file isfile [file join $optInInstall share libai-embedding-test parent-install.txt]] ||
    [contents [file join $optInInstall share doc libai_build_tree_consumer LICENSE]] ne "parent license marker\n"} {
    error "Explicit embedded package opt-in or parent LICENSE differs"
}
puts "PASS explicit embedded native-test and package opt-in"
puts "PASS parent/dependency test namespace and separate LICENSE files"
# An explicit libai documentation location is independent of the parent's.
set overrideInstall [file join $work embedded-override-install]
run cmake -S tests/cmake-build-consumer -B $optIn -DLIBAI_INSTALL_DOCDIR=share/licences/libai
run cmake --install $optIn --config Release --prefix $overrideInstall
if {[verify $overrideInstall lib include share/licences/libai] ne $reference ||
    [file exists [file join $overrideInstall share doc libai LICENSE]] ||
    [contents [file join $overrideInstall share doc libai_build_tree_consumer LICENSE]] ne "parent license marker\n"} {
    error "Explicit libai documentation destination not isolated"
}
puts "PASS explicit embedded libai documentation directory override"

# Legacy standalone BUILD_TESTING remains a live switch in AUTO mode.
# Reconfiguring OFF must remove old CTest registrations, not merely stop
# building their executables. CTest is used in list-only mode here.
set testSwitch [file join $work standalone-test-switch]
run cmake -S . -B $testSwitch -DBUILD_TESTING=ON
set testList [exec ctest --test-dir $testSwitch -N 2>@1]
if {![regexp {Total Tests: ([1-9][0-9]*)} $testList] ||
    ![string match {*native-public_api*} $testList]} {
    error "Legacy BUILD_TESTING did not register the native tests"
}
run cmake -S . -B $testSwitch -DBUILD_TESTING=OFF
set testList [exec ctest --test-dir $testSwitch -N 2>@1]
if {![regexp {Total Tests: 0([^0-9]|$)} $testList]} {
    error "Disabled standalone testing left stale CTest registrations"
}
puts "PASS legacy standalone test switch removed stale CTest registrations"

# A previously configured native build must still validate the host at
# test execution time. Use only a disposable source copy and an ordinary
# selected non-network executable; this is a failure model, not an OS test.
foreach name {ci tests} {
    file copy -- [file join $root $name] $fixture
}
set runtimeGateBuild [file join $work runtime-host-gate]
run cmake -S $fixture -B $runtimeGateBuild -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
run cmake --build $runtimeGateBuild --config Release --target test_json
run ctest --test-dir $runtimeGateBuild -C Release -R {^native-json$} --output-on-failure --no-tests=error
set gate [file join $fixture ci freebsd-release.tcl]
set fd [open $gate a]
puts $fd {proc ::libai_ci::require_freebsd_release {} {error MODEL_HOST_REJECTED}}
close $fd
if {![catch {exec ctest --test-dir $runtimeGateBuild -C Release -R {^native-json$} --output-on-failure --no-tests=error 2>@1} output] ||
    ![string match {*MODEL_HOST_REJECTED*} $output] ||
    ![string match {*0% tests passed, 1 tests failed out of 1*} $output]} {
    error "CTest runtime host failure did not reject the selected test: $output"
}
puts "PASS already-configured CTest rejects modeled failed runtime host gate without reconfigure"
