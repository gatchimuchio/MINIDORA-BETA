CC ?= cc
CFLAGS ?= -O2 -std=c17 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS ?= -Iinclude
.PHONY: all test clean
all: build/libminidora-port.a
build:
	mkdir -p build
build/port.o: src/移植.c include/移植.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/value.o: src/値.c include/値.h include/移植.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/state.o: src/状態.c src/観測施工.inc src/Unicode15-casefold.inc include/駆動.h include/状態.h include/値.h include/移植.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/libminidora-port.a: build/port.o build/value.o build/state.o
	$(AR) rcs $@ $^
build/port-test: tests/移植試験.c build/libminidora-port.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -o $@
build/value-test: tests/値試験.c build/libminidora-port.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -o $@
build/state-test: tests/状態試験.c build/libminidora-port.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -o $@
test: build/port-test build/value-test build/state-test
	./build/port-test
	./build/value-test
	./build/state-test
clean:
	rm -rf build
