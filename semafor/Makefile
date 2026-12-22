CC      ?= gcc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -Wall -Wextra -Wpedantic -Iinclude -pthread

EXAMPLES = examples/uretici_tuketici examples/yazici_surecler

all: libksem.a $(EXAMPLES)

libksem.a: src/ksem.o
	$(AR) rcs $@ $^

src/ksem.o: src/ksem.c include/ksem.h
	$(CC) $(CFLAGS) -c $< -o $@

examples/%: examples/%.c libksem.a
	$(CC) $(CFLAGS) $< libksem.a -o $@

tests/test_ksem: tests/test_ksem.c libksem.a
	$(CC) $(CFLAGS) $< libksem.a -o $@

test: tests/test_ksem
	./tests/test_ksem

clean:
	rm -f libksem.a src/*.o tests/test_ksem $(EXAMPLES)

.PHONY: all test clean
