CC ?= cc
AR ?= ar
CFLAGS ?= -O2
PKG_CONFIG ?= pkg-config
TCLSH ?= tclsh
PREFIX ?= /usr/local
OBJECTS = build/http.o build/provider.o build/chat_request.o build/json.o build/ndjson.o build/sse.o build/ollama_json.o build/ollama_request.o build/ollama_tags.o build/llama_json.o build/llama_provider.o
HEADERS = src/*.h Makefile
all: build/libai.a

build/libai.a: $(OBJECTS)
	rm -f $@
	$(AR) rcs $@ $(OBJECTS)

build/chat_request.o: src/chat_request.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/chat_request.c -o $@

build/http.o: src/http.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/http.c -o $@

build/json.o: src/json.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/json.c -o $@

build/llama_json.o: src/llama_json.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/llama_json.c -o $@

build/llama_provider.o: src/llama_provider.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/llama_provider.c -o $@

build/ndjson.o: src/ndjson.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/ndjson.c -o $@

build/ollama_json.o: src/ollama_json.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/ollama_json.c -o $@

build/ollama_request.o: src/ollama_request.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/ollama_request.c -o $@

build/ollama_tags.o: src/ollama_tags.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/ollama_tags.c -o $@

build/provider.o: src/provider.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/provider.c -o $@

build/sse.o: src/sse.c $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Wall -Wextra -Isrc `$(PKG_CONFIG) --cflags libcurl` -c src/sse.c -o $@

check: all
	@set -e; for src in tests/*.c; do \
	  name=`basename "$$src" .c`; bin="./build/test_$$name"; \
	  $(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -Isrc "$$src" build/libai.a $(LDFLAGS) `$(PKG_CONFIG) --libs libcurl` -o "$$bin"; \
	  case "$$name" in http|ollama_tags|ollama_chat|ollama_stream|llama_provider) $(TCLSH) tests/http_fixture.tcl "$$bin";; *) "$$bin";; esac; \
	  echo "PASS $$name"; \
	done

install: all
	mkdir -p "$(DESTDIR)$(PREFIX)/lib" "$(DESTDIR)$(PREFIX)/include/libai"
	cp build/libai.a "$(DESTDIR)$(PREFIX)/lib"/
	cp src/*.h "$(DESTDIR)$(PREFIX)/include/libai"/

# A staged consumer must not get its headers or archive from the source tree.
# Do not pass DESTDIR here: BSD make treats it as a compiler sysroot.
check-installed:
	test -n "$(INSTALLED_PREFIX)"
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -DLIBAI_TEST_INSTALLED_HEADERS -I"$(INSTALLED_PREFIX)/include" tests/public_api.c "$(INSTALLED_PREFIX)/lib/libai.a" $(LDFLAGS) `$(PKG_CONFIG) --libs libcurl` -o build/test_installed_public_api
	./build/test_installed_public_api

clean:
	rm -rf build
.PHONY: all check clean install check-installed
