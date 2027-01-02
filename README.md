# libai

A01–A02. Standalone C17 static library for Ollama and llama.cpp server.
The original source and 13 C tests were extracted from lukascernohorsky/IDE at
3fbd34758138aaf4e1cad5c9ffc881d23b6106d3 under Apache-2.0.
The library has since gained independent request, model-list, context,
generation and usage APIs; see the [license](LICENSE).
The existing ide_ API names are retained for source compatibility.
No IDE, Tcl or Tk runtime is needed by the library.

## Build and verification

Install a C17 compiler, make, ar, pkg-config, standard POSIX utilities
(in particular awk, cmp from diffutils, cksum and sed), and libcurl development files.
The libcurl URL API requires libcurl 7.62 or newer.
The archive uses libcurl; standalone applications link against the
appropriate system libcurl libraries. Tests also use Tcl 8.6+ and
standard Tcl's tcltest package for local loopback fixtures and native
C test execution. The minimum FreeBSD running kernel and userland for
qualification is
**15.2** in RELEASE (including patch levels), STABLE, CURRENT, or numbered BETA/RC;
earlier versions and malformed version strings remain outside
this test policy. The actual branch is recorded; STABLE/CURRENT/BETA/RC evidence
is not a RELEASE qualification. The portable test runner checks the actual running kernel
with `freebsd-version -r` and the installed userland with
`freebsd-version -u`. Both must meet the minimum, and the runner fails
if either version or its qualification cannot be established. Other OS
test paths are unchanged. The documented direct make test and installed
consumer targets apply the same gate before compiling or executing tests.
Library-only builds and installation do not require Tcl.

Česky: lokální testy povolují FreeBSD 15.2 a novější ve větvích
RELEASE, STABLE, CURRENT, BETA i RC; minimum platí nezávisle pro kernel i userland.
Neplatné a starší verze se odmítají. Výsledky STABLE/CURRENT/BETA/RC nejsou
prohlášeny za kvalifikaci RELEASE.
On the qualifying FreeBSD release with Tcl 8.6 installed as `tclsh8.6`,
use `pkg install curl pkgconf tcl86` and
`make check TCLSH=tclsh8.6`. No provider process is needed for these tests.

    make
    make check
    make install PREFIX=/usr/local

Choose an installation prefix writable by the installing user; a system
prefix may require installation privileges. The build itself does not.

The default object, archive and test executable directory is `build`.
Use an independent designated output directory for builds with different
compilers or flags, for example:

    make BUILD_DIR=../libai-debug CFLAGS="-O0 -g" check
    make BUILD_DIR=../libai-debug install DESTDIR="$PWD/stage" PREFIX=/usr/local

Use the same `BUILD_DIR` for install and for installed consumer checks.
The normal make entry points track compiler and archiver command arguments,
compilation flags, pkg-config command and resolved libcurl version/flags.
Changing those settings rebuilds the objects; unchanged settings retain the
incremental build. Retain independent directories for concurrent builds.
A staged `DESTDIR` installation copies the already-built library without
compiling against the staging directory; build first with the desired flags.
The make build records a local checksum inventory of source and package
inputs. Changes in contents or header membership invalidate the build
even if timestamps are unchanged. Staged installation refuses missing or
changed inputs before writing to the destination. It also checks the
archive and generated pkg-config metadata against the recorded build
outputs, even when timestamps have been preserved. Rerun `make all`
without DESTDIR, then stage again. CMake checks the generated pkg-config
and two CMake discovery files against the configuration before installing;
rerun CMake configure to restore altered metadata. Both Make and CMake installation reject
a prefix containing obsolete public libai headers before copying package files.
Use a fresh staging prefix or remove the previous package through its package
manager; no existing header is automatically deleted. Same-version reinstalls
and additions of new public headers are allowed. The installed-header test
checks exact public header membership and bytes before compiling each header.
This is a freshness check, not a
cryptographic signature.
Use simple directory paths without spaces or shell metacharacters
for make targets. Resolved libcurl pkg-config flags preserve quoted and
backslash-escaped argument boundaries, including a relocated dependency
prefix containing spaces; the POSIX build decodes arguments without shell
evaluation or splitting compiler invocations. `make BUILD_DIR=../libai-debug clean` removes only the
known generated archive, metadata, objects and test executables; an unrelated file
in that directory is not removed.

To verify an installation without writing to the system prefix, stage it
in a new directory and compile a consumer against the installed headers
and archive:

    make install DESTDIR="$PWD/stage" PREFIX=/usr/local
    make check-installed INSTALLED_PREFIX="$PWD/stage/usr/local"
    make check-installed-headers INSTALLED_PREFIX="$PWD/stage/usr/local"
    make check-pkgconfig INSTALLED_PREFIX="$PWD/stage/usr/local"

The installed consumer check includes the generation, context-session,
model-list, cumulative usage, completed-text metrics/summary and snapshot
APIs. It uses an in-memory adapter, not a live inference server, to verify
retention of a captured UTF-8 response after collector reset. Use
`INSTALLED_PREFIX` for the consumer so BSD make does not interpret
`DESTDIR` as a compiler sysroot.

The independent installed-header check verifies that every distributed
C header is present and compiles as the first include in a C17 translation
unit, included twice. It checks header self-containment and include guards
without adding a source-tree include path or linking a provider.

The build generates `libai.pc` from the [template](libai.pc.in) under
the selected build directory, using the literal API version components
in the [public version header](src/version.h). Installation copies it
under `lib/pkgconfig`. There is only one source of version numbers.
Both build systems accept ordinary whitespace around preprocessor
directives and reject duplicate definitions or explicit undefines. The
normal production compiler checks the effective API version against the
metadata's literal version components, including cross-compilation; an
inactive definition or conflicting compiler macro cannot silently produce
a package for a different version.
Its prefix is relative to the installed metadata location, so a staged or
non-default prefix works without embedding the original build directory
or the staging path. The pkg-config test independently discovers that
installed package and compiles and executes the same public consumer,
including comparing the discovered metadata version with the header's
`LIBAI_API_VERSION_STRING`.

The portable CI entry point runs all C test executables, the Tcl test
wrapper, installs into the supplied staging directory and checks each
installed header and both installed consumer builds. Run either supported
make implementation.

The qualification checks keep C assertions enabled even when the archive
is compiled with release flags such as `-DNDEBUG`. The Tcl wrapper is a
full-suite entry point: duplicate case names, skipped cases (including
command-line filters that omit tests), an empty suite or any failure return
a nonzero exit status. Installed consumer checks also require the advertised feature
macros and version to match this candidate.

For example:

    tclsh ci/run.tcl --make=make --stage="$PWD/stage"
    tclsh ci/run.tcl --make=bmake --stage="$PWD/stage-bmake"

The optional `--build-dir` selects a distinct directory for all steps,
including the Tcl test wrapper and both installed consumer builds:

    tclsh ci/run.tcl --make=bmake --build-dir=../libai-bsd-build --stage="$PWD/stage-bmake"

Relative build directory arguments to the Tcl runner are interpreted
relative to the repository. When invoking only the Tcl test wrapper on
an existing independent build, set `LIBAI_BUILD_DIR` to that directory.

When Tcl is versioned, set `TCLSH=tclsh8.6` in the environment and invoke
`tclsh8.6 ci/run.tcl` so both the make and Tcl-driven checks use it.
See the [Makefile](Makefile), [CI entry point](ci/run.tcl),
[C test directory](tests/) and [Tcl test wrapper](tests/native.test).


### Extended native operating-system qualification

The existing Ubuntu 24.04 C17, GNU/BSD Make, package and separately
instrumented defensive workflows remain in place. The
[extended workflow](.github/workflows/platform-qualification.yml) adds
independently executed native platform checks:

| Scope | Native target | Build/test entry points |
| --- | --- | --- |
| Linux/BSD | Debian 13 (GNU/Linux) | GNU Make + CMake |
| Linux/BSD | Fedora 44 (GNU/Linux) | GNU Make + CMake |
| Linux/BSD | FreeBSD 15.2 | native BSD Make + CMake/Ninja |
| Linux/BSD | NetBSD 11.1 | native BSD Make + CMake/Ninja |
| Linux/BSD | OpenBSD 8.0 | GNU Make + CMake/Ninja |
| Desktop | macOS | system Make + CMake |
| Desktop | Windows 2025, native UCRT64 | CMake/Ninja with native MinGW-w64 and Tcl |

The Linux containers share their hosted Linux kernel; the three BSD lanes
run actual, independent virtual machines. A Linux bmake test is not BSD
qualification. Windows is native CMake, not an MSYS POSIX build of the
archive. Tk is not a libai dependency and is not installed for its tests.
Each lane records the actual OS, architecture, toolchain, Tcl and
libcurl version. The Linux container and native Windows UCRT64 jobs compare the checkout
action's verified commit output against the requested SHA without altering
Git's ownership policy or requiring a second Git installation inside MSYS2. A fresh full C17 native test pass (ordinary C tests,
isolated loopback and Tcl fixtures, no real provider) is required.
On the BSD lanes CMake explicitly uses the native Ninja package because
CMake's Unix Makefiles generator produces an escaped-space dependency
that BSD make cannot resolve after physical SDK relocation. The separate
native Make qualification remains unchanged. The actual relocated prefix
still contains a space; no data or test is skipped.
The native Make prerequisite check verifies its literal POSIX commands before
compiling. The Linux container dependency lists explicitly include diffutils
for the cmp-based build input/output and installed header verification.
Where Make is supported, it also exercises the existing installation and
pkg-config consumers; every lane independently runs the full CMake/CTest
suite with an exact JUnit inventory and no disabled/skipped cases, installs
and physically relocates the SDK, verifies byte-identical
public headers and LICENSE, checks versioned metadata, compiles each
installed header independently, and runs an exact-version installed API
consumer.

A push to the permanent `develop` branch whose tip commit message
contains `[libai-full]` (case-insensitive GitHub Actions marker) selects
all seven native operating-system lanes. Routine `develop` pushes skip
the extended jobs and use the standard CI workflows. Use the marker for
an explicit follow-up full qualification after the standard C17 and
native-make CI (including incremental/configuration and package checks)
has succeeded; the extended matrix is not a substitute for those checks.
The marked push does not repeat baseline jobs, and no new test branch is
needed. A workflow-only follow-up must not change the qualified source.

For compatibility, the opt-in workflow also accepts explicit
`tests/libai-platform-unix-*` (five Linux/BSD lanes),
`tests/libai-platform-desktop-*` (two desktop lanes), or
`tests/libai-platform-all-*` branches, or manual dispatch with the
corresponding `unix`, `desktop`, or `all` scope. The final gate requires
every selected lane and records whether the qualification is partial or
full. Deliberately unselected lanes are not a successful qualification of
those platforms. This keeps macOS scheduling independent of Linux/BSD
and avoids duplicate automatic native jobs. The explicit test-ref pushes
also skip the unchanged baseline Ubuntu jobs; ordinary develop/main
pushes and non-draft PR qualification still use them.
The existing FreeBSD numeric minimum and running-kernel/userland checks
apply unchanged; STABLE, CURRENT, BETA and RC observations retain their
actual branch identity.

Local reproduction on a native Linux host (fresh writable directory):

```sh
tclsh ci/platform-qualification.tcl --os=Linux --make=make --work=/tmp/libai-platform-check
```

Pass the real OS (`FreeBSD`, `NetBSD`, `OpenBSD`, `Darwin` or
`Windows`) on the corresponding host. For Windows use CMake only and
omit `--make`; optionally select `--generator=Ninja` and a dependency
prefix with `--cmake-prefix=...`. On BSD the CMake generator defaults to
Ninja (install the local Ninja package); native Make testing remains separate.
The entry point checks the host rather
than trusting a job label. No cross-built executable counts as a native
runtime test.

**Česky:** Rozšířená kvalifikace zahrnuje Debian 13, Fedoru 44,
FreeBSD 15.2, NetBSD 11.1, OpenBSD 8.0, macOS a nativní Windows UCRT64.
Stávající Ubuntu 24.04 a instrumentované testy zůstávají. Každý vybraný
systém musí sestavit knihovnu, dokončit C/Tcl testy včetně lokálních
síťových fixture a ověřit instalovaný, přemístěný SDK nezávislým
spotřebitelem. Tk není závislost. Linux/BSD a desktop lze kvalifikovat
samostatně; zelený dílčí běh není kvalifikací všech systémů.
Značka `[libai-full]` v posledním commitu při push do `develop` spustí
celých sedm nativních běhů bez dočasné větve. Běžný push spustí standardní
CI; značku používejte až po jeho úspěchu. Jedinečné kontroly standardního
CI nejsou nahrazeny rozšířenou maticí.

### Optional standalone CMake build

CMake 3.21+ is an alternative to GNU make and BSD make, not an additional
requirement for those builds. A library-only configure does not require Tcl.
The default is a native C17 static archive linked to the system libcurl,
with the same public headers and version as the make build.

    cmake -S . -B ../libai-cmake -DCMAKE_BUILD_TYPE=Release
    cmake --build ../libai-cmake
    cmake --install ../libai-cmake --prefix "$PWD/stage-cmake-direct"

CMake installation first checks the built archive against its source and compile-configuration
receipt. If sources, public headers, compiler settings or build configuration change, configure
and build again before installing (including DESTDIR). Reconfiguring alone
does not qualify an older archive. Each CMake configuration has an independent receipt;
layout-only changes regenerate discovery metadata without rebuilding the archive.
The receipt is local build metadata,
not a package signature, and is not installed.

The standard install layout is selected by CMake's GNUInstallDirs module.
For a staged POSIX installation use an explicitly configured prefix
and apply DESTDIR only to the installation command:

    cmake -S . -B ../libai-cmake-test -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_INSTALL_PREFIX=/usr/local
    cmake --build ../libai-cmake-test
    ctest --test-dir ../libai-cmake-test --output-on-failure --no-tests=error
    DESTDIR="$PWD/stage-cmake" cmake --install ../libai-cmake-test

The optional native tests require Tcl 8.6+ and keep C assertions enabled
in Release builds. The complete CTest suite runs every C test executable
(using the existing local loopback fixtures where needed) and the
mandatory Tcl wrapper; qualification requires all listed tests to run and
pass, not a filtered CTest run. Version metadata regression tests exercise
the CMake extraction logic in this build, so CMake testing does not require
the make build's awk utility. For multi-configuration generators, pass
`--config Release` to build/install and `-C Release` to CTest.
FreeBSD native tests use the same running kernel and userland release
gate as the make runner at configure time and again for each CTest
entry point, including filtered runs. Running raw test binaries directly
is not a supported qualification entry point. For standalone
builds, `LIBAI_BUILD_TESTING=AUTO` (the default) follows the conventional
`BUILD_TESTING` switch; explicit `LIBAI_BUILD_TESTING=ON` or `OFF`
takes precedence. Use `LIBAI_BUILD_TESTING=OFF` for cross-compilation,
where native executables cannot be qualified on the build host.

### Embedding in another CMake project

The public target also works directly from the build tree:

    add_subdirectory(path/to/libai)
    target_link_libraries(app PRIVATE libai::libai)

When embedded, the default `LIBAI_BUILD_TESTING=AUTO` does not follow
the parent's `BUILD_TESTING`: only the parent owns its test suite unless
the embedding project sets `LIBAI_BUILD_TESTING=ON` explicitly. This
keeps library-only and cross-compilation configurations independent of
Tcl and dependency test executables.
When native tests are explicitly enabled in an embedding project, its
CMake test targets and CTest registrations use `libai_test_*` and
`libai-native-*` respectively. Standalone names remain unchanged.

`LIBAI_INSTALL` defaults to ON for standalone builds and OFF for embedded
builds. An embedded project that also distributes the libai package can
set `LIBAI_INSTALL=ON` before `add_subdirectory` or in its CMake cache.
With it disabled, libai does not generate or install its package metadata
and does not constrain the parent's installation layout. The default
embedded documentation directory is `${CMAKE_INSTALL_DATAROOTDIR}/doc/libai`
rather than the parent's `CMAKE_INSTALL_DOCDIR`. Use the namespaced
`LIBAI_INSTALL_DOCDIR` option for an explicit relative override; standalone
builds retain their original `CMAKE_INSTALL_DOCDIR` default. If enabled,
libai's normal relative install destinations and relocation requirements
apply.

The CMake install additionally exports a relocatable package for downstream
projects. A consumer can link its own executable against the installed
package without referring to the original libai source or build directory:

    find_package(libai CONFIG REQUIRED)
    target_link_libraries(app PRIVATE libai::libai)

Use `-DCMAKE_PREFIX_PATH=<installed-prefix>` when configuring that project
if the prefix is outside CMake's default search path. The exported target
brings in the system CURL target; it does not bundle libcurl. Headers can be
included as `<libai/libai.h>` from the target (or `<libai.h>` for short
header compatibility). The package's exact version can be requested with
`find_package(libai 0.1.0 EXACT CONFIG REQUIRED)`; compatibility of
different experimental API versions is not assumed.

For example, the independent installed consumer fixture uses only the
installed package and the public API:

    cmake -S tests/cmake-consumer -B ../libai-consumer -DCMAKE_PREFIX_PATH="$PWD/stage-cmake/usr/local" -DLIBAI_REQUIRED_VERSION=0.1.0
    cmake --build ../libai-consumer
    ctest --test-dir ../libai-consumer --output-on-failure --no-tests=error

Relative `CMAKE_INSTALL_LIBDIR`, `CMAKE_INSTALL_INCLUDEDIR`, and
`CMAKE_INSTALL_DOCDIR` may be
overridden when configuring an installation. For a nonstandard package
directory, explicitly set `libai_DIR` to the installed
`<libdir>/cmake/libai` directory. Absolute, out-of-prefix or special-character destinations
are rejected to keep the CMake and pkg-config metadata relocatable.
Both build systems accept simple slash-separated relative path components
containing letters, digits, dots, underscores or hyphens, but not "." or "..".
CMake may normalize repeated or trailing slashes before checking the effective path;
spaces in the complete installation prefix remain supported.
The generated pkg-config file is installed at `<libdir>/pkgconfig/libai.pc`;
its relative prefix adjusts to the chosen directory layout. Moving the
complete install tree to another writable prefix preserves both metadata
formats. Plain Make defaults to `lib`, `include` and `share/doc/libai` and
supplies pkg-config metadata. Use relative `INSTALL_LIBDIR`,
`INSTALL_INCLUDEDIR` and `INSTALL_DOCDIR` overrides for a different layout:

    make INSTALL_LIBDIR=lib/x86_64-linux-gnu INSTALL_INCLUDEDIR=headers INSTALL_DOCDIR=docs/libai
    make INSTALL_LIBDIR=lib/x86_64-linux-gnu INSTALL_INCLUDEDIR=headers INSTALL_DOCDIR=docs/libai install DESTDIR="$PWD/stage" PREFIX=/usr/local

Use the same options for the build and staging commands; inconsistent
layouts are rejected before writing to the destination. Switching only the
layout on a current build updates package metadata and preserves the
compiled archive. Make accepts simple nonempty relative paths without
parent or empty components. Consumers can verify alternate directories
using `INSTALLED_LIBDIR` and `INSTALLED_INCLUDEDIR`; those are consumer
settings, not installation destinations. The native Make build, like CMake,
requires libcurl 7.62 or newer. Both installation methods distribute the
unchanged Apache-2.0 LICENSE under `share/doc/libai/LICENSE` by default;
custom layouts place it under their configured documentation directory.

The Native make CI runs the package comparison once in its existing GNU lane (no extra runner).
For local qualification of the three equivalent package build systems,
run the optional [package smoke entry point](ci/package-smoke.tcl):

    CFLAGS="-O2 -Wall -Wextra -Wpedantic -Werror" tclsh ci/package-smoke.tcl ../libai-package-check

It requires GNU make (`gmake`), BSD `bmake`, CMake/CTest, Tcl, pkg-config,
POSIX nm/awk, a native C compiler and system libcurl development files.
On FreeBSD the native release gate also applies. Choose a new writable
work directory without whitespace and unset DESTDIR; prior build/install
stages are not touched. The test compares defined global archive symbol
names/types (including multiplicity), the installed license before and after
relocation, all installed header bytes and API
version across GNU make, bmake, and CMake. It actually moves four packages
(GNU make, bmake, and CMake direct and DESTDIR installs) before compiling
and running independent installed-header/archive and pkg-config consumers.
The CMake copies additionally run an exact-version CMake consumer using
nested `lib/target` and custom `headers` directories. This is a package
compatibility smoke test, not a byte-for-byte archive comparison or a
substitute for the complete native C/Tcl suite. It is local and opt-in;
no additional hosted CI runners are launched.

Link the archive before `pkg-config --libs libcurl`. In a source checkout
use `-Isrc` and include `"libai.h"`; for an installed prefix use
`-I"$PREFIX/include"` with `<libai/libai.h>`. For example:

    PREFIX=/usr/local
    cc -std=c17 -I"$PREFIX/include" app.c "$PREFIX/lib/libai.a" $(pkg-config --libs libcurl) -o app

Alternatively, with the installed package on the pkg-config search path:

    # For paths with no shell-special characters:
    cc -std=c17 $(pkg-config --cflags libai) app.c $(pkg-config --libs libai) -o app

For a relocated package prefix containing spaces, use the CMake imported
target documented above, the installed-consumer check, or the POSIX argument decoder
from this source checkout (do not use eval):

    cflags=$(pkg-config --cflags libai) &&
    libs=$(pkg-config --libs libai) &&
    sh tools/run-with-pkg-flags.sh "$cflags $libs" cc -std=c17 app.c -o app

For a non-default prefix, prepend its `lib/pkgconfig` directory to
`PKG_CONFIG_PATH`. The library is a static archive and its metadata
includes libcurl as a direct link dependency, so ordinary `--libs`
works with the system's shared libcurl. This does not bundle libcurl or
force its dependencies to be linked statically.

Initialize HTTP once with `ide_http_init()` before provider requests,
configure explicit URLs in `ollama_tags.h` or `llama_provider.h` and call
`ide_provider_execute()` from `provider.h`. Clean up with
`ide_http_cleanup()` after all requests. Calls are synchronous. For
streaming, discard partial output on failure. Offline model-list decoding
and arithmetic helpers need no HTTP initialization. No automatic fallback
or tools are provided by this library.

The synchronous dispatcher also guards custom adapters at the caller's
event boundary. It stops forwarding events after the first sink refusal
or cancellation, even when an adapter mistakenly calls its sink again.
Cancellation observed by the final return check takes precedence over
the adapter result. A false success after sink refusal becomes
`IDE_PROVIDER_SINK`; without cancellation, an explicit adapter error
remains intact. Error and usage outputs still follow the existing
return-status contract; failed or cancelled operations retain no usage.
Already accepted visible fragments remain provisional and must still be
discarded by the caller when a request fails. An adapter must cooperate
by stopping promptly; the dispatcher does not terminate adapter code.

The native provider lifecycle fixture exercises these conditions for
models, chat and stream, including cancellation before, during and after
event delivery, adapter errors, ignored consumer refusal, and a request
without a cancellation token. No live model or transport is used.

**Česky:** Společný dispatcher po odmítnutí sinku nebo zrušení požadavku
nepředává další události ani od vlastního adaptéru. Zrušení při návratu má
přednost; chybně nahlášený úspěch po odmítnutí je `IDE_PROVIDER_SINK`.
Neúspěšný výsledek nepublikuje tokenové měření; dřívější fragmenty
zůstávají provizorní. Samotný adaptér musí ukončit práci kooperativně.

### Verification scope

Recorded development checkpoints (25 December 2026):

- The original extraction had 13 C test programs passing on Linux.
- Hosted candidate for the model-list refresh change ([PR #49](https://github.com/lukascernohorsky/libai/pull/49)):
  all 3 Ubuntu 24.04 jobs succeeded in [C17 run #176](https://github.com/lukascernohorsky/libai/actions/runs/51755346077)
  and [native make run #70](https://github.com/lukascernohorsky/libai/actions/runs/51755346101).
- The subsequent cumulative-usage development candidate ([PR #50](https://github.com/lukascernohorsky/libai/pull/50))
  passed 48 C executables, 27 Tcl cases and the installed consumer with
  strict C17 flags locally under both GNU make and BSD bmake on Linux.
  Its focused usage-summary test also passed GCC static analysis and UBSan.
  This is local verification, not a further hosted run or release promotion.

Current coordinated stable checkpoint (30 December 2026):

- [`stable/ci-2026-12-30`](https://github.com/lukascernohorsky/libai/tree/stable/ci-2026-12-30)
  identifies the tested source revision
  `30ac97d8347cb30a6b5892f3b1802d2c3de23b3294f50019fff27bbc4228c296`.
  It contains the complete text-output/UTF-8 accounting and independent
  completion snapshot interfaces. The API version remains 0.1.0; this is
  a qualified source checkpoint, not a frozen binary ABI.
- All three standalone libai jobs succeeded:
  [C17 #293](https://github.com/lukascernohorsky/libai/actions/runs/52845285280)
  and [Native make #187](https://github.com/lukascernohorsky/libai/actions/runs/52845285288).
  Both GNU make and BSD bmake lanes ran on Ubuntu 24.04 and passed
  57/57 Tcl cases without skips or failures, as well as native C and
  installed-consumer checks. The GNU lane also passed four relocated
  package layouts with 50 matching defined global archive symbols.
- Agent's [Native #290](https://github.com/lukascernohorsky/agent/actions/runs/52845287975)
  FreeBSD job pinned this exact libai commit and tree, ran the library tests
  and installed SDK checks on FreeBSD 15.2-RELEASE (both running kernel and
  userland), passed 57/57 Tcl cases and emitted
  `FREEBSD_LIBAI_NATIVE_QUALIFIED`. This is real native FreeBSD evidence
  from Agent's integration workflow, not a new standalone libai runner.
- IDE's [Native make #373](https://github.com/lukascernohorsky/IDE/actions/runs/52854321522)
  AI-enabled lanes pinned the exact same library revision and verified
  the SDK before building the consumers. The coordinated post-integration
  workflows reached 18/18 successful jobs: libai 3/3, Agent 4/4 and IDE 11/11.
  The three repositories now have their respective dated stable branches;
  optional BitKeeper-dependent IDE cases remain explicitly skipped where
  that program is absent.

The [hosted C17 workflow](.github/workflows/ci.yml) and
[native make workflow](.github/workflows/native-make.yml) use Linux:
BSD bmake on Linux does not itself qualify native BSD. The
[smoke workflow](.github/workflows/ci-smoke.yml) checks runner and Tcl
startup only. Downstream IDE platform success does not establish a
standalone libai test matrix for every IDE platform. The C/Tcl loopback
fixtures and installed-consumer tests establish protocol and local SDK
behavior, not a real Ollama or llama.cpp inference server, model quality
or production availability. Continue with explicitly configured real
providers, further native-platform package qualification and measured
API compatibility; do not infer ABI stability or untested provider
features from the stable branch name.

**Česky:** Stabilní bod `stable/ci-2026-12-30` označuje výše uvedený
přesný commit libai s experimentálním API 0.1.0, nikoli stabilní binární
ABI. Samostatné CI prošlo 3/3; GNU make i BSD bmake na Ubuntu 24.04
úspěšně provedly 57/57 testů Tcl, nativní C testy i kontroly instalovaného
SDK. Čtyři přemístěné balíčky vykázaly 50 shodných globálních symbolů.
Agent ověřil stejný commit i strom libai přímo na FreeBSD 15.2-RELEASE
(jádro i userland), včetně 57/57 testů Tcl a instalace SDK; nejde o
samostatný FreeBSD runner repozitáře libai. IDE ověřilo tentýž připnutý
SDK. Společně prošlo všech 18 CI úloh (libai 3, Agent 4, IDE 11);
nepřítomné volitelné nástroje mají v IDE výslovně přeskočené testy.
Loopbackové testy nedokládají běh skutečného modelu ani dostupnost
poskytovatele. Další kroky jsou ověření skutečných explicitně
nakonfigurovaných serverů, dalších nativních balíčků a kompatibility API.

## Public API

Include `<libai/libai.h>` when using the default installed header layout.
Link `libai.a` and libcurl (use `pkg-config --libs libcurl`). The
`LIBAI_API_VERSION_*` macros identify the experimental source API, not a
stable binary ABI. `LIBAI_API_VERSION_STRING` is the corresponding
dot-separated version derived from the numeric components. These macros
are present via `<libai/libai.h>` or the standalone `<libai/version.h>`.
Optional additions advertise `LIBAI_HAVE_*` feature
macros in the corresponding public headers; feature detection is preferable
to assuming an experimental version number implies every addition.
Initialize HTTP before provider requests and clean up
after all requests finish. Request and event buffers are borrowed for the
call duration. Existing `ide_` symbols remain supported.

Use `libai_ollama_config_capabilities()` and
`libai_llama_config_capabilities()` to determine which operations have
nonempty configured endpoints and a positive timeout without making a
request. The returned flags describe local configuration only, not remote
server availability or model support. `libai_provider_capabilities()`
continues to describe methods supported by an adapter.

For explicit Ollama generation preferences, configure
`libai_ollama_generation_config` and construct the adapter with
`libai_ollama_provider_generation()`. Positive `context_tokens` and
`output_tokens` request the `num_ctx` and `num_predict` options respectively;
zero omits that option, leaving the server default. These are requested
settings, not a confirmation of the model's actual runtime window.
The original adapter constructor and request encoding are unchanged.

For llama.cpp/OpenAI-compatible chat endpoints, configure
`libai_llama_generation_config` and use
`libai_llama_provider_generation()` to request a positive
`output_tokens` limit in the `max_tokens` field. Zero omits the option;
this extension does not try to override the active context window.
Use only with endpoints supporting this field, and interpret the measured
usage and completion result as before.

For a context-usage indicator, pass the model and active runtime limits,
accounted input tokens and reserved output tokens to
`libai_context_used_percent()`. It reports the integer percentage of the
effective input budget, with 100 indicating full or over budget. An unknown
runtime capacity or zero input budget produces an error, not a misleading
percentage.


For a complete indicator, keep a requested runtime size distinct from a
reported active size in `libai_context_metadata` and call
`libai_context_make_report()` with the input measurement for that same
context and the reserved output budget. A request for 32,768 tokens alone,
even for a model advertising a maximum of 393,216 tokens, leaves runtime
capacity unknown. A reported active size of 32,768 gives a known capacity;
with 4,096 reserved output tokens and 14,336 measured input tokens, the
input budget is 28,672 and 50% is used. When no input measurement exists,
utilization remains unknown rather than being displayed as 0%. The report
also distinguishes matched, different and not-yet-reported runtime settings.

For an explicit observation from a local Ollama server, use
`libai_ollama_runtime_query()` with the full caller-configured
[`/api/ps` URL](https://docs.ollama.com/api/ps), timeout, exact model ID,
and optional cancellation and error records. Initialize HTTP globally as
for other adapters. The offline `libai_ollama_runtime_decode()` accepts
the same JSON when the application already has a response. Both return
a `libai_ollama_runtime_context` containing a loaded flag and the observed
`context_length` as `runtime_limit`. The selection uses the decoded
`name`, falling back to `model` only if the name is absent; prefixes,
case-folded matches and guessed tags are deliberately not accepted.
A successful missing model or missing/zero context length reports unknown
capacity, not the requested context or model maximum. Errors preserve
the previous output. These are snapshots of the server's report, not a
guarantee that a later request uses the same allocation; the caller owns
refresh timing and model identity.

For example, after a successful query apply
`libai_context_session_observe_runtime(&session, observed.runtime_limit)`
for the selected conversation; this clears stale utilization if the
reported active window changes or is explicitly unknown, even when the previous
window was already unknown and a completion had since supplied token counts.
Do not update the session on a failed query. No model is loaded, configuration is changed,
or request made by the decoder; the query performs only the explicit GET.

**Česky:** Nové rozhraní umožňuje načíst skutečně hlášenou velikost
kontextu z Ollama `/api/ps`. Je-li aktivní model načten s 32 768 tokeny,
nepoužije se místo této hodnoty jeho teoretické maximum 393 216 ani
požadovaná konfigurace. Výběr je přesný; chybějící model nebo údaj
znamená neznámou kapacitu; po úspěšném takovém dotazu se zruší i dříve
naměřené využití, přestože byla kapacita neznámá již před dotazem.
Při chybě se původní pozorování nezmění.
Dotaz je výslovný, bez automatického načítání modelů nebo komunikace.



The text-only adapters also tolerate ordinary separated metadata frames
from reasoning-capable models (`LIBAI_HAVE_TEXT_METADATA_FRAMES`), such
as Ollama's `message.thinking` and llama.cpp's `delta.reasoning_content`.
See upstream [Ollama streaming](https://docs.ollama.com/capabilities/streaming)
and [llama.cpp server](https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md).
The metadata is not copied to the output, emitted as content, retained
in conversation history by the library, or offered as a separate event.
Only the actual content field is delivered to the caller. The library
does not request a particular reasoning mode or extract text hidden
inside an ordinary content field. The low-level frame decoders provide
only an optional presence flag, not metadata bytes. A nonempty
metadata-only completion with no visible answer fails the ordinary
completion contract; ordinary empty responses without such metadata
remain supported. Existing finish, truncation, cancellation and
unsupported-tool checks still apply; malformed metadata types fail.

**Česky:** Samostatné části odpovědi v `thinking` či
`reasoning_content` již nepřerušují platné textové odpovědi.
Jejich obsah se nepředává ani nepřidává do historie. Pouze skutečný
text odpovědi je dostupný prostřednictvím původních událostí.
Odpověď tvořená pouze neprázdnými metadaty bez textového výsledku
se nepovažuje za úspěšně dokončenou.

For a separate model maximum or serving-policy snapshot, select the
optional `LIBAI_HAVE_OLLAMA_MODEL_CONTEXT` API. Call
`libai_ollama_model_context_query()` with the full caller-configured
`/api/show` URL, timeout, exact model ID, cancellation and error records.
The request only posts that model ID and `verbose=false`; it does not
load the model or trigger inference. The offline
`libai_ollama_model_context_decode()` accepts an existing response.
The maximum is extracted from the architecture-specific
`model_info` context-length key, selected by its exact
`general.architecture` value (see the upstream
[Ollama schema](https://github.com/ollama/ollama/blob/main/docs/api.md#show-model-information)).
The separate `serving_limit` uses the server's reported
`serving_context_length` (see upstream
[ShowResponse](https://github.com/ollama/ollama/blob/main/api/types.go)).
Both are zero if unknown. Neither value is inferred from `num_ctx`
parameters, model family, projector metadata, requested settings or
another architecture. In particular neither is the live allocation
obtained via `/api/ps`; do not overwrite that reported runtime or the
user's configured request with these metadata values. The caller owns
model identity and refresh timing; a failed query preserves its output.

**Česky:** Výslovný dotaz na `/api/show` vrací maximum modelu
(`model_limit`) a samostatnou hodnotu kapacity uváděnou serverem
pro požadavek bez načtení (`serving_limit`). Nejsou to aktuálně
alokované tokeny z `/api/ps` ani uživatelem požadovaná konfigurace.
Chybějící údaje mají hodnotu nula (neznámé), při chybě zůstávají
původní hodnoty beze změny. Bez automatického dotazování, načítání
modelu nebo spuštění inference.

For catalog-driven clients, preserve an independent copy of the exact selected
ID (for example with `libai_model_list_copy_id()`) before an ordered refresh.
A changed list order alone is not a different model or a new conversation;
an explicitly retained exact ID may continue its existing context session.
If the previous ID is absent, a ranked first-result fallback is a new
selection, not a match. Start a fresh context session for that different
model or conversation, keeping the model maximum, serving limit, requested
window and loaded runtime observation distinct. Re-evaluate the exact selected
model against a subsequent `/api/ps` snapshot; only successful observations
can update that session. An empty successful catalog has no selected model.
Provider identity and the association of each independently fetched
`/api/show` response with its selected model remain caller responsibilities.

**Česky:** Přeskupení seznamu samo nemění model ani konverzaci.
Zachová-li se přesné ID, lze ponechat odpovídající relaci kontextu.
Náhradní výběr jiného modelu je nová relace bez zděděného měření;
maximum modelu, limit serveru, požadovaná a skutečně načtená kapacita
zůstávají odlišnými údaji. Prázdný úspěšný seznam nemá výběr.
Identitu poskytovatele a přiřazení snímku `/api/show` k modelu
spravuje aplikace.

Before appending a new turn, `libai_context_plan_append()` can assess its
prospective input token count against the reported active window and the
measured current input. It reports whether the turn fits, how many tokens
must be reclaimed, whether the turn is too large by itself or whether
there is no input budget after reservation, or whether capacity or usage
information is still unknown. For the 28,672-token input
budget above, adding an estimated 16,000 input tokens would require reclaiming
1,664 tokens. This function only reports a plan; it neither changes accounting
nor modifies conversation history. The caller still owns input measurement
and token estimation.

For applications showing conversation composition or preparing calibration
samples, `libai_context_measure_prompt()` counts the content lengths of
an already assembled array of `ide_provider_message` records. The
`libai_context_prompt_size` result includes the total message and byte
counts and the breakdown for system, user and assistant messages.
Empty messages contribute to the message count but not bytes. UTF-8
content is counted in bytes (not characters), excluding terminators,
JSON escaping and framing, provider role metadata and the model ID.
No provider request is made and content is not changed. This does not
validate provider acceptance, measure actual context usage or infer
tokens per role. The measured total byte count can be saved before a
completion and paired with its observed input tokens afterward.

For an optional local heuristic, `libai_context_calibration` combines
multiple comparable text-byte counts and measured input-token counts.
Initialize it to zero for a model and prompt format; reset it after either
changes. Call `libai_context_calibration_observe()` with the byte count
corresponding to a reported input measurement. It returns 1 for an accepted
sample, 0 if no input measurement or no text is available, or -1 if the
counts cannot be represented. Output tokens are ignored. Measured zero
input is retained, not treated as missing.
`libai_context_calibration_estimate()` uses the summed tokens/bytes ratio
and rounds up the result. For example, 25 tokens in 100 bytes and 80 tokens
in 200 bytes give an estimated 35 tokens per 100 bytes. Unavailable
calibration or an unrepresentable rounded result returns -1. A portable
quotient/remainder calculation also handles products wider than size_t,
including ordinary 128k context estimates on 32-bit systems.
There is no silent fallback. This is not
a tokenizer or guaranteed upper bound, and must not substitute for measured
active-context usage.


A consumer can maintain these observations across requests using
`libai_context_session_begin()`, `libai_context_session_request_runtime()`,
`libai_context_session_observe_runtime()` and
`libai_context_session_observe_usage()`. The session report and append-plan
helpers use the same stored metadata and measurement. Requesting a different
runtime size does not change the last observed one; when the reported runtime
actually changes or is explicitly reset to unknown, the old measurement is cleared.
Repeated positive observations of the same active window preserve usage; a
completion without a runtime measurement is not an explicit reset. Begin a new session when
switching models or conversations to avoid displaying stale usage.
This is caller-owned state, checked without contacting a server.


When editing or compacting conversation history locally,
`libai_context_session_invalidate_usage()` clears the previous measurement
without changing the last observed runtime window. Call
`libai_context_session_observe_completion()` after a successful completion
to record replacement usage and an optional newly observed runtime together.
A zero runtime argument means the completion had no new runtime information;
use the separate runtime observation function to explicitly clear it.

For a separate cumulative session counter, initialize a
`libai_usage_summary` to zero and call `libai_usage_summary_add()` once
per successful completion. The input/output sums include only reported
measurements, including measured zeros; the corresponding measured
completion counts show coverage independently. Use
`libai_usage_summary_complete()` to obtain complete totals for those
fields measured in every completion (an empty summary has no measurements).
A caller-restored summary must contain no token sum for any field with
zero measured completions, and measured counts cannot exceed total
completions. All summary operations reject inconsistent state; addition
and merge leave it unchanged, and complete returns zeroed output.
Check the result of `libai_usage_summary_add()`: if a total cannot be
represented, the entire previous summary remains unchanged. Partial sums can still be displayed
with their coverage (e.g. "output: 25 measured tokens, 2 of 3 completions").
No total is inferred for an unreported field. Starting an independent
accounting period uses a new zeroed summary. These totals count all
recorded requests and must not be used as the current context size.

For a report covering several independently recorded sessions or time
periods, use `libai_usage_summary_merge()` to combine their summaries.
It preserves the measured-token sums and measurement coverage in each
direction; a partially measured period cannot turn a sum into a complete
total merely by merging. The source summary stays unchanged and an empty
summary adds nothing. The caller must merge only non-overlapping periods
since the library does not retain completion identifiers. A self-merge,
inconsistent counts or an unrepresentable result returns -1 without
changing the existing accounting.

A consumer with an existing llama.cpp/OpenAI-compatible model-list response
can pass its JSON to `libai_llama_models_decode()` without making a request.
It uses the same decoder as the live models operation and emits model IDs
in response order, preserving their UTF-8 bytes and multiplicity. Copy
callback text if keeping it beyond the callback. The corresponding Ollama
entry point remains `ide_ollama_tags_decode()`.


A consumer can collect either provider's model IDs using the caller-owned
`libai_model_list` helper, without allocating per callback:

    char storage[4096];
    libai_model_list_entry entries[64];
    libai_model_list list = libai_model_list_begin(storage, sizeof storage, entries, 64);
    if (libai_llama_models_decode(json, json_len, libai_model_list_sink, &list) != IDE_PROVIDER_OK)
        libai_model_list_reset(&list);

The same sink works with `ide_ollama_tags_decode()` and the explicit models
operation. Read entries with `libai_model_list_get()`, or restore a model
selection with `libai_model_list_find()` using the exact ID returned earlier.
The caller owns the buffers, and model views expire when they are reused.
Discard a partial list after any unsuccessful operation.

For a model-list response already in memory, a first offline decode can count
the exact entry and text-buffer requirements without copying IDs:

    libai_model_list_size needed = {0};
    if (libai_llama_models_decode(json, json_len, libai_model_list_measure, &needed) == IDE_PROVIDER_OK) {
        /* needed.entry_count entries; needed.text_bytes bytes including NULs */
    }

After applying the application's own allocation limits, collect the same
unchanged response with `libai_model_list_sink()`. Counting retains duplicate
IDs and UTF-8 byte lengths; an empty response needs zero storage. This pass
does not contact the provider or repeat a network operation.

After refreshing the model list in an interface, restore the previous exact ID
using `libai_model_list_select()` with `select_first=0`. It returns an exact
match or an explicitly unselected result. Pass `select_first=1` only if the
application intentionally opts into choosing the first advertised model when
the prior ID is missing. The selection status distinguishes that fallback
from a restored exact match, and an empty list never selects a model. Keep the
prior ID in independent storage before refreshing the list; the selected ID
is a borrowed view of the new list and expires when that list is refreshed.
This helper only chooses an interface selection: it does not send requests.

Use `libai_model_list_copy_id()` before refreshing a list to save the previous
selection in caller-owned storage independent of the list. A size query
(`NULL` storage with capacity zero) returns 1 and the required byte count
including NUL; an insufficient buffer also returns 1 without modifying it.
After a successful copy, the saved ID can restore the exact selection even if
the provider advertises the same model at a different index.

For a model picker with a filter field, `libai_model_list_search()` scans
existing IDs for a case-sensitive byte substring, starting at an inclusive
index. An empty query matches every row. It returns 1 for a match, 0 when
exhausted or -1 for invalid arguments. Continue from the matching index
plus one to retain server order and duplicate rows. UTF-8 bytes are matched
verbatim; locale-aware folding or display labels belong to the interface.
No selection is changed and no provider request is made.
For a filtered table, `libai_model_list_filter_count()` counts visible rows,
and `libai_model_list_filter_row()` maps a zero-based visible row back to
the original advertised index. Both use the same search semantics, so
duplicates remain separate and a UI can obtain the exact advertised model ID
with `libai_model_list_get()` without maintaining a separate mapping.

Use `libai_model_list_filter_index()` for the inverse operation when a
filter changes: it maps the actual selected advertised index back to the
visible row, or reports that the selection is hidden by the filter. It
does not change the selection; re-resolve the exact model ID after a
refresh before mapping its new index.

For tables rendering many rows, `libai_model_list_filter_indices()`
builds a caller-owned array of the original advertised indices in one
counting pass and one filling pass. A NULL array with zero capacity
queries the required number of entries and returns 1 when storage is
needed, or 0 for an empty result. Insufficient capacity leaves the
array unchanged; -1 denotes invalid arguments. Rebuild the map when the
query or model list changes.
This avoids repeated scans of the filtered list when rendering all rows.

Large pickers can instead use `libai_model_list_filter_page()` (feature
macro `LIBAI_HAVE_MODEL_LIST_FILTER_PAGE`) with a bounded caller-owned
map. Its offset is a zero-based **filtered** row, not an advertised index.
For example, request offset 100 and capacity 50; the function returns
up to 50 original advertised indices, the number written, and the total
matching row count, without allocating a full map. An empty/out-of-range
page or zero capacity succeeds with zero rows. The order and duplicates
remain unchanged; a page map can be passed to the existing mapped-row
helpers. Rebuild after the query or model list changes.

An interface can opt into alternative query modes with
`libai_model_list_query_search()` and `libai_model_list_query_page()`
(feature macro `LIBAI_HAVE_MODEL_LIST_QUERY`). Pass flags 0 for the
existing exact substring behavior, `LIBAI_MODEL_QUERY_ASCII_ICASE` to
fold ASCII A–Z only, and/or `LIBAI_MODEL_QUERY_PREFIX` to match at the
start of the advertised ID. For example, ASCII-folded prefix `LOC`
matches `local:latest` but not `vendor/local:latest`. Unknown flags
are rejected. UTF-8 bytes outside ASCII remain exact: this is not
locale-aware Unicode case folding. Query modes never rewrite model IDs,
alter exact selection or request provider data. Their bounded pages
preserve original indices, duplicate rows and provider order.

The optional query-map interface (`LIBAI_HAVE_MODEL_LIST_QUERY_MAP`)
combines these query modes with complete maps. Use
`libai_model_list_query_count()`, `libai_model_list_query_indices()`
or `libai_model_list_query_sorted_indices()` with the same flags.
Sorting remains exact byte order, even when matching folds ASCII.
Insufficient map capacity returns 1, reports the required row count
and leaves the supplied map unchanged. Duplicate IDs remain distinct;
selection continues to use exact advertised IDs. The original filter
and sorted-map APIs are equivalent to flags 0.

The optional `LIBAI_HAVE_MODEL_LIST_RANKED_INDICES` exposes
`libai_model_list_query_ranked_indices()` for an interactive picker:
exact matching IDs first, then remaining matching prefixes, then
interior matches. The same query flags apply (ASCII-only case folding
and optional prefix restriction). Preserve provider order and duplicate
IDs within each rank. An empty query retains the original order; capacity
queries and refusals follow the existing complete-map contract. The list
itself and exact model selection are unchanged. Use the existing mapped
row/selection functions on this map. The helper allocates nothing and
never sends a provider request.

**Česky:** Nová volitelná funkce seřadí výsledek výběru modelu podle
přesné shody, začátku a části názvu. Uvnitř skupiny ponechává pořadí
poskytovatele i duplicitní položky; prázdný dotaz pořadí nemění.
Při nedostatku místa se vrátí požadovaný počet položek bez změny
výstupu. Nemění ID, přesný výběr ani neposílá požadavek.

`LIBAI_HAVE_MODEL_LIST_RANKED_PAGE` adds
`libai_model_list_query_ranked_page()` for a paginated relevance-ordered
picker. It returns a bounded slice of the exact same ranked map, counts
all matching rows, and uses the caller's page-sized index buffer only.
The offset is a global ranked row; a zero-capacity count query or an
out-of-range page succeeds without writing indices. Invalid list/query
input does not change the supplied index buffer. Exact selection still
uses the advertised ID and original index; a page is not a full row map.

**Česky:** `libai_model_list_query_ranked_page()` umožní stránkování podle
relevance bez uložení celé mapy. Vrací původní indexy a celkový počet
shod, zachovává duplicity i pořadí uvnitř skupin. Offset je globální
řádek po seřazení podle relevance. Prázdná stránka je platná; neplatná
data nemění buffer indexů. Funkce neposílá požadavek poskytovateli.

`LIBAI_HAVE_MODEL_LIST_RANKED_NAVIGATION` exposes
`libai_model_list_query_ranked_row()` and `libai_model_list_query_ranked_index()`:
translate directly between a global relevance-ordered row and original
provider index without building a complete map. Hidden indices and rows
outside the page order return 0, invalid input returns -1, and the output
is SIZE_MAX unless found. `LIBAI_HAVE_MODEL_LIST_RANKED_SELECTION` adds
`libai_model_list_query_ranked_select()`; exact ID matching is byte-for-byte,
duplicates select the first matching row and optional fallback is the first
ranked row, not the first provider response. No fallback is automatic.

For a coordinated refresh, `LIBAI_HAVE_MODEL_LIST_REFRESH_RANKED_VIEW`
adds `libai_model_list_refresh_ranked_view()`. It decodes once into the
existing independent spare storage, publishes only the completed page,
preserves exact selection and global ranked position even outside that
page, retains equal ordered list storage, and leaves published outputs
unchanged on failure. All functions are additive, caller-owned, headless
and do not request provider data.

**Česky:** Nové funkce umožní přeložit globální řádek dle relevance na
původní index i naopak, zachovat přesné ID při výběru a obnovit seznam
a stránku v jedné transakci. Duplicity zůstávají, náhradní první
seřazená položka je možná jen výslovně. Bez kopie celé mapy, nové
závislosti či požadavku na poskytovatele.

For a paginated picker, `LIBAI_HAVE_MODEL_LIST_QUERY_NAVIGATION` exposes
`libai_model_list_query_row()` and `libai_model_list_query_index()` to
translate between a global filtered row and original provider index
without allocating a complete map. Use
`libai_model_list_query_select()`
(`LIBAI_HAVE_MODEL_LIST_QUERY_SELECTION`) to restore an exact prior ID
among visible rows and get its global row for scrolling to the right
page. It picks the first duplicate, does not fold the selected ID,
and falls back to the first visible model only when explicitly asked.
No selection means both indices are SIZE_MAX. Invalid input is rejected
before publishing a selection. The caller retains the original ID bytes
across refreshes and must rebuild views after the list or query changes.

For a small picker with optional alphabetical presentation,
`libai_model_list_sorted_indices()` builds the same map ordered by exact
ID bytes, shorter prefixes first and duplicates in original order.
It is locale-independent, preserves the underlying list, and uses no
extra storage beyond the map. Use the map itself for selection and rebuild
it when the list or filter changes.

Use `libai_model_list_mapped_row()` to restore the visible row of an exact
advertised index in either the sorted or provider-order map without
rerunning the filter. A hidden model is distinct from an invalid index,
and duplicate IDs stay independently selectable by index. Rebuild the map
and re-resolve the exact selected ID after refreshing the list.

Use `libai_model_list_select_mapped()` after rebuilding visible rows to
restore an exact saved ID and its row in one operation. An optional
fallback selects the first visible model, not the first hidden model in
provider order. Duplicate IDs select the first mapped match. Leave the
fallback disabled to keep a missing or filtered-out selection empty.

For a picker that intentionally shows each exact model ID only once,
`libai_model_list_unique_map()` compacts a caller-owned visible map in
place, keeping the first occurrence in the map's current order. The
provider response and duplicate IDs in the underlying list are retained.
The new map length determines the visible rows; use the mapped selection
helper to restore the saved ID after compaction.

To keep displaying the last completed model list while processing an
already received refresh response, initialize a second list using its own
text and entry buffers. Then call:

    char spare_storage[4096];
    libai_model_list_entry spare_entries[64];
    libai_model_list spare = libai_model_list_begin(
        spare_storage, sizeof spare_storage, spare_entries, 64);
    ide_provider_result result = libai_model_list_refresh(
        &list, &spare, libai_llama_models_decode, json, json_len);

The same function accepts `ide_ollama_tags_decode` for Ollama responses.
On success the two caller-owned buffer pairs exchange roles; the spare is
empty and reusable for the next refresh. On decoding failure (including
insufficient spare capacity), the current IDs, views and row maps are
unchanged and the spare is empty. Invalid helper arguments leave both
lists unchanged. The two buffer pairs and input response must be
disjoint. Size the spare using the measured response requirements if
necessary. Rebuild maps and restore an independently saved ID after a
successful refresh. This is purely an offline operation.

For periodic model-list updates that should not invalidate the UI
unnecessarily, use the optional stable refresh API
`libai_model_list_refresh_if_changed(&list, &spare, decoder, json, json_len,
&changed)`. On success with equal ordered ID bytes (including
duplicates), changed is zero and current pointers and row maps remain
valid. Reordering, additions, removals or changed IDs swap the buffers
and set changed to one. The spare still requires capacity for the
complete response. On decoding failure it is empty and the current list
is unchanged; invalid helper arguments leave both lists unchanged.
The original `libai_model_list_refresh()` still swaps on every success.

CMake regenerates the build-tree namespaced public-header copies on reconfigure. The generated inventory removes obsolete managed header copies after a source header disappears, preserving unrelated files in the build directory. The package qualification tests this against a separate source copy. Installed header contents, API and runtime dependencies are unchanged.

The installed pkg-config consumer test now preserves escaped argument
boundaries with Tcl rather than expanding compiler flags as unquoted shell
words. All four package qualification layouts are physically moved to a
prefix containing a space; the explicit archive, public headers,
pkg-config discovery and CMake consumers must still work. Tcl is used only
for test qualification, not as a library installation/runtime dependency.

The package qualification also builds an independent CMake project
using `add_subdirectory` and only the public `libai::libai` target,
checking namespaced headers, header version and linked API behavior.
It does not rely on an installed libai package or add a runtime
dependency. The embedding qualification leaves the parent's tests ON,
checks that its custom install remains isolated, builds a compile-only
CMake cross-configuration model, rejects an explicit request to run native
tests in that model, and verifies that the parent can opt into both the
libai test targets and the libai package install.

For a paginated picker that needs a consistent refresh, use
`libai_model_list_refresh_view()` (`LIBAI_HAVE_MODEL_LIST_REFRESH_VIEW`).
It decodes an already received response once into independent spare storage
and publishes the list, page indices, total visible rows and restored exact
selection together. The returned `libai_model_list_view.changed` refers only
to the ordered list bytes; changing a query can change the page without
changing that flag. Global `selected_row` can lie outside the current page;
a zero-capacity page still returns that selection. The underlying provider
order and duplicate IDs are preserved. A hidden or absent prior ID remains
unselected unless the first visible fallback is explicitly enabled.

If the response fails, the previously displayed list, indices and view stay
unchanged and spare is reset. Invalid arguments are rejected before invoking
the decoder. The previous ID and query may refer to current list bytes but
must not refer to spare storage. All output storage must be disjoint;
the caller must retain independent prior ID bytes if it needs the ID beyond
a changed refresh. No provider request, allocation or whole row map is
performed by this helper.

For a fixed-size picker that should remain on a valid page when the
catalog shrinks, the opt-in `LIBAI_HAVE_MODEL_LIST_PAGE_PLAN` helper
`libai_model_list_plan_page(total, capacity, requested_offset, selected_row,
follow_selected, &page)` computes aligned page geometry from already known
counts and global selection. `page.offset` is the actual first global row,
`page.number` is zero-based, `page.pages` is the number of pages, and
`page.written` is the number of display rows. `page.selected_in_page` is the
page-relative row or `SIZE_MAX` when the selected model is not on the page.
An offset beyond the final row clamps to the last page. If `follow_selected`
is explicitly enabled and a selection exists, its page is chosen instead;
this never changes the selected model or enables model fallback. A zero
capacity or empty result has offset and counts zero, with page number and
relative selection equal to `SIZE_MAX`. Invalid geometry, such as a selected
row beyond the catalog (other than the `SIZE_MAX` absent marker), leaves
the output unchanged.

`LIBAI_HAVE_MODEL_LIST_REFRESH_PAGED_VIEW` adds
`libai_model_list_refresh_paged_view()` and
`libai_model_list_refresh_ranked_paged_view()`. These are optional variants
of the existing offline refresh functions: decode once, restore the exact
prior ID according to the existing selection rules, then write only the
normalized viewport to the caller's page-sized index buffer. Pass the
previous display offset, an explicit `follow_selected` policy and a
`libai_model_list_paged_view` output. That result contains `view` (the
unchanged global-selection/list-change semantics) and `page` (the actual
viewport geometry). Both are published together with the indices on
success and remain unchanged on failure. Duplicate IDs and provider/rank
ordering are preserved, and all prior independent-storage and lifetime
rules still apply. The original refresh APIs continue to return an empty
page for out-of-range offsets. No complete index map, allocation, GUI
runtime or provider request is needed. The installed SDK consumer checks
the two new APIs using only installed headers and archive.

**Česky:** `libai_model_list_plan_page()` vypočítá z již známého počtu
viditelných modelů a globálního vybraného řádku platnou stránku. Při
zmenšení seznamu posune neplatný offset na poslední stránku. Výslovný
příznak `follow_selected` zobrazí stránku s již vybraným modelem, ale
model nevybírá ani nepovoluje náhradní výběr. Výsledek obsahuje skutečný
offset, číslo stránky od nuly, počet stránek, počet řádků a relativní
pozici výběru (nebo `SIZE_MAX`). Nové offline obnovovací funkce
`libai_model_list_refresh_paged_view()` a
`libai_model_list_refresh_ranked_paged_view()` sestaví stránku a výběr
současně z jediného dekódování. Při chybě zůstanou předchozí seznam,
mapa a výsledek beze změny. Starší funkce nadále vracejí prázdnou stránku
pro offset mimo rozsah; žádná změna jejich smlouvy. Bez další alokace,
požadavku na poskytovatele nebo závislosti na GUI.

The ranked variant accepts both offline decoders as well. If the decoded
ordered IDs are identical, using an Ollama rather than a llama.cpp response
does not by itself invalidate the current list storage. This compares only
the IDs, not provider identity, model capabilities, or response metadata:
applications must independently track the configured provider and decide
whether to retain a selection when changing providers.

**Česky:** Seřazené obnovení podporuje oba offline dekodéry. Stejná
posloupnost ID zachová současný seznam i při změně formátu odpovědi.
Knihovna tím však nepotvrzuje shodnou identitu poskytovatele ani schopnosti
modelu; rozhodnutí o zachování výběru při změně poskytovatele je na aplikaci.

### UTF-8 streaming compatibility

The bounded SSE decoder accepts a single optional UTF-8 byte-order mark at
the very beginning of the response, even across arbitrary HTTP chunks.
The mark is included in the existing total byte limit but not in an event
or its line payload. Later marks are not stripped; the normal field/data
semantics, exact completion marker and truncation checks still apply. The
public framing state layout and provider APIs are unchanged. Regressions
exercise every split and byte-at-a-time delivery plus the actual llama.cpp
provider through the isolated loopback HTTP fixture.

### Exact JSON request sizing

`LIBAI_HAVE_CHAT_REQUEST_MEASURE` indicates the common and provider-option
request builders support `out == NULL, cap == 0`. In that mode they perform
the same UTF-8/role/count and 1 MiB wire-size validation and return the exact
encoded byte length, excluding the terminating NUL. Escaped control bytes,
quotes, backslashes, punctuation and option objects are included. Allocate
`length + 1` before the normal encoding call. Invalid or oversized input
returns failure and zero length in either mode. This is a byte count, not a
model token estimate; no provider contact or allocation is involved in sizing.

The Ollama and llama.cpp adapters now measure before allocating the exact
request body and before allocating response scratch space. The latter adapter
accounts separately for its automatic streaming `include_usage` suffix,
returning the existing limit error if that suffix would overflow. Successful
wire bytes and completion semantics remain unchanged; response size and
transport behavior are unchanged.


### Explicit sampling preferences

`LIBAI_HAVE_SAMPLING_OPTIONS` adds a portable subset of optional
sampling values for both native Ollama and llama.cpp compatible chat:
temperature (0.000–2.000), top-p (0.000–1.000), top-k (positive int)
and a nonnegative seed fitting an int. Temperature and top-p use unsigned
thousandths, rather than locale-dependent floating-point conversion.
Only flags explicitly selected in `libai_sampling_options.enabled` are
serialized; unset flags preserve the server's own defaults even if a
value field is populated. In particular, enabled temperature or seed
zero differs from omitting the field.

For example, opt in to temperature 0.000 and seed 42, without changing
other sampling choices:

    libai_sampling_options sample = {
        .enabled = LIBAI_SAMPLING_TEMPERATURE | LIBAI_SAMPLING_SEED,
        .temperature_milli = 0, .seed = 42
    };

The additive `libai_ollama_provider_sampling()` and
`libai_llama_provider_sampling()` constructors borrow the explicit
transport, existing generation limits and sampling preferences in their
respective sampling config structs. `libai_ollama_request_sampling()`
and `libai_llama_request_sampling()` offer the same offline request
rendering and exact NULL/0 sizing. Ollama combines all enabled options
with `num_ctx`/`num_predict` in one options object; llama.cpp
uses top-level sampling fields alongside `max_tokens`. The ordinary
provider and generation constructors, public existing structs, request
defaults and response handling remain unchanged.

These are explicit common-range requests only, based on the
[Ollama native options](https://docs.ollama.com/modelfile) and
[llama.cpp server options](https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md).
A particular model or compatible endpoint may refuse or reinterpret a
preference; the library reports actual failures and never assumes
support, retries with different settings, or promises deterministic
output across models/backends. Invalid enabled values or unknown flags
fail before the chat/stream request. Model-list discovery remains
independent. No automatic request or change to server-global settings
is introduced.

**Česky:** Nové volitelné parametry omezují výběr tokenů (teplota,
top-p, top-k) a umožňují zadat seed. Maska určuje, které hodnoty se
skutečně odesílají; nevybrané parametry ponechávají výchozí hodnotu
serveru. Nulu lze explicitně odeslat, kde je povolena. Seed je požadavek
na poskytovatele, nikoli záruka shodného výstupu mezi zařízeními či
verzemi modelu. Původní API a jeho chování se nemění.

### Opt-in JSON-object responses

Applications that need machine-readable **data**, rather than ordinary
streaming text, can explicitly select `LIBAI_RESPONSE_JSON_OBJECT` when
`LIBAI_HAVE_JSON_OBJECT_RESPONSE` is available. The additive
`libai_ollama_provider_format()` and `libai_llama_provider_format()`
constructors borrow their respective `libai_ollama_format_config` or
`libai_llama_format_config` (transport, generation limits, sampling options
and format). For example:

    libai_llama_format_config cfg = {
        .transport = {.chat_url = configured_url, .timeout_ms = 30000},
        .generation = {.output_tokens = 4096},
        .format = LIBAI_RESPONSE_JSON_OBJECT
    };
    ide_provider provider = libai_llama_provider_format(&cfg);

An ordinary explicit `ide_provider_execute()` request still supplies the
model and messages; the caller must instruct the model about the desired
object contents. The adapter sends Ollama's `format: "json"` or llama.cpp's
`response_format: {"type":"json_object"}` as specified by their
[Ollama chat API](https://docs.ollama.com/capabilities/structured-outputs)
and [llama.cpp server](https://github.com/ggml-org/llama.cpp/blob/master/grammars/README.md).
The matching `libai_ollama_request_format()` and
`libai_llama_request_format()` functions preserve exact offline NULL/0
measurement and the 1 MiB request cap, including the format preference.
`LIBAI_RESPONSE_TEXT` is zero and preserves the existing wire and event
semantics exactly; invalid format values fail before inference. Model-list
operations do not depend on format preferences.

A successful JSON-object completion must contain exactly one complete
JSON object (surrounding JSON whitespace is allowed), with valid UTF-8,
syntax, no duplicate decoded member names at any nesting level, and the
existing 1 MiB and depth-32 limits plus at most 1024 parser tokens. The
separate `libai_json_object_validate()` helper checks already received
bytes without provider contact. It returns `PROTOCOL` for malformed,
wrong-shaped, duplicate-key, too-deep or too-many-token content; byte
limit and allocation errors remain distinguishable. Whitespace, member
order, literal escape sequences and all other original valid response
bytes are preserved; no JSON canonicalization is performed.

Both full and streaming transport validate before delivering **one**
`IDE_PROVIDER_CONTENT` event containing the object, followed on success
by `IDE_PROVIDER_DONE`. Even an apparently complete prefix is not
emitted before the server's real terminal completion. A failed, truncated,
cancelled, incomplete, duplicate, malformed or unsupported-tool response
must not yield successful structured data. As with ordinary text,
consumers must wait for success/DONE before retaining results; a sink
rejection or cancellation during delivery remains a failed operation.
The ordinary text mode continues to deliver incremental chunks; callers
wanting visible progressive output should select text. The usage contract,
including unknown counts and clearing usage on failure, is unchanged.

A server may not support or honor JSON mode. This is why the library
validates the completed content independently; it does not retry, strip
Markdown fences, infer a schema, treat object properties as instructions,
execute actions, or reinterpret arbitrary prose. A syntactically valid
object is not proof of application-specific correctness or authority.
The caller must validate semantic fields and make any decisions separately.

**Česky:** Nový volitelný režim vyžádá JSON objekt prostřednictvím
nativních rozhraní Ollama a llama.cpp. Knihovna zkontroluje dokončený
výsledek, zakáže duplicitní klíče a vrátí přesně původní platná data.
Při streamování v tomto režimu se text shromažďuje až do skutečného
ukončení odpovědi a předá se jako jediná událost CONTENT, poté DONE.
Chyba, neúplná odpověď ani neplatný objekt se nepovažují za dokončená
strukturovaná data. Režim TEXT zůstává výchozí. Obsah objektu není
příkaz k provedení akce; jeho význam i případná další rozhodnutí jsou
odpovědností volající aplikace. Není zavedeno žádné automatické provádění
příkazů, odvozování schématu či opakování požadavku.

### Explicit stop sequences

A caller can request a portable list of generation stop sequences when
`LIBAI_HAVE_STOP_SEQUENCES` is available. The list is ordinary text data,
not instructions interpreted by libai. For example:

    const ide_chat_text items[] = {{"\nEND", 4}, {"END OF RECORD", 13}};
    libai_llama_stop_config cfg = {
        .base = {
            .transport = {.chat_url = configured_url, .timeout_ms = 30000},
            .generation = {.output_tokens = 4096},
            .format = LIBAI_RESPONSE_TEXT
        },
        .stop = { .items = items, .count = 2 }
    };
    ide_provider provider = libai_llama_provider_stop(&cfg);

`libai_llama_stop_config` and `libai_ollama_stop_config` wrap the existing
format config (transport, generation, sampling and response format) and
borrow the `libai_stop_sequences` list. Keep the config, array and its
byte spans alive until the synchronous operation returns. The matching
`libai_llama_request_stop()` and `libai_ollama_request_stop()` serializers
perform the same exact offline NULL/0 sizing with the fully escaped
request and its existing 1 MiB cap. `libai_stop_sequences_valid()`
validates a proposed list without network access.

The local portable bound is four distinct sequences, each 1–256 UTF-8
bytes, with no embedded NUL, DEL or ASCII control bytes other than tab,
carriage return and newline. Count zero omits the preference even if
`items` is non-null, retaining normal provider defaults; it does not
request that configured model/server stop rules be removed. Nonempty
sequences are transmitted in caller order without trimming, case folding,
Unicode normalization or interpretation. Invalid preferences fail before
chat/stream contact; model-list operations are independent. The same
`stop` array is placed in Ollama's existing `options` object (see
[Ollama Options](https://github.com/ollama/ollama/blob/main/api/types.go))
and at the top level of the llama.cpp compatible chat request (see
[llama.cpp server](https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md)).

The remote provider decides whether and how to stop. Libai does not scan,
strip or truncate actual returned text, run actions, silently retry with
other preferences, or promise that a server supports the option. The
ordinary completion and token usage rules remain unchanged. When
combined with JSON-object mode, the complete returned object still must
pass strict validation; a stopping sequence that leaves incomplete JSON
cannot produce a successful structured completion. Existing constructors,
request serializers, byte-for-byte wire defaults, and streaming text
semantics are unchanged.

**Česky:** Volitelný seznam až čtyř různých ukončovacích sekvencí (každá
1–256 bajtů platného UTF-8) se předává jako data poskytovateli. Prázdný
seznam parametr neodesílá a zachovává výchozí nastavení serveru. Povolené
jsou tabulátor a nové řádky, nikoli NUL, DEL ani ostatní řídicí znaky ASCII.
Libai zachovává pořadí a přesné bajty, nevykonává akce a nijak samostatně
neořezává vrácenou odpověď. V režimu JSON objektu musí i po ukončení
odpovědi projít kompletní validace objektu. Původní API a výchozí chování
zůstávají beze změny.

### Compatible completion metadata

The llama.cpp-compatible chat decoder accepts an explicitly empty
`tool_calls` list as no tool calls, consistent with the native Ollama
adapter. The existing text-only restriction still rejects nonempty tool
lists, malformed types and actual function calls. A genuinely empty
streaming `delta` object with a null finish reason is a no-op, not an
answer or terminal event; unknown-field-only deltas remain invalid. A
valid finish reason and complete SSE `[DONE]` are still required.

The compatible response may also contain a nullable string `refusal`
field, as defined in the [completion schema](https://developers.openai.com/api/reference/resources/chat/subresources/completions/methods/create)
and [streaming schema](https://developers.openai.com/api/reference/resources/chat/subresources/completions/streaming-events).
Absent, null or empty refusal metadata does not change ordinary text
handling. A nonempty explicit refusal is reported as `IDE_PROVIDER_REMOTE`,
including a refusal-only response without visible content. Its text,
associated frame content and reasoning metadata are not copied into the
result. The ordinary streaming caller may already have received earlier
provisional content, which must be discarded when the operation fails;
JSON-object mode withholds all content until successful completion. No
DONE event or successful usage measurement is produced after the refusal.
Malformed refusal types remain protocol errors, not successful responses.
This changes no request bytes, public structures or symbols and does not
introduce tool handling, action execution, retries or fallback.

**Česky:** Kompatibilní rozhraní llama.cpp nyní považuje prázdný seznam
`tool_calls` za absenci volání nástrojů; skutečné volání se nadále odmítá.
Prázdný objekt `delta` bez ukončovacího důvodu je pouze prázdná průběžná
část, nikoli dokončení. Vždy je nutný platný konec odpovědi a značka
`[DONE]`. Neprázdné pole `refusal` znamená explicitní odmítnutí
poskytovatele (`IDE_PROVIDER_REMOTE`); jeho obsah ani související text
či metadata z tohoto rámce se nepředávají. Předchozí průběžný text je
při chybě nutné zahodit; režim JSON objektu čeká na úspěšné dokončení
celé odpovědi. Měření tokenů se při neúspěchu nepovažuje za platné.
Původní API, ABI i odesílané požadavky zůstávají beze změny.

### Cached input token measurements

When `LIBAI_HAVE_COMPLETION_CACHE_DETAILS` is available, a caller can request
optional provider-reported cached prompt tokens alongside ordinary measured
token totals without changing the existing request/output structures:

    libai_completion_details details;
    ide_provider_result result = libai_llama_execute_detailed(
        &cfg, &request, &details, sink, sink_context);
    size_t uncached;
    if (result == IDE_PROVIDER_OK &&
        libai_completion_uncached_input(&details, &uncached) == 0) {
        /* Both total and cached input were measured; uncached is exact. */
    }

The matching `libai_ollama_execute_detailed()` accepts the equivalent
native stop config. The synchronous per-call outputs require no shared
configuration output pointer. These functions support chat and stream
operations only and reset the details before dispatch; successful
completion publishes them after the sink accepts DONE. An existing
`request.usage` pointer remains optional and receives its ordinary totals.
The details include those same totals even without that pointer.
Both detailed outputs remain zero during callbacks, including DONE, and
are published only on successful return. The usage pointer may refer to
`details.usage`; a DONE callback that cancels cannot publish measurements.

Native Ollama supplies `prompt_eval_cached_count` alongside its total
`prompt_eval_count` in the terminal message (see [Ollama Metrics](
https://github.com/ollama/ollama/blob/main/api/types.go)).
The compatible llama.cpp adapter reads
`usage.prompt_tokens_details.cached_tokens` (see [llama.cpp usage](
https://github.com/ggml-org/llama.cpp/blob/master/tools/server/server-task.cpp)).
Detailed compatible streaming requests explicit usage, including when
the legacy usage pointer is absent. A measured cache-only usage chunk
is accepted; omitted or null fields do not erase earlier observations.
The total input count always includes cached tokens. No duration or
performance estimate is inferred. Missing/null is unknown; explicit
zero is known. Cache counts outside the total, malformed supplied
counts and contradictory final observations yield a protocol failure;
no successful details or DONE is published. Like ordinary streaming,
earlier visible text may be provisional; discard it after failure.
Structured mode remains atomic. The detailed frame decoders expose
per-frame observations, not a guarantee of successful completion.
The legacy entry points retain their previous wire and output behavior.

**Česky:** Nové volitelné rozhraní zapíše vedle celkového počtu vstupních
a výstupních tokenů také počet vstupních tokenů převzatých z cache,
pokud jej poskytovatel skutečně změří. Nula znamená známou nulu,
chybějící hodnota znamená neznámou hodnotu. Celkový počet vstupních
tokenů se nemění a zahrnuje i cache. Počet nezískaný z cache lze přesně
vypočítat jen při znalosti obou konzistentních hodnot. Při chybě se
výsledné měření nezveřejní. Oba výstupy zůstávají nulové až do
úspěšného návratu, i při události DONE. Ukazatel usage smí odkazovat
přímo na details.usage. Nové rozhraní nemění původní API ani
výchozí chování, nepředpovídá rychlost a nepřidává další síťové požadavky.

### Cache accounting across successful completions

`libai_cache_summary` is a zero-initialized, caller-owned, header-only
aggregate. Call `libai_cache_summary_add` once for each successful
completion. The ordinary usage summary is unchanged; cache coverage
and the coverage of **paired** input/cache observations are independent.
A measured zero increases coverage. A cache-only observation contributes
to cached totals but not the paired sums. Report partial uncached work
as `paired_input_tokens - paired_cached_tokens` with `paired_measured`
coverage; do not subtract unrelated total input and cache observations.
`libai_cache_summary_complete` exposes complete totals only when every
completion was measured for that field, and the ordinary uncached helper
then computes full-period uncached input only when both fields are known.
Merge only independent, non-overlapping periods. Invalid summaries,
contradictory counts and overflow leave the destination unchanged.
No request, provider format or exported library symbol changes.

**Česky:** `libai_cache_summary` odděluje součty a počet měření cache
od párových měření, která znají vstup i cache ve stejném dokončeném
požadavku. Známá nula se započítá do pokrytí; samotný údaj o cache
nezvyšuje pokrytí párových měření. Práci mimo cache u neúplných měření
lze uvádět pouze ze součtů párových hodnot a s jejich pokrytím.
Úplný součet se zveřejní jen při znalosti všech hodnot daného pole.
Neplatná data a přetečení nemění původní souhrn. Bez změny původního ABI
či dodatečných požadavků.

For presentation, the header-only `libai_cache_summary_report()` returns
only the paired token counts, their exact uncached difference and the
number of paired observations out of all completions. A complete period
has `complete=1`; measured zero input still has `measured_known=1`
but `ratio_known=0`. When `ratio_known=1`, display the exact cache
fraction as `cached_tokens / input_tokens`, not the fraction of cached
completions. This is a token-weighted fraction over paired observations,
not a forecast for the unmeasured completions. The helper does not round,
multiply counters or infer elapsed time. Invalid summaries clear the
report and return -1. No exported function or provider behavior changes.

**Česky:** `libai_cache_summary_report()` vrací párové součty, přesný
počet tokenů mimo cache a pokrytí všech dokončených požadavků. Při
známém nulovém vstupu je měření známé, ale podíl cache není definován.
Je-li známý, podíl odpovídá počtu tokenů cache dělenému počtem vstupních
tokenů pouze společně měřených požadavků. Nejde o odhad chybějících dat.

### Collect visible response text

`libai_text_capture` is an optional header-only, provider-independent
sink for synchronous chat and streaming calls. It copies each borrowed
CONTENT fragment into a caller-owned buffer, without allocating,
converting text, issuing requests or interpreting its content. The
capacity includes one terminating NUL. Length remains the exact byte
count, including any embedded NUL transmitted by the provider.

    char buffer[4096];
    libai_text_capture captured;
    ide_provider_text text;
    if (libai_text_capture_init(&captured, buffer, sizeof(buffer)) == 0) {
        ide_provider_result result = ide_provider_execute(
            &provider, &request, libai_text_capture_sink, &captured);
        if (libai_text_capture_finish(&captured, result, &text) == 0) {
            /* Use text.data and text.len until reset/reuse. */
        }
    }

The buffer and callback storage must not overlap. The helper is for
visible chat/stream content, not model-list events. A successful empty
completion returns a non-null view with zero length. Overflow, missing
or repeated DONE, or an unsuccessful provider return leaves no published
view; call `libai_text_capture_reset()` before reuse. The underlying
buffer is provisional until finish receives the real return result.
Do not use a partial response as a completed one.

**Česky:** Přenosný sběrač viditelného textu ukládá jednotlivé části
odpovědi do vlastního bufferu volajícího. Kapacita zahrnuje ukončovací
nulu; délka je přesný počet bajtů a zachovává i případné vnitřní nuly.
Nevytváří síťové požadavky ani neinterpretuje text. Výsledný pohled je
platný pouze po úspěšném návratu poskytovatele a jedné události DONE.
Při nedostatku kapacity nebo chybě není zveřejněn zkrácený výsledek;
před dalším použitím je nutná funkce reset.

### Live content and exact text metrics

`libai_text_capture_tee` lets a synchronous chat or stream use an
existing live display sink while retaining the final text with
`libai_text_capture`. Each accepted fragment reaches the observer once;
its return status is respected. Rejection by either sink prevents
publication of the captured view. The display is still provisional and
must handle an unsuccessful final provider result.

For a response size or line count, use `libai_text_meter` as a standalone
sink or as the tee observer. It retains no text and allocates nothing.

    libai_text_meter meter = {0};
    libai_text_capture_tee tee = {
        &captured, libai_text_meter_sink, &meter
    };
    ide_provider_result result = ide_provider_execute(
        &provider, &request, libai_text_capture_tee_sink, &tee);
    libai_text_metrics metrics;
    if (libai_text_capture_finish(&captured, result, &text) == 0 &&
        libai_text_meter_finish(&meter, result, &metrics) == 0) {
        /* text.len == metrics.bytes; both are actual observed bytes. */
    }

A CRLF pair contains one LF; a lone CR is not an LF. Lines count each
LF-terminated line plus the final nonempty unterminated line. A successful
empty response has zero lines. Metric results are independent of fragment
boundaries, work with multibyte text, and are neither Unicode character
counts, wrapped display rows nor token estimates. Reset both collectors
before the next operation. If another observer is desired, pass that sink
and its context in the tee instead of the meter.

**Česky:** Sběrač tee předává viditelné části existujícímu zobrazovacímu
callbacku a zároveň ukládá přesný text. Chyba kteréhokoli příjemce
znamená neúspěšný výsledek; zobrazované části zůstávají provizorní.
Samostatné měření počítá skutečné bajty a LF, bez uložení textu.
CRLF obsahuje jeden LF; řádky zahrnují i poslední neprázdný
neukončený řádek. Výsledky nejsou počty znaků, grafických řádků
ani odhady tokenů. Zveřejňují se pouze při úspěšném dokončení.

### One text output session (display, metrics and optional retained text)

To combine the preceding helpers, use `libai_text_output`. It keeps
metrics and optional final text in a single caller-owned operation and
allows an existing live display observer at the same time. No wrapper
owns or dispatches the provider.

    libai_text_output output;
    libai_text_output_result completed;
    char response[4096];
    if (libai_text_output_init(&output, response, sizeof(response),
                              display_sink, display_context) == 0) {
        ide_provider_result result = ide_provider_execute(
            &provider, &request, libai_text_output_sink, &output);
        if (libai_text_output_finish(&output, result, &completed) == 0) {
            /* completed.metrics.bytes == completed.text.len */
        }
    }

Pass NULL,0 instead of a buffer for metrics without storing text.
The observer itself is optional. A successful metrics-only operation
has `has_text=0`; a retained empty response has `has_text=1`
and a non-null zero-length view. A single finish publishes all requested
results together, only after DONE and a successful provider result.
If either collector or the observer refuses a fragment, the complete
result remains zero. Earlier display callbacks cannot be undone and
must still be treated as provisional. Call `libai_text_output_reset()`
before reuse; it preserves the buffer and observer configuration, but
the caller is responsible for resetting its observer state. The text
view expires on reset or buffer reuse.

**Česky:** Jednotný sběrač `libai_text_output` umožňuje zobrazovat
odpověď, měřit skutečné bajty a řádky a případně uložit celý text
v jedné operaci. Buffer i zobrazovací callback jsou volitelné.
Výsledky se zveřejní společně až při úspěšném dokončení. Známou
prázdnou uloženou odpověď odlišuje `has_text` od měření bez
ukládání. Při chybě není zveřejněna ani zkrácená odpověď ani
částečné měření. Dříve zobrazené části zůstávají provizorní.
Po resetu zůstává nastavení sběrače, nikoli výsledek minulé operace.

### Exact text metrics over completed responses

For session or reporting-period totals, initialize a caller-owned
`libai_text_summary` to zero and add each response once, passing the
actual finish status and metrics:

```c
libai_text_summary summary = {0};
/* output is an initialized libai_text_output, result is the real provider result. */
libai_text_output_result completed;
int status = libai_text_output_finish(&output, result, &completed);
if (libai_text_summary_add(&summary, status, &completed.metrics) == 0) {
    /* summary.completions, summary.bytes, summary.lines */
}
```

A completed empty response increments both completions and
empty_completions. A failed operation does not change the summary.
LF-terminated responses and LF bytes are counted separately; each
nonempty unterminated response contributes its final logical line.
The totals are not the metrics of concatenated text, display rows,
tokens, or a retained transcript. Merge disjoint reporting periods
using `libai_text_summary_merge()`; invalid or overflowing input
leaves the destination unchanged. No allocation or network access.

**Česky:** Vynulovaný `libai_text_summary` sčítá skutečné metriky
dokončených odpovědí. Funkce add přijímá přímo návratový kód finish,
takže neúspěšná operace se nezapočítá ani jako prázdná odpověď.
Úspěšná prázdná odpověď se počítá. Každý neprázdný neukončený text
přispěje vlastním posledním řádkem; nejde o délku spojeného textu
ani odhad tokenů. Samostatná období lze sloučit funkcí merge,
neplatný vstup ani přetečení cílovou strukturu nezmění.

### Unified reporting period

Use `libai_response_summary` when text and token/cache figures need to
refer to the same set of successful completed responses. Initialize it
to zero; add once with the actual text finish status, metrics and
provider-reported completion details. Pass zero-initialized details
when usage is unavailable (not measured zero). Text, token and cache
coverage are updated atomically; an invalid, failed or overflowing
addition or merge leaves both halves unchanged. Merge only disjoint
periods; self-merge is refused. The existing `text` and `cache` members
retain their original accounting semantics and reporting helpers.

**Česky:** `libai_response_summary` sjednocuje přesné textové metriky
a poskytovatelem vykázané tokeny a cache za shodné období. Neznámé
údaje se předávají vynulovanou strukturou detailů, nikoli odhadem.
Neúspěšné dokončení, neplatná data či přetečení nezmění ani jednu
část souhrnu. Slučovat lze pouze nepřekrývající se období; sloučení
struktury se sebou samou je odmítnuto.

### Accounting input validation

The low-level token totals, usage/cache summaries and unified response
summary reject unknown measurement flag bits consistently. Values for
unmeasured fields remain ignored; measured zero is still distinct.
Caller-owned text-meter state must describe possible byte/LF counts
and boolean flags before accepting any event (including DONE) or
publishing completed metrics. Invalid state requires reset, and
rejected accounting additions leave prior totals unchanged.

**Česky:** Všechny souhrny odmítají neznámé příznaky měření tokenů,
ale hodnoty neměřených polí ignorují. Počítadlo textu před každou
událostí a dokončením kontroluje platné příznaky a počty bajtů a LF.
Neplatný stav vyžaduje reset; odmítnuté přidání nezmění dosavadní souhrn.

Text capture validates the configured capacity, byte length, terminating
NUL and boolean lifecycle flags before accepting or publishing data.
A combined text-output session also requires the capture and meter byte
counts and lifecycle flags to agree before every event and finish.
Metrics-only sessions have no capture state. Invalid state cannot reach
the live observer or publish a completed result. Reset recovers a
configured session; invalid configuration requires initialization.
Backing storage must remain valid and caller-owned throughout the
operation, and embedded NUL bytes within content remain supported.

**Česky:** Zachycení textu kontroluje kapacitu, délku, ukončovací NUL
a logické příznaky. Kombinovaná relace kontroluje také soulad počtů
bajtů a stavových příznaků obou sběračů. Relace pouze s metrikami
nemá stav zachycení. Neplatný stav nepředá událost pozorovateli ani
nezveřejní výsledek; po opravě konfigurace je nutná inicializace,
jinak postačí reset. Vlastní buffer musí zůstat platný po celou
operaci. Vnitřní nulové bajty jsou nadále podporovány.

### Context observations and calibration periods

Context reports, append planning, session observations and calibration
use the same defined token measurement flags as usage summaries. Unknown
count fields remain ignored. Invalid flags return an error before a
session's runtime or usage is replaced; report and plan outputs are
cleared on rejection. Restored calibration periods must have at least
one measured text byte per sample (and no accumulated totals when
empty). `libai_context_calibration_merge()` combines independent periods
for the same model and comparable prompt format, preserving the summed
token/byte ratio rather than averaging per-period estimates. Empty
periods are the identity; invalid, self-merge or overflowing
input fails without changing either period. The caller must establish
model/format identity and avoid overlapping observations.

**Česky:** Přehled kontextu, plánování a kalibrace kontrolují stejné
příznaky měření tokenů jako ostatní souhrny. Neplatný příznak nezmění
stav relace ani pozorované runtime okno; odmítnuté výstupy se vynulují.
Obnovená kalibrace musí mít alespoň jeden bajt na vzorek, prázdná nesmí
obsahovat naměřené součty. `libai_context_calibration_merge()` slučuje
nezávislá období stejného modelu a srovnatelného formátu promptu, přičemž
zachovává vážený poměr tokenů k bajtům. Přetečení, neplatný stav či
sloučení se sebou nemění žádné období. Kontrola nepřekrývání a identity
modelu nebo formátu zůstává na volajícím.

### Optional Unicode scalar measurement

The existing byte and LF metrics are encoding-independent. For an
application that explicitly needs the number of Unicode scalar values,
`LIBAI_HAVE_UTF8_METRICS` provides a caller-owned `libai_utf8_meter`
with the same synchronous sink/finish/reset pattern. It validates strict
UTF-8 across arbitrary callback fragmentation, including a split inside
a multi-byte scalar. Byte/LF/line measurements are included in the result.
For instance, a combining accent counts separately from the preceding
letter; emoji sequences may count multiple scalars. This is not a
grapheme, glyph, display-width or model-token count. Embedded NUL is
allowed. Invalid UTF-8, an incomplete trailing scalar, a failed provider
operation or missing DONE publishes no measurements. Use this optional
sink or a `libai_text_output` observer only when rejecting malformed text
is appropriate; ordinary byte capture and metrics are unchanged.

`libai_utf8_summary_add()` and `libai_utf8_summary_merge()` aggregate
nonoverlapping successful responses with exact scalar and existing
text counts. Invalid results and overflowing totals leave the period
unchanged.

**Česky:** Volitelné počítadlo `libai_utf8_meter` kontroluje UTF-8
i při rozdělení vícebajtového znaku mezi fragmenty. Vedle bajtů a řádků
měří počet skalárních hodnot Unicode, nikoli grafémy, zobrazované znaky,
šířku nebo tokeny modelu. Nulový bajt je povolen; neúplná či neplatná
sekvence a neúspěšné dokončení nezveřejní žádný výsledek. Původní bajtové
měření zůstává stejné. Souhrny lze bezpečně přidávat a slučovat mezi
nepřekrývajícími se obdobími; při chybě nebo přetečení zůstává původní
souhrn nezměněn.

### Measuring and composing complete prompt fragments

`libai_context_measure_prompt()` remains a length-only, encoding-independent
measurement and never reads the content bytes. The additive
`libai_context_measure_prompt_utf8()` API reads and validates each complete
message as strict UTF-8 and reports ordinary byte/message totals plus
Unicode scalar totals, partitioned by system, user and assistant roles.
Empty messages and embedded NUL are supported. A partial scalar cannot
cross a message boundary. The result excludes role names, provider framing,
model IDs and JSON encoding; it is not a token estimate or grapheme count.

For efficient local prompt accounting, `libai_context_prompt_size_merge()`
and `libai_context_prompt_utf8_size_merge()` combine independent lists of
whole messages (for example, a premeasured system prompt, history and a new
user turn). They validate role partitions, reject overflow and self-merge
without changing either argument, and accept an empty list as identity.
The caller must avoid overlapping messages; aggregate metrics do not
establish order, content identity or provider request validity. The
existing public data structures and byte-only behavior are unchanged.

**Česky:** Původní `libai_context_measure_prompt()` nadále pouze sčítá
délky bez kontroly obsahu. Nová volitelná funkce
`libai_context_measure_prompt_utf8()` ověří každý celý text zprávy jako
UTF-8 a vypočte i počet skalárních hodnot Unicode, celkem a po rolích
system/user/assistant. Prázdné zprávy i vložený NUL jsou povoleny, znak
nesmí přesahovat hranici dvou zpráv. Měření nezahrnuje názvy rolí, model,
JSON ani obálku poskytovatele a neodhaduje tokeny. Obě slučovací funkce
umožňují opakovaně použít již změřené části promptu, například systémový
prompt a historii. Kontrolují součty rolí, přetečení a sloučení se sebou;
nezmění stav při chybě. Nepřekrývání zpráv zajišťuje volající.

### Immutable conversation snapshots / Neměnný snímek konverzace

`LIBAI_HAVE_CONVERSATION_SNAPSHOT` exposes
`libai_conversation_snapshot_measure()` and
`libai_conversation_snapshot_copy()` for an ordinary complete message list
already held by the application. This is separate from saving a single
completed response. Sizing validates each message as strict UTF-8, reports
exact content byte/message/scalar totals by role, and computes the required
count of `ide_provider_message` entries (`prompt.size.messages`) and
`storage_bytes` (content length plus one convenience NUL per message).
Metadata and representability of the complete storage requirement are
checked before reading content. This is not a token estimate or provider
request-limit check.

Use two independent writable caller-owned buffers for a snapshot: an entry
array and a text buffer. Each copied entry retains its original role,
position and explicit byte length, including empty messages and embedded
NUL. The source and both output buffers, output descriptor and optional
required output must be disjoint during copying. For example:

```c
libai_conversation_snapshot saved = {0};
libai_conversation_snapshot_size needed = {0};
ide_provider_message entries[32];
char storage[4096];
if (!libai_conversation_snapshot_measure(messages, count, &needed) &&
    needed.prompt.size.messages <= sizeof entries / sizeof entries[0] &&
    needed.storage_bytes <= sizeof storage &&
    libai_conversation_snapshot_copy(messages, count, entries,
        sizeof entries / sizeof entries[0], storage, sizeof storage,
        &saved, NULL) == LIBAI_CONVERSATION_SNAPSHOT_OK) {
    /* saved.messages is independent of subsequent edits to messages. */
}
```

NULL with zero capacity for either output buffer queries the requirement
without writing either buffer. For a nonempty result and insufficient
capacity, `LIBAI_CONVERSATION_SNAPSHOT_SHORT` reports both requirements;
`LIBAI_CONVERSATION_SNAPSHOT_INVALID` leaves those counts zero. Both
refusals preserve the previous descriptor and both destination buffers.
An empty snapshot succeeds without storage. Successful snapshots borrow
only their new buffers, which the caller must keep readable and unchanged
for the snapshot and any borrowed pages. Reusing the buffers on the next
successful copy ends that lifetime. No allocation, I/O, serialization or
provider calls are performed.

`LIBAI_HAVE_CONVERSATION_SNAPSHOT_PAGE` adds
`libai_conversation_snapshot_page()` for a read-only bounded message page.
It returns the actual global offset, original roles and exact text views,
local byte/message/scalar counts, and whether the end is reached. Offsets
past the end clamp to the message count; maximum zero yields an empty
page. A message is never split, nor is the transcript reordered. The
existing UTF-8 text-page iterator can be used on individual message
content for a byte-limited presentation. Page views borrow the saved
snapshot storage and output must be disjoint from it. Invalid arguments
leave the previous page unchanged. This API has no transport or GUI
runtime dependency; applications decide how to display or serialize the
snapshot independently.

**Česky:** `libai_conversation_snapshot_measure()` změří úplný již
existující seznam zpráv, ověří UTF-8 a vypočte potřebný počet položek i
bajtů (obsah plus jeden NUL na zprávu). Funkce
`libai_conversation_snapshot_copy()` vytvoří snímek do dvou samostatných
bufferů volajícího, přesně se zachováním pořadí, rolí, explicitních délek,
prázdných zpráv a vložených NUL. Při nedostatečném místě vrátí SHORT a
požadovanou velikost obou bufferů; při neplatném vstupu INVALID a nulové
požadavky. V obou případech zůstanou předchozí snímek i oba buffery beze
změny. Snímek nezávisí na dalších úpravách zdroje, jeho nové buffery
však musí po dobu všech pohledů zůstat neměnné a platné. Funkce
`libai_conversation_snapshot_page()` zpřístupní nejvýše zadaný počet
celých zpráv, skutečný globální offset, metriky po rolích a příznak konce.
Offset za koncem se omezí na počet zpráv, nulový limit vrátí prázdný
pohled. Bez alokace, požadavků na poskytovatele, síťové komunikace či
závislosti na GUI. Výsledek neodvozuje tokeny ani schopnosti poskytovatele.

### Complete text result / Úplný textový výsledek

`LIBAI_HAVE_TEXT_COMPLETION_EXECUTE` exposes `libai_text_completion_execute` for one explicitly requested chat or stream through the configured provider. It combines complete UTF-8 scalar counts, byte/line metrics, optional capture and provider-reported token counts. A live observer can receive provisional fragments; an incomplete or failed response publishes no final content or statistics. No retry or fallback is implicit. Unicode scalars are neither grapheme clusters nor model tokens.

`LIBAI_HAVE_TEXT_COMPLETION_EXECUTE` poskytuje `libai_text_completion_execute`: jeden explicitní požadavek na chat nebo stream přes zvoleného poskytovatele, společné konečné metriky UTF-8, volitelný text a tokeny hlášené poskytovatelem. Průběžný pozorovatel může získat dílčí fragmenty; při selhání se konečný obsah ani statistiky nezveřejní. Bez automatického opakování a záložního poskytovatele. Počet Unicode skalárů není počet grafémů ani modelových tokenů.

### Accounting for completed text / Účtování dokončených odpovědí

With `LIBAI_HAVE_TEXT_COMPLETION_SUMMARY`, applications can keep one
caller-owned `libai_text_completion_summary` for a local reporting period.
It records exactly the same successful responses in its `unicode` and
`usage` halves. For example, after the application's explicit request:

```c
libai_text_completion_summary period = {0};
/* output is initialized with libai_text_output_init(). */
libai_text_completion result;
ide_provider_result status =
    libai_text_completion_execute(provider, request, &output, &result);
if (status == IDE_PROVIDER_OK &&
    libai_text_completion_summary_add(&period, status, &result) != 0) {
    /* Keep the completion, but report failure to account for it. */
}
```

Record each completion once, before resetting the collector. Always pass the
actual return status; a zero-initialized result alone is not proof of success.
Neither text nor token values from failed responses are counted. The period
retains no borrowed text, and adding or merging a malformed or overflowing
result leaves both halves unchanged. An empty successful response still
counts as one completion. `libai_usage_summary_complete(&period.usage, ...)`
reports fully measured fields; partial totals and measured completion counts
remain available in the usage half. Merge only independent, nonoverlapping
periods with `libai_text_completion_summary_merge()`. No identity,
provider equality, token estimates, or request replay is inferred. Separate
periods by provider/model if those distinctions matter to the application.

**Česky:** `LIBAI_HAVE_TEXT_COMPLETION_SUMMARY` umožňuje aplikaci uchovávat
jeden vlastní, nulově inicializovaný `libai_text_completion_summary` za
zvolené období. Části `unicode` a `usage` počítají stejné úspěšně
dokončené odpovědi. Každý výsledek přidejte právě jednou, před resetem
kolektoru, a předejte skutečný návratový kód volání; samotná nulová struktura
nedokazuje úspěch. Neúspěšné odpovědi se nezapočtou, prázdná úspěšná odpověď
se počítá. Souhrn neukládá samotný text. Při neplatném vstupu či přetečení
zůstávají obě části beze změny. Úplné tokenové součty poskytuje
`libai_usage_summary_complete(&period.usage, ...)`, dílčí měření i jejich
pokrytí jsou dostupné v části `usage`. Slučujte pouze nepřekrývající se
období; identitu odpovědi, poskytovatele ani modelu knihovna neodvozuje a
žádný požadavek neopakuje.

### Retaining a completed response / Uchování dokončené odpovědi

`LIBAI_HAVE_TEXT_COMPLETION_SNAPSHOT` exposes `libai_text_completion_snapshot()`.
It copies a successfully captured response, exact metrics and reported token
counts into independent caller storage before the collector is reset. It
rechecks UTF-8 and length-delimited data (including embedded NUL) and returns
distinct statuses for unavailable capture, invalid completion and insufficient
capacity. A `NULL,0` buffer with an independent non-null destination queries
required bytes including NUL. Destination and buffer are unchanged on refusal;
all source and destination storage must be independent and valid while copying.
No request is sent. The result descriptor borrows the new buffer; the
caller owns its lifetime. Capture must have been enabled in the original
output collector. For a known successful capture, query and copy before
resetting the collector:

```c
/* status and completed are from the real libai_text_completion_execute(). */
libai_text_completion saved = {0};
size_t required = 0;
libai_text_snapshot_status query = libai_text_completion_snapshot(
    status, &completed, NULL, 0, &saved, &required);
char storage[4096];
if (query == LIBAI_TEXT_SNAPSHOT_SHORT && required <= sizeof storage &&
    libai_text_completion_snapshot(status, &completed, storage,
        sizeof storage, &saved, NULL) == LIBAI_TEXT_SNAPSHOT_OK) {
    /* saved.output.text.data points to storage, with explicit byte length.
     * Collector reset/reuse no longer invalidates it. */
}
```

The query returns `LIBAI_TEXT_SNAPSHOT_SHORT` for a valid capture because
the required capacity includes the NUL even for empty text.
`LIBAI_TEXT_SNAPSHOT_UNCAPTURED` means a successful metrics-only operation;
`LIBAI_TEXT_SNAPSHOT_INVALID` means invalid input. In both cases the
optional required size is zero. Keep the saved descriptor and its buffer
alive for as long as needed; it is not an allocated transcript and
does not measure or account for a response twice.

`libai_text_completion_snapshot()` umožňuje uchovat dokončenou zachycenou
odpověď v samostatném bufferu před resetem kolektoru, včetně přesných metrik
a hlášených tokenů. Ověří UTF-8 a data s explicitní délkou včetně vloženého NUL;
rozliší nezachycený text, neplatný výsledek a nedostatečnou kapacitu.
Voláním s `NULL,0` a samostatnou cílovou strukturou zjistíte počet bajtů
včetně závěrečného NUL. Při odmítnutí zůstanou cílová struktura i buffer
nezměněny; zdrojová a cílová úložiště musí být nezávislá a platná při
kopírování. Funkce neposílá žádný požadavek. Dotaz na kapacitu vrátí
`LIBAI_TEXT_SNAPSHOT_SHORT` i pro úspěšný prázdný text (potřebuje jeden
bajt pro NUL). `LIBAI_TEXT_SNAPSHOT_UNCAPTURED` označuje úspěšný výsledek
bez uloženého textu, `LIBAI_TEXT_SNAPSHOT_INVALID` neplatný vstup; v obou
případech je volitelná požadovaná velikost nulová. Výsledek odkazuje na
nový buffer, jehož životnost spravuje volající, takže reset kolektoru jej
nezneplatní. Nejde o automatickou kopii historie ani další zaúčtování.

### Optional Linux defensive qualification / Preventivní kontroly

The manual Linux defensive qualification workflow runs ordinary existing C
and Tcl tests and independent installed SDK consumers. A separate optimized
GCC build records each production stack frame and enforces a 16 KiB
initial per-frame budget, refuses missing or unbounded reports, and uses
stack protector, FORTIFY and hardened linking. Actual local GCC production
compilation recorded 108 frames, with a maximum of 2,256 bytes; the
ordinary hardened native and installed SDK checks also passed locally. GCC and Clang sanitizer
passes each use independent output and staging directories with ASan,
UBSan and leak detection. These are local fixtures, not a live-provider
or production security certification. A frame budget cannot bound an entire
recursive call chain; sanitizer findings and incomplete results must be
investigated without quietly disabling checks. The usual native workflows
remain unchanged.

**Česky:** Ručně spouštěné CI ověřuje běžné nativní testy a instalované SDK
s GCC/Clang, ochranou zásobníku, FORTIFY, ASan, UBSan a kontrolou úniků.
Výchozí limit 16 KiB je pro jeden rámec; nejde o důkaz celkové bezpečnosti
zásobníku ani o ověření skutečného poskytovatele.

### Measure an existing UTF-8 text view

`libai_utf8_measure()` validates and measures a complete caller-owned
`ide_provider_text` without any provider request or retained copy. Use
`LIBAI_HAVE_UTF8_MEASURE` to detect the additive header-only API. Empty
views are valid, input and result storage must be independent, and
refused results are zeroed. The streaming meter now counts scalars and
LF in a single traversal while keeping atomic event validation. Prompt
measurement and snapshot validation use this same helper. The strict
native tests (all Unicode scalar values and fragmentation positions,
plus existing ordinary accounting fixtures) and installed SDK consumer
passed locally; the hosted defensive lane is still pending.

**Česky:** `libai_utf8_measure()` změří již existující UTF-8 text bez
požadavku na poskytovatele a bez uchování kopie. Počet skalárů a LF se
měří jedním průchodem, společná funkce se používá při měření promptu i
ověření snapshotu. Vstup a výstup musejí být nezávislé; neplatná data
zanechají nulové metriky. Běžné nativní testy a instalované SDK prošly.

### Page a retained UTF-8 response / Stránkování uchované odpovědi

`LIBAI_HAVE_UTF8_PAGES` provides a borrowed, incremental byte-budgeted
view of a completed response. Initialize `libai_utf8_page_iterator` with
`libai_utf8_page_begin()` on any complete immutable UTF-8 byte view, for
example `saved.output.text` from a successful capture snapshot. The
initialization validates and measures the entire source once. Its
`total` field holds the exact full-text metrics. Use
`libai_utf8_page_next()` to advance through maximal nonempty pages whose
byte lengths do not exceed the supplied budget; no page splits a Unicode
scalar, or loses any byte, including NUL, BOM and CR/LF.

```c
libai_utf8_page_iterator pages;
libai_utf8_page page;
if (saved.output.has_text && !libai_utf8_page_begin(saved.output.text, &pages)) {
    while (libai_utf8_page_next(&pages, 4096, &page, NULL) == LIBAI_UTF8_PAGE_OK) {
        /* Display page.text.data with page.text.len, not as a C string.
         * page.byte_offset and page.scalar_offset locate it in the source. */
    }
}
```

Each page has exact local byte, scalar, LF and logical-line metrics, plus
its starting byte/scalar offsets and a flag for the final nonempty page.
Local page line counts must not be added as if each page were a separate
response: a logical line can continue across pages. The original source
metrics are in `pages.total`. The API does not infer grapheme boundaries,
visual rows or display widths, and does not normalize or interpret text.
No capture, new allocation, provider request or whole-response rescan is
needed for each additional page. The caller owns the source bytes and
must keep them readable and immutable for the iterator and its borrowed
page views; they expire with the original capture unless an independent
snapshot supplies their storage. An iterator's value can be copied to
retain a navigation position while its source is still unchanged.

For arbitrary small budgets, `LIBAI_UTF8_PAGE_SHORT` reports exactly the
byte width of the next scalar through the optional `required` output,
without advancing. Retry with at least that many bytes (a budget of four
or more always fits a scalar). Empty text and exhausted cursors return
`LIBAI_UTF8_PAGE_END`. SHORT, END and INVALID all leave the iterator and
page unchanged. Initialize again for a new source; invalid initialization
leaves the previous iterator unchanged. Output storage, including optional
`required`, must not overlap the iterator, page or source.

**Česky:** `libai_utf8_page_begin()` ověří úplný neměnný UTF-8 text a
změří jej jednou. Funkce `libai_utf8_page_next()` vrací postupné
neprázdné stránky do zadaného počtu bajtů; nikdy nerozdělí skalár ani
nevynechá bajt (včetně NUL, BOM a CR/LF). Obsah zůstává u volajícího;
stránky jsou pohledy s explicitní délkou, nikoli samostatné řetězce
ukončené NUL. Výsledek poskytuje počáteční bajtovou i skalárovou pozici,
místní metriky a příznak poslední stránky. Součtem místních řádků
nevzniká celkový počet řádků, protože řádek může pokračovat na další
stránce. Při malém limitu vrátí SHORT přesný počet bajtů potřebných pro
další skalár a nic neposune; END znamená prázdný text nebo konec.
Nevytváří kopii, nevolá poskytovatele ani nepotřebuje GUI. Text musí po
dobu pohledů zůstat neměnný; snapshot umožní používat stránky i po resetu
původního kolektoru.

The first full native qualification of the response-page API succeeded
on the six Unix-family lanes. Windows stopped at optimized GCC compilation
of the large-page test (`-Werror=maybe-uninitialized`) before executing it:
the iterator's initialization through an asserted successful `begin()` was
not inferred by the compiler. All new iterator and comparison-metric
fixtures now start with explicit zero state, including the installed
consumer. The asserted successful initialization, exact 1 MiB page counts,
metrics and unchanged-on-refusal checks remain mandatory. No production
API, warning flags, or assertion policy has changed. Local GCC compilation
with the same C17, warning and release optimization flags and native SDK
checks passed; a new native Windows result is required.

**Česky:** V první úplné kvalifikaci stránkování prošlo šest unixových
platforem. Nativní Windows skončily při optimalizovaném překladu nového
velkého testu s varováním `maybe-uninitialized` jako chybou. Testovací
iterátor, pomocné metriky a instalovaný spotřebitel mají nyní explicitní
nulovou inicializaci. Všechny aserce, přesné počty stránek a metrik,
kontroly odmítnutí i přísné varovné příznaky zůstaly zachovány. Místní
překlad GCC se stejnými příznaky a kontrola SDK prošly; nové nativní
ověření Windows je stále nutné.

One explicitly named qualification ref,
`tests/libai-defensive-qualification-20261231`, can run the new
instrumented lane before it is on the default branch. Ordinary draft
pushes and stable refs do not trigger this workflow; manual dispatch
remains available. The same candidate is also tested by the existing
ordinary native and package checks, without changing their scope.

The first hosted defensive result passed all ordinary GCC hardened and
GCC ASan/UBSan native tests, but Clang stopped during fixture compilation:
its string-concatenation warning treated an intentionally split UTF-8
literal in an array initializer as a possible missing comma. Both
corresponding model-name array fixtures now parenthesize the exact
concatenation, preserving the expected bytes and number of elements.
Warnings remain errors; no sanitizer or test is disabled. Hosted Clang
qualification must still complete.
