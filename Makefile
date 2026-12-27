CC ?= cc
PYTHON ?= /usr/bin/python3
CFLAGS ?= -O2 -g
WARN = -std=c11 -Wall -Wextra -Wformat=2 -Wshadow -Wstrict-prototypes
CPPFLAGS += -D_GNU_SOURCE -Ibuild -Isrc
PREFIX ?= /usr
BIN = build/avaota-a1-monitor
COMMON = build/panel.o build/stats.o build/render.o

.PHONY: all clean install check deb
all: $(BIN)

build:
	mkdir -p $@

build/font.h: tools/font.py | build
	$(PYTHON) $< >$@.tmp
	mv $@.tmp $@

build/render.o: build/font.h
build/panel.o build/main.o: src/panel.h
build/stats.o: src/stats.h
build/%.o: src/%.c src/monitor.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -c $< -o $@

$(BIN): $(COMMON) build/main.o
	$(CC) $(CFLAGS) $(LDFLAGS) $^ -o $@

install: $(BIN)
	install -Dm755 $(BIN) $(DESTDIR)$(PREFIX)/bin/avaota-a1-monitor

clean:
	rm -rf build

# Run unit tests on the build machine even when the package is cross-built.
CC_FOR_BUILD ?= cc
TEST_CFLAGS ?= -O2 -g
build/tests: tests/test.c src/stats.c src/render.c src/panel.c $(wildcard src/*.h) build/font.h
	$(CC_FOR_BUILD) -D_GNU_SOURCE -Ibuild -Isrc $(TEST_CFLAGS) $(WARN) $(filter %.c,$^) -o $@

check: build/tests
	./build/tests

ARCH ?= arm64
deb:
	./tools/deb.sh $(ARCH)
