CC ?= cc
CFLAGS ?= -O2 -std=c17 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS ?= -Iinclude
.PHONY: all test clean
all: build/libminidora-port.a
build:
	mkdir -p build
build/port.o: src/移植.c include/移植.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
build/libminidora-port.a: build/port.o
	$(AR) rcs $@ $<
build/port-test: tests/移植試験.c build/libminidora-port.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $^ -o $@
test: build/port-test
	./build/port-test
clean:
	rm -rf build
