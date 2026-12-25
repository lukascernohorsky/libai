# SPDX-License-Identifier: Apache-2.0
namespace eval ::libai_ci {}

# Qualification accepts the release series and patch levels, not snapshots
# or prereleases. Compare the numeric version components, not strings.
proc ::libai_ci::freebsd_release_supported {release} {
    if {![regexp {^([1-9][0-9]*)\.(0|[1-9][0-9]*)-RELEASE(?:-p[0-9]+)?$} $release -> major minor]} {
        return 0
    }
    return [expr {$major > 15 || ($major == 15 && $minor >= 2)}]
}

proc ::libai_ci::freebsd_releases_supported {kernel userland} {
    return [expr {[freebsd_release_supported $kernel] &&
                  [freebsd_release_supported $userland]}]
}

# On FreeBSD check both the running kernel and installed userland release.
# In particular, the host kernel version alone does not establish a jail's
# release, and new userland alone does not establish the running kernel.
# Other operating systems retain their existing verification path.
proc ::libai_ci::require_freebsd_release {} {
    if {$::tcl_platform(os) ne "FreeBSD"} {
        return
    }
    if {[catch {exec freebsd-version -r} result]} {
        error "Cannot determine running FreeBSD kernel release; qualification requires FreeBSD 15.2-RELEASE or newer RELEASE"
    }
    set kernel [string trim $result]
    if {[catch {exec freebsd-version -u} result]} {
        error "Cannot determine FreeBSD userland release; qualification requires FreeBSD 15.2-RELEASE or newer RELEASE"
    }
    set userland [string trim $result]
    if {![freebsd_releases_supported $kernel $userland]} {
        error "Unsupported FreeBSD kernel '$kernel' or userland '$userland'; both require 15.2-RELEASE or newer RELEASE"
    }
    puts "FreeBSD releases accepted for testing: kernel $kernel, userland $userland"
}
