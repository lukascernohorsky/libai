CC ?= cc
AR ?= ar
CFLAGS ?= -O2
PKG_CONFIG ?= pkg-config
TCLSH ?= tclsh
PREFIX ?= /usr/local
BUILD_DIR ?= build
INSTALLED_LIBDIR ?= lib
INSTALLED_INCLUDEDIR ?= include
OBJECTS = $(BUILD_DIR)/http.o $(BUILD_DIR)/provider.o $(BUILD_DIR)/chat_request.o $(BUILD_DIR)/json.o $(BUILD_DIR)/ndjson.o $(BUILD_DIR)/sse.o $(BUILD_DIR)/ollama_json.o $(BUILD_DIR)/ollama_request.o $(BUILD_DIR)/ollama_tags.o $(BUILD_DIR)/llama_json.o $(BUILD_DIR)/llama_provider.o
HEADERS = src/*.h Makefile
all: build-config
	@set -e; stamp="$(BUILD_DIR)/.source-inputs"; outputs="$(BUILD_DIR)/.build-outputs"; \
	  trap 'rm -f "$$outputs.verify"' 0; \
	  sh tools/build-inputs.sh > "$$stamp.pending"; \
	  if ! cmp -s "$$stamp.pending" "$$stamp" || \
	    ! sh tools/build-outputs.sh "$(BUILD_DIR)" > "$$outputs.verify" || \
	    ! cmp -s "$$outputs.verify" "$$outputs"; then \
	    rm -f $(OBJECTS) "$(BUILD_DIR)/libai.a" "$(BUILD_DIR)/libai.pc"; fi; \
	  rm -f "$$stamp" "$$outputs"
	$(MAKE) libai-build
	@set -e; stamp="$(BUILD_DIR)/.source-inputs"; outputs="$(BUILD_DIR)/.build-outputs"; \
	  trap 'rm -f "$$stamp.pending" "$$stamp.verify" "$$outputs.pending"' 0; \
	  sh tools/build-inputs.sh > "$$stamp.verify"; \
	  cmp -s "$$stamp.pending" "$$stamp.verify" || { \
	    echo "Build inputs changed during compilation; run make all again" >&2; exit 1; }; \
	  sh tools/build-outputs.sh "$(BUILD_DIR)" > "$$outputs.pending"; \
	  mv "$$outputs.pending" "$$outputs"; \
	  mv "$$stamp.pending" "$$stamp"

libai-build: $(BUILD_DIR)/libai.a $(BUILD_DIR)/libai.pc

# Record the effective build arguments, not just the source timestamps.
# Use the same shell word expansion as the compiler recipes. Update the
# stamp only when the configuration changes, preserving incremental builds.
# Invalidate the known objects before a recursive make inspects timestamps.
# This also works when BSD make or the filesystem has coarse timestamps.
build-config:
	mkdir -p "$(BUILD_DIR)"
	@set -e; stamp="$(BUILD_DIR)/.build-config"; trap 'rm -f "$$stamp.tmp"' 0; \
	  curl_version=$$($(PKG_CONFIG) --modversion libcurl); test -n "$$curl_version"; \
	  curl_cflags=$$($(PKG_CONFIG) --cflags libcurl); \
	  record() { key=$$1; shift; printf '%s\000%s\000' "$$key" "$$#"; \
	    for arg do printf '%s\000' "$$arg"; done; }; \
	  { record CC $(CC); record AR $(AR); record CPPFLAGS $(CPPFLAGS); \
	    record CFLAGS $(CFLAGS); record PKG_CONFIG $(PKG_CONFIG); \
	    record LIBCURL_VERSION "$$curl_version"; record LIBCURL_CFLAGS "$$curl_cflags"; \
	  } > "$$stamp.tmp"; \
	  if ! cmp -s "$$stamp.tmp" "$$stamp"; then \
	    rm -f $(OBJECTS) "$(BUILD_DIR)/libai.a"; mv "$$stamp.tmp" "$$stamp"; fi

# Version metadata derives from the same public header seen by consumers.
$(BUILD_DIR)/libai.pc: libai.pc.in src/version.h tools/api-version.awk Makefile
	mkdir -p "$(BUILD_DIR)"
	@set -e; version=$$(awk -f tools/api-version.awk src/version.h) || { \
	  echo "Invalid libai API version definitions" >&2; exit 1; }; \
	  sed -e "s/@LIBAI_VERSION@/$$version/" -e 's|@LIBAI_PC_PREFIX_REL@|../..|' \
	    -e 's|@LIBAI_INSTALL_LIBDIR@|lib|' -e 's|@LIBAI_INSTALL_INCLUDEDIR@|include|' libai.pc.in > "$@.tmp"; \
	  mv "$@.tmp" "$@"

$(BUILD_DIR)/libai.a: $(OBJECTS)
	rm -f "$@"
	$(AR) rcs "$@" $(OBJECTS)

$(BUILD_DIR)/chat_request.o: src/chat_request.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/chat_request.c -o "$@"

$(BUILD_DIR)/http.o: src/http.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/http.c -o "$@"

$(BUILD_DIR)/json.o: src/json.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/json.c -o "$@"

$(BUILD_DIR)/llama_json.o: src/llama_json.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/llama_json.c -o "$@"

$(BUILD_DIR)/llama_provider.o: src/llama_provider.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/llama_provider.c -o "$@"

$(BUILD_DIR)/ndjson.o: src/ndjson.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/ndjson.c -o "$@"

$(BUILD_DIR)/ollama_json.o: src/ollama_json.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/ollama_json.c -o "$@"

$(BUILD_DIR)/ollama_request.o: src/ollama_request.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/ollama_request.c -o "$@"

$(BUILD_DIR)/ollama_tags.o: src/ollama_tags.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/ollama_tags.c -o "$@"

$(BUILD_DIR)/provider.o: src/provider.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/provider.c -o "$@"

$(BUILD_DIR)/sse.o: src/sse.c $(HEADERS)
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc -c src/sse.c -o "$@"

check:
	$(TCLSH) ci/check-native-host.tcl
	$(MAKE) all
	@set -e; for src in tests/*.c; do \
	  name=`basename "$$src" .c`; bin="$(BUILD_DIR)/test_$$name"; \
	  flags=$$($(PKG_CONFIG) --cflags --libs libcurl); \
	  sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Isrc "$$src" "$(BUILD_DIR)/libai.a" $(LDFLAGS) -UNDEBUG -o "$$bin"; \
	  case "$$name" in http|ollama_tags|ollama_chat|ollama_stream|llama_provider) $(TCLSH) tests/http_fixture.tcl "$$bin";; *) "$$bin";; esac; \
	  echo "PASS $$name"; \
	done

install:
	@if test -z "$(DESTDIR)"; then $(MAKE) all; fi
	@test -f "$(BUILD_DIR)/libai.a" && test -f "$(BUILD_DIR)/libai.pc" || { \
	  echo "Build the library before staging an installation" >&2; exit 1; }
	@set -e; stamp="$(BUILD_DIR)/.source-inputs"; \
	  actual=$$(sh tools/build-inputs.sh); \
	  if ! test -s "$$stamp" || ! expected=$$(cat "$$stamp") || \
	    ! test "$$actual" = "$$expected"; then \
	    echo "Build inputs changed or are unrecorded; run make all without DESTDIR before staging" >&2; exit 1; fi
	@set -e; outputs="$(BUILD_DIR)/.build-outputs"; \
	  if ! test -s "$$outputs" || ! expected=$$(cat "$$outputs") || \
	    ! actual=$$(sh tools/build-outputs.sh "$(BUILD_DIR)") || \
	    ! test "$$actual" = "$$expected"; then \
	    echo "Build outputs changed or are unrecorded; run make all without DESTDIR before staging" >&2; exit 1; fi
	sh tools/check-installed-header-inventory.sh install "$(DESTDIR)$(PREFIX)/include/libai"
	mkdir -p "$(DESTDIR)$(PREFIX)/lib/pkgconfig" "$(DESTDIR)$(PREFIX)/include/libai" "$(DESTDIR)$(PREFIX)/share/doc/libai"
	cp "$(BUILD_DIR)/libai.a" "$(DESTDIR)$(PREFIX)/lib"/
	cp "$(BUILD_DIR)/libai.pc" "$(DESTDIR)$(PREFIX)/lib/pkgconfig"/
	cp src/*.h "$(DESTDIR)$(PREFIX)/include/libai"/
	cp LICENSE "$(DESTDIR)$(PREFIX)/share/doc/libai/LICENSE"

# A staged consumer must not get its headers or archive from the source tree.
# Do not pass DESTDIR here: BSD make treats it as a compiler sysroot.
check-installed:
	$(TCLSH) ci/check-native-host.tcl
	test -n "$(INSTALLED_PREFIX)"
	mkdir -p "$(BUILD_DIR)"
	set -e; flags=$$($(PKG_CONFIG) --cflags --libs libcurl); sh tools/run-with-pkg-flags.sh "$$flags" $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -DLIBAI_TEST_INSTALLED_HEADERS -I"$(INSTALLED_PREFIX)/$(INSTALLED_INCLUDEDIR)" tests/public_api.c "$(INSTALLED_PREFIX)/$(INSTALLED_LIBDIR)/libai.a" $(LDFLAGS) -UNDEBUG -o "$(BUILD_DIR)/test_installed_public_api"
	"$(BUILD_DIR)/test_installed_public_api"

# Verify all installed headers are self-contained and have effective
# include guards, without supplying the source tree as an include path.
check-installed-headers:
	$(TCLSH) ci/check-native-host.tcl
	test -n "$(INSTALLED_PREFIX)"
	sh tools/check-installed-header-inventory.sh verify "$(INSTALLED_PREFIX)/$(INSTALLED_INCLUDEDIR)/libai"
	@set -e; for src in src/*.h; do \
	  name=`basename "$$src"`; test -f "$(INSTALLED_PREFIX)/$(INSTALLED_INCLUDEDIR)/libai/$$name"; \
	  printf '#include <libai/%s>\n#include <libai/%s>\nint main(void) { return 0; }\n' "$$name" "$$name" | \
	    $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -I"$(INSTALLED_PREFIX)/$(INSTALLED_INCLUDEDIR)" -x c -fsyntax-only -; \
	  echo "PASS installed header $$name"; \
	done

# Also verify standard pkg-config discovery without source include paths or
# a manually specified archive. Select the staged package, not a system copy.
check-pkgconfig:
	$(TCLSH) ci/check-pkgconfig.tcl "$(INSTALLED_PREFIX)" "$(INSTALLED_LIBDIR)" "$(INSTALLED_INCLUDEDIR)" "$(BUILD_DIR)" $(PKG_CONFIG) -- $(CC) $(CPPFLAGS) $(CFLAGS) -- $(LDFLAGS)

clean:
	test -n "$(BUILD_DIR)"
	@set -e; for src in tests/*.c; do \
	  name=`basename "$$src" .c`; rm -f "$(BUILD_DIR)/test_$$name"; \
	done
	rm -f $(OBJECTS) "$(BUILD_DIR)/libai.a" "$(BUILD_DIR)/libai.pc" "$(BUILD_DIR)/libai.pc.tmp" "$(BUILD_DIR)/.build-config" "$(BUILD_DIR)/.build-config.tmp" "$(BUILD_DIR)/.source-inputs" "$(BUILD_DIR)/.source-inputs.pending" "$(BUILD_DIR)/.source-inputs.verify" "$(BUILD_DIR)/.build-outputs" "$(BUILD_DIR)/.build-outputs.pending" "$(BUILD_DIR)/.build-outputs.verify" "$(BUILD_DIR)/test_installed_public_api" "$(BUILD_DIR)/test_pkgconfig_public_api"
	@rmdir "$(BUILD_DIR)" 2>/dev/null || :
.PHONY: all libai-build build-config check clean install check-installed check-installed-headers check-pkgconfig
