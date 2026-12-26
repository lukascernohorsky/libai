# SPDX-License-Identifier: Apache-2.0
# Check real make incremental behavior without running network/provider tests.
set root [file dirname [file dirname [file normalize [info script]]]]
source [file join $root ci freebsd-release.tcl]
::libai_ci::require_freebsd_release
if {[llength $argv] != 2} {error "Usage: tclsh ci/build-config-smoke.tcl make <new-directory>"}
lassign $argv maker work
set work [file normalize $work]
if {[file exists $work] || ![file isdirectory [file dirname $work]] || [regexp {\s} $work]} {error "Use a fresh simple path"}
if {[info exists env(DESTDIR)] && $env(DESTDIR) ne ""} {error "Unset DESTDIR before qualification"}
file mkdir $work
cd $root
set build [file join $work build]
set stage [file join $work stage]
set members {chat_request http json llama_json llama_provider ndjson ollama_json ollama_request ollama_tags provider sse}
proc read_bytes {path} {
    set c [open $path rb]
    try {return [read $c]} finally {close $c}
}
proc run_phase {label flags cppflags count {extra {}}} {
    global maker build members
    set output [exec $maker BUILD_DIR=$build "CFLAGS=$flags" "CPPFLAGS=$cppflags" {*}$extra all 2>@1]
    set compiled {}
    foreach line [split $output \n] {
        if {[regexp { -c src/([a-z_]+)\.c( |$)} $line -> member]} {lappend compiled $member}
    }
    if {[llength $compiled] != $count || ($count != 0 && [lsort $compiled] ne $members)} {
        error "$label: compile inventory differs: $compiled\n$output"
    }
    set expected [lmap member $members {string cat $member .o}]
    if {[lsort [split [exec ar t [file join $build libai.a]] \n]] ne $expected} {error "$label: archive inventory differs"}
    set objects [lmap member $members {read_bytes [file join $build $member.o]}]
    puts "PASS $label: $count compiled objects, complete archive"
    return $objects
}
set optimized [run_phase initial -O2 {} 11]
if {[run_phase optimized-noop -O2 {} 0] ne $optimized} {error "No-op modified object bytes"}
set debug [run_phase debug {-O0 -g} {} 11]
if {$debug eq $optimized} {error "Debug build reused optimized object bytes"}
set debugArchive [read_bytes [file join $build libai.a]]
if {[run_phase debug-noop {-O0 -g} {} 0] ne $debug} {error "No-op modified debug object bytes"}
run_phase optimized-again -O2 {} 11
run_phase changed-cppflags -O2 {-DLIBAI_QUALIFICATION_BUILD=1} 11
set final [run_phase final -O2 {} 11]
set archive [read_bytes [file join $build libai.a]]
exec $maker BUILD_DIR=$build install DESTDIR=$stage PREFIX=/opt/libai
if {[read_bytes [file join $stage opt libai lib libai.a]] ne $archive ||
    [read_bytes [file join $build libai.a]] ne $archive} {error "Staging changed or substituted the archive"}
if {[read_bytes [file join $stage opt libai share doc libai LICENSE]] ne [read_bytes [file join $root LICENSE]]} {error "Missing or changed staged license"}
if {[run_phase post-stage-noop -O2 {} 0] ne $final} {error "Stage modified compilation outputs"}
if {![catch {exec $maker BUILD_DIR=[file join $work absent] install DESTDIR=$stage PREFIX=/opt/absent 2>@1}]} {error "Staging accepted missing build"}
set unrelated [file join $build keep.txt]
set handle [open $unrelated w]; puts $handle keep; close $handle
exec $maker BUILD_DIR=$build clean
if {[file exists [file join $build .build-config]] || [file exists [file join $build libai.a]] || ![file isfile $unrelated]} {error "Clean did not remove only generated outputs"}
puts "PASS stage copy, missing-build rejection and bounded cleanup"

# Work in a disposable source copy: a staged package must represent the
# same inputs as its archive even when an edited file retains its mtime.
set fixture [file join $work source-fixture]
file mkdir $fixture
foreach name {Makefile src tools libai.pc.in LICENSE ci tests} {
    file copy -- [file join $root $name] $fixture
}
cd $fixture
set build [file join $work fixture-build]
set stage [file join $work fixture-stage]
set versionHeader [file join $fixture src version.h]
set originalVersion [string trim [exec awk -f tools/api-version.awk $versionHeader]]
set oldTime [file mtime $versionHeader]
run_phase source-initial -O2 {} 11
exec $maker BUILD_DIR=$build install DESTDIR=$stage PREFIX=/opt/libai
set archive [read_bytes [file join $build libai.a]]
set metadata [read_bytes [file join $build libai.pc]]
set stamp [read_bytes [file join $build .source-inputs]]
set oldStage [read_bytes [file join $stage opt libai include libai version.h]]
set input [read_bytes $versionHeader]
if {![regexp {#define LIBAI_API_VERSION_PATCH ([0-9]+)} $input -> patch]} {error "Missing patch version"}
set changed [regsub {#define LIBAI_API_VERSION_PATCH [0-9]+} $input "#define LIBAI_API_VERSION_PATCH [expr {$patch + 1}]"]
set fd [open $versionHeader wb]; puts -nonewline $fd $changed; close $fd
file mtime $versionHeader $oldTime
set rejected [file join $work stale-stage]
proc reject_stale_stage {dest} {
    global maker build
    if {![catch {exec $maker BUILD_DIR=$build install DESTDIR=$dest PREFIX=/opt/libai 2>@1} output] ||
        ![string match {*Build inputs changed or are unrecorded*} $output]} {
        error "Stale stage accepted or wrong diagnostic: $output"
    }
}
reject_stale_stage $rejected
reject_stale_stage $stage
if {[file exists $rejected] ||
    [read_bytes [file join $stage opt libai include libai version.h]] ne $oldStage ||
    [read_bytes [file join $build libai.a]] ne $archive ||
    [read_bytes [file join $build libai.pc]] ne $metadata ||
    [read_bytes [file join $build .source-inputs]] ne $stamp} {
    error "Rejected staging modified an existing package or build"
}
puts "PASS stale same-mtime version/header rejected before staging"
run_phase changed-source -O2 {} 11
set currentVersion [string trim [exec awk -f tools/api-version.awk $versionHeader]]
if {$originalVersion eq $currentVersion} {error "Version fixture did not change"}
exec $maker BUILD_DIR=$build install DESTDIR=$rejected PREFIX=/opt/libai
set prefix [file join $rejected opt libai]
if {[read_bytes [file join $prefix include libai version.h]] ne $changed ||
    [read_bytes [file join $prefix lib libai.a]] ne [read_bytes [file join $build libai.a]] ||
    ![regexp -line {^Version: (.+)$} [read_bytes [file join $prefix lib pkgconfig libai.pc]] -> actualVersion] ||
    $actualVersion ne $currentVersion} {error "Rebuilt stage does not match changed version"}
run_phase changed-source-noop -O2 {} 0
# Metadata can still see an inactive literal definition. The real
# production C compiler must reject a different effective version.
set inactive [regsub {(?m)^#define LIBAI_API_VERSION_PATCH [0-9]+$} $changed {#if 0\n&\n#endif}]
set inactive [string map [list {\n} "\n"] $inactive]
if {[exec awk -f tools/api-version.awk << $inactive] ne $currentVersion} {error "Inactive fixture has the wrong metadata version"}
set fd [open $versionHeader wb]; puts -nonewline $fd $inactive; close $fd
set incompatible "-DLIBAI_API_VERSION_PATCH=[expr {$patch+2}]"
if {![catch {exec $maker BUILD_DIR=$build CPPFLAGS=$incompatible all 2>@1} output] ||
    ![string match {*libai build metadata and C API patch version differ*} $output]} {
    error "Mismatched effective C version accepted or wrong diagnostic: $output"
}
set badStage [file join $work incompatible-version-stage]
if {![catch {exec $maker BUILD_DIR=$build install DESTDIR=$badStage PREFIX=/opt/libai 2>@1}] || [file exists $badStage]} {
    error "Failed C version check permitted staging"
}
set fd [open $versionHeader wb]; puts -nonewline $fd $changed; close $fd
run_phase restored-version -O2 {} 11
puts "PASS Make production C compiler rejects effective version mismatch before staging"
# Replacement by a genuine previous-version .pc or debug archive can
# preserve both source receipt and mtime. Reject before touching a prefix.
proc reject_output_stage {dest} {
    global maker build
    if {![catch {exec $maker BUILD_DIR=$build install DESTDIR=$dest PREFIX=/opt/libai 2>@1} output] ||
        ![string match {*Build outputs changed or are unrecorded*} $output]} {
        error "Mixed output stage accepted or wrong diagnostic: $output"
    }
}
set currentArchive [read_bytes [file join $build libai.a]]
set currentMetadata [read_bytes [file join $build libai.pc]]
set priorStagedArchive [read_bytes [file join $prefix lib libai.a]]
set priorStagedMetadata [read_bytes [file join $prefix lib pkgconfig libai.pc]]
set outputReceipt [read_bytes [file join $build .build-outputs]]
set currentSourceReceipt [read_bytes [file join $build .source-inputs]]
foreach {name alternate correct} [list libai.pc $metadata $currentMetadata libai.a $debugArchive $currentArchive] {
    if {$alternate eq $correct} {error "Replacement fixture identical: $name"}
    set target [file join $build $name]
    set stampTime [file mtime $target]
    set fd [open $target wb]; puts -nonewline $fd $alternate; close $fd
    file mtime $target $stampTime
    set missing [file join $work mixed-$name]
    reject_output_stage $missing
    reject_output_stage $rejected
    if {[file exists $missing] ||
        [read_bytes [file join $prefix lib libai.a]] ne $priorStagedArchive ||
        [read_bytes [file join $prefix lib pkgconfig libai.pc]] ne $priorStagedMetadata ||
        [read_bytes $target] ne $alternate ||
        [read_bytes [file join $build .source-inputs]] ne $currentSourceReceipt ||
        [read_bytes [file join $build .build-outputs]] ne $outputReceipt} {
        error "Rejected mixed output modified prior staging/build"
    }
    run_phase repaired-$name -O2 {} 11
    if {[read_bytes [file join $build libai.pc]] ne $currentMetadata} {
        error "Rebuild did not restore package metadata"
    }
    run_phase repaired-$name-noop -O2 {} 0
    set currentArchive [read_bytes [file join $build libai.a]]
    set outputReceipt [read_bytes [file join $build .build-outputs]]
}
file delete -- [file join $build .build-outputs]
reject_output_stage [file join $work missing-output-stamp]
run_phase missing-output-stamp -O2 {} 11
puts "PASS Make alternate-version metadata, alternate archive and missing output receipt rejected; rebuild repairs"
set extra [file join $fixture src temporary_fixture.h]
set fd [open $extra w]; puts $fd {#define LIBAI_FIXTURE_VALUE 42}; close $fd
reject_stale_stage [file join $work added-header-stage]
run_phase added-header -O2 {} 11
set addedStage [file join $work added-header-stage]
exec $maker BUILD_DIR=$build install DESTDIR=$addedStage PREFIX=/opt/libai
set addedPrefix [file join $addedStage opt libai]
set installedExtra [file join $addedPrefix include libai temporary_fixture.h]
set marker [file join $addedPrefix include libai keep.txt]
set fd [open $marker w]; puts $fd keep; close $fd
set oldAddedArchive [read_bytes [file join $addedPrefix lib libai.a]]
set oldAddedPC [read_bytes [file join $addedPrefix lib pkgconfig libai.pc]]
set oldAddedHeader [read_bytes $installedExtra]
exec $maker BUILD_DIR=$build install DESTDIR=$addedStage PREFIX=/opt/libai
# Reinstall of the identical header set and ordinary additions are allowed.
exec $maker BUILD_DIR=$build INSTALLED_PREFIX=$addedPrefix check-installed-headers
file delete -- $extra
reject_stale_stage [file join $work removed-header-stage]
run_phase removed-header -O2 {} 11
foreach cmd [list [list $maker BUILD_DIR=$build install DESTDIR=$addedStage PREFIX=/opt/libai] \
                   [list $maker BUILD_DIR=$build install PREFIX=$addedPrefix] \
                   [list $maker BUILD_DIR=$build INSTALLED_PREFIX=$addedPrefix check-installed-headers]] {
    if {![catch {exec {*}$cmd 2>@1} output] || ![string match {*Unexpected installed libai header:*temporary_fixture.h*} $output]} {
        error "Obsolete public header accepted: $output"
    }
}
if {[read_bytes [file join $addedPrefix lib libai.a]] ne $oldAddedArchive ||
    [read_bytes [file join $addedPrefix lib pkgconfig libai.pc]] ne $oldAddedPC ||
    [read_bytes $installedExtra] ne $oldAddedHeader || [read_bytes $marker] ne "keep\n"} {
    error "Rejected upgrade modified the prior package or an unrelated file"
}
set cleanStage [file join $work removed-header-stage]
exec $maker BUILD_DIR=$build install DESTDIR=$cleanStage PREFIX=/opt/libai
set cleanPrefix [file join $cleanStage opt libai]
exec $maker BUILD_DIR=$build INSTALLED_PREFIX=$cleanPrefix check-installed-headers
if {[file exists [file join $cleanPrefix include libai temporary_fixture.h]]} {error "Fresh package retained removed header"}
puts "PASS Make direct/staged upgrade and installed-header test reject obsolete headers without modifying prior package"
# A normal direct install rebuilds (rather than treating a prefix as a sysroot).
set direct [file join $work direct-install]
exec $maker BUILD_DIR=$build install PREFIX=$direct
if {![file isfile [file join $direct lib libai.a]] ||
    [read_bytes [file join $direct include libai version.h]] ne $changed} {
    error "Direct installation did not produce the current package"
}
file delete -- [file join $build .source-inputs]
reject_stale_stage [file join $work missing-stamp-stage]
run_phase missing-stamp -O2 {} 11
exec $maker BUILD_DIR=$build clean
foreach name {.source-inputs .source-inputs.pending .source-inputs.verify .build-outputs .build-outputs.pending .build-outputs.verify .install-layout .install-layout.pending} {
    if {[file exists [file join $build $name]]} {error "Clean left freshness record $name"}
}
puts "PASS rebuilt version, header membership changes, direct install and freshness cleanup"

# Match the ordinary Make install layout to relocatable pkg-config metadata.
# A genuine layout switch must not rebuild unchanged compiler objects.
cd $root
set build [file join $work layout-build]
set layout {INSTALL_LIBDIR=lib/x86_64-linux-gnu INSTALL_INCLUDEDIR=headers INSTALL_DOCDIR=docs/libai}
set before [run_phase layout-default -O2 {} 11]
set archive [read_bytes [file join $build libai.a]]
set defPC [read_bytes [file join $build libai.pc]]
if {[run_phase layout-custom -O2 {} 0 $layout] ne $before ||
    [read_bytes [file join $build libai.a]] ne $archive} {error "Layout switch rebuilt objects"}
set pc [read_bytes [file join $build libai.pc]]
if {$pc eq $defPC || [string first {prefix=${pcfiledir}/../../..} $pc] != 0 ||
    [string first {libdir=${prefix}/lib/x86_64-linux-gnu} $pc] < 0 ||
    [string first {includedir=${prefix}/headers} $pc] < 0} {error "Layout pkg-config metadata differs"}
run_phase layout-custom-noop -O2 {} 0 $layout
set custom [file join $work layout-stage]
set wrong [file join $work layout-mismatch]
if {![catch {exec $maker BUILD_DIR=$build install DESTDIR=$wrong PREFIX=/opt/libai 2>@1} output] ||
    ![string match {*Requested install layout differs from build*} $output] || [file exists $wrong]} {
    error "Mismatched layout staging was accepted: $output"
}
exec $maker BUILD_DIR=$build {*}$layout install DESTDIR=$custom PREFIX=/opt/libai
set relocated [file join $work relocated-layout]
file rename [file join $custom opt libai] $relocated
if {[file exists [file join $custom opt libai]] ||
    [read_bytes [file join $relocated lib x86_64-linux-gnu libai.a]] ne $archive ||
    [read_bytes [file join $relocated docs libai LICENSE]] ne [read_bytes [file join $root LICENSE]] ||
    [read_bytes [file join $relocated lib x86_64-linux-gnu pkgconfig libai.pc]] ne $pc} {error "Incorrect relocated package"}
exec $maker BUILD_DIR=$build INSTALLED_PREFIX=$relocated INSTALLED_LIBDIR=lib/x86_64-linux-gnu INSTALLED_INCLUDEDIR=headers check-installed check-installed-headers check-pkgconfig
set directLayout [file join $work layout-direct]
exec $maker BUILD_DIR=$build CFLAGS=-O2 CPPFLAGS= {*}$layout install PREFIX=$directLayout
if {[read_bytes [file join $directLayout lib x86_64-linux-gnu libai.a]] ne $archive ||
    [read_bytes [file join $directLayout docs libai LICENSE]] ne [read_bytes [file join $root LICENSE]]} {error "Incorrect direct custom installation"}
foreach bad {{} /absolute ../outside lib/../outside lib//nested . lib/. lib/} {
    set invalid [file join $work invalid-layout]
    if {![catch {exec $maker BUILD_DIR=$invalid "INSTALL_LIBDIR=$bad" all 2>@1} output] ||
        ![string match {*Install directories must be simple relative paths inside PREFIX*} $output] || [file exists $invalid]} {
        error "Invalid layout accepted: $bad ($output)"
    }
}
if {[run_phase layout-default-again -O2 {} 0] ne $before ||
    [read_bytes [file join $build libai.a]] ne $archive ||
    [read_bytes [file join $build libai.pc]] ne $defPC} {error "Default layout was not restored"}
puts "PASS Make nested installation layout, mismatch rejection, relocated consumers, direct install and metadata-only switches"

# Qualify a real installed libcurl development package through a relocated
# pkg-config file whose prefix contains a space. The symlinks refer only
# to the existing native headers and library; no provider/network tests.
cd $root
set curlPC [file join [string trim [exec pkg-config --variable=pcfiledir libcurl]] libcurl.pc]
set curlInclude [string trim [exec pkg-config --variable=includedir libcurl]]
set curlLibdir [string trim [exec pkg-config --variable=libdir libcurl]]
set curlPrefix [file join $work "curl development"]
file mkdir [file join $curlPrefix lib pkgconfig]
file link -symbolic [file join $curlPrefix include] $curlInclude
set linked 0
foreach name {libcurl.so libcurl.dylib libcurl.a} {
    if {[file isfile [file join $curlLibdir $name]]} {
        file link -symbolic [file join $curlPrefix lib $name] [file join $curlLibdir $name]
        incr linked
    }
}
if {$linked == 0} {error "Native libcurl development library was not found"}
set pc [read_bytes $curlPC]
foreach {variable replacement} {prefix {prefix=${pcfiledir}/../..} libdir {libdir=${prefix}/lib} includedir {includedir=${prefix}/include}} {
    if {![regsub -line "^${variable}=.*$" $pc $replacement pc]} {error "Missing libcurl.pc variable $variable"}
}
set pcfile [file join $curlPrefix lib pkgconfig libcurl.pc]
set fd [open $pcfile wb]; puts -nonewline $fd $pc; close $fd
set oldPCPath [expr {[info exists env(PKG_CONFIG_PATH)] ? $env(PKG_CONFIG_PATH) : ""}]
set hadPCPath [info exists env(PKG_CONFIG_PATH)]
set env(PKG_CONFIG_PATH) "[file dirname $pcfile][expr {$oldPCPath eq "" ? "" : ":$oldPCPath"}]"
try {
    set cflags [exec pkg-config --cflags libcurl]
    set lflags [exec pkg-config --libs libcurl]
    if {[string first {curl\ development} $cflags] < 0 && [string first {curl development} $cflags] < 0} {error "Wrong libcurl include fixture: $cflags"}
    if {[string first {curl\ development} $lflags] < 0 && [string first {curl development} $lflags] < 0} {error "Wrong libcurl library fixture: $lflags"}
    set build [file join $work spaced-curl-build]
    run_phase spaced-curl -O2 {} 11
    set stage [file join $work spaced-curl-stage]
    exec $maker BUILD_DIR=$build install DESTDIR=$stage PREFIX=/opt/libai
    set consumer [file join $stage opt libai]
    exec $maker BUILD_DIR=$build INSTALLED_PREFIX=$consumer check-installed
    puts "PASS relocated native libcurl development paths with spaces, actual archive and installed consumer"
    run_phase spaced-curl-noop -O2 {} 0
    # Model an older installed development package using the actual native
    # pkg-config parser, but do not compile or execute against that fixture.
    if {![regsub -line {^Version:.*$} $pc {Version: 7.61.0} older]} {error "Missing libcurl version"}
    set fd [open $pcfile wb]; puts -nonewline $fd $older; close $fd
    if {[exec pkg-config --modversion libcurl] ne "7.61.0"} {error "Wrong version fixture"}
    set lowBuild [file join $work old-libcurl-build]
    if {![catch {exec $maker BUILD_DIR=$lowBuild all 2>@1} output] ||
        ![string match {*libcurl 7.62 or newer is required*} $output] ||
        [file exists [file join $lowBuild libai.a]] || [llength [glob -nocomplain -directory $lowBuild *.o]]} {
        error "Older libcurl accepted or compilation started: $output"
    }
    set fd [open $pcfile wb]; puts -nonewline $fd $pc; close $fd
    puts "PASS actual pkg-config older libcurl rejected before compilation"
} finally {
    if {$hadPCPath} {set env(PKG_CONFIG_PATH) $oldPCPath} else {unset env(PKG_CONFIG_PATH)}
}
# The production POSIX argument decoder preserves shell-escaped boundaries
# without evaluating text, accepts empty flags, rejects malformed quoting
# and propagates command failures.
set echoer [file join $work echo-arguments.tcl]
set fd [open $echoer w]; puts $fd {puts [list {*}$argv]}; close $fd
set decoded [exec sh tools/run-with-pkg-flags.sh {-I/a\ b '-L/c d' "hello world" 'literal $HOME' ""} [info nameofexecutable] $echoer sentinel]
if {$decoded ne [list sentinel {-I/a b} {-L/c d} {hello world} {literal $HOME} {}]} {error "Flag argument boundaries changed: $decoded"}
if {[exec sh tools/run-with-pkg-flags.sh {} [info nameofexecutable] $echoer sentinel] ne "sentinel"} {error "Empty flags altered invocation"}
if {![catch {exec sh tools/run-with-pkg-flags.sh {'unterminated} [info nameofexecutable] $echoer sentinel 2>@1}]} {error "Malformed quoting was accepted"}
if {![catch {exec sh tools/run-with-pkg-flags.sh {-I/a\ b} sh -c {exit 7} 2>@1}]} {error "Command failure was hidden"}
puts "PASS POSIX flag decoder preserves exact argv, empty flags and command failures"
cd $fixture

# A deliberately rejecting policy in a disposable copy models a failed
# host gate. It is not a FreeBSD OS simulation or native qualification.
set gate [file join $fixture ci freebsd-release.tcl]
set fd [open $gate a]
puts $fd {proc ::libai_ci::require_freebsd_release {} {error MODEL_HOST_REJECTED}}
close $fd
foreach target {check check-installed check-installed-headers check-pkgconfig} {
    set absent [file join $work gate-${target}]
    if {![catch {exec $maker -j2 $target BUILD_DIR=$absent INSTALLED_PREFIX=$prefix TCLSH=[info nameofexecutable] 2>@1} output] ||
        ![string match {*MODEL_HOST_REJECTED*} $output] || [file exists $absent] ||
        [string match {*PASS *} $output]} {
        error "Direct Make target $target did not reject before test work: $output"
    }
}
foreach script {ci/check-pkgconfig.tcl tests/http_fixture.tcl ci/run-native-gated.tcl} {
    if {![catch {exec [info nameofexecutable] [file join $fixture $script] 2>@1} output] ||
        ![string match {*MODEL_HOST_REJECTED*} $output]} {
        error "Direct Tcl test entry point $script did not reject: $output"
    }
}
# Building the library itself has no native-test requirement.
exec $maker BUILD_DIR=[file join $work library-only] TCLSH=/nonexistent/libai-tclsh all 2>@1
if {![file isfile [file join $work library-only libai.a]]} {
    error "A library-only build unexpectedly required Tcl"
}
puts "PASS Make and standalone Tcl test entry points reject modeled failed host gate before work; library-only build independent"
