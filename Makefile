LIBS:=
SRC:=
INCLUDES:=
INCLUDES+=-I src

LDFLAGS:=
CFLAGS?=-Wall -O2

include lib/.dep/config.mk

SRC+=src/cnfparse.c
SRC+=src/cnfparse_registry.c
EXAMPLE_SRCS:=$(wildcard examples/*.c)
EXAMPLES:=$(EXAMPLE_SRCS:.c=)

OBJ:=$(SRC:.c=.o)
OBJ:=$(OBJ:.cc=.o)

CFLAGS+=$(INCLUDES)

LDFLAGS+=$(CFLAGS)

TESTS:=
TESTS+=$(patsubst %.c,%,$(wildcard test/*.c))

.PHONY: default examples
default: examples README.md

examples: $(EXAMPLES)

.c.o:
	$(CC) $(CFLAGS) -c -o $@ $<

examples/%: examples/%.c $(OBJ)
	$(CC) $(CFLAGS) $^ -o $@

$(TESTS): $(OBJ) $(TESTS:=.c)
	$(CC) $@.c $(SRC) -I test $(CFLAGS) -o $@

.PHONY: tests
tests: $(TESTS) $(OBJ)
	for test in $(TESTS); do \
		set -e; \
		$$test ; \
	done

.PHONY: clean
clean:
	rm -rf $(OBJ) $(TESTS) $(EXAMPLES)

README.md: README.head.md src/cnfparse.h src/cnfparse_registry.h README.tail.md
	{ cat README.head.md; stddoc < src/cnfparse.h; stddoc < src/cnfparse_registry.h; cat README.tail.md; } > README.md
