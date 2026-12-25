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
proc run_phase {label flags cppflags count} {
    global maker build members
    set output [exec $maker BUILD_DIR=$build "CFLAGS=$flags" "CPPFLAGS=$cppflags" all 2>@1]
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
