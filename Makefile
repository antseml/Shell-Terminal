CC = gcc
CPPFLAGS = -D_POSIX_C_SOURCE=200809L
CFLAGS = -std=c11 -g -Wall -Wextra -Wpedantic -MMD -MP
OBJ = main.o lexer.o parser.o expand.o execute.o builtin.o jobs.o

shell: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^

-include $(OBJ:.o=.d)

.PHONY: clean
clean:
	rm -f shell *.o *.d tests/unit tests/unit.d tests/pty tests/pty.d

.PHONY: test
test: shell tests/unit
	./tests/unit
	sh tests/integration.sh

tests/unit: tests/unit.c lexer.o parser.o expand.o shell.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ tests/unit.c lexer.o parser.o expand.o

.PHONY: test-pty
test-pty: shell tests/pty
	./tests/pty

tests/pty: tests/pty.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $<
