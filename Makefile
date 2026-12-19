# Makefile - budowanie wszystkich programów symulacji wypożyczalni.
#
# make          - zbuduj wszystko (pliki wykonywalne w bin/)
# make clean    - usuń pliki pośrednie, programy i logi
# make run      - zbuduj i uruchom symulację z domyślnymi parametrami
# make test     - zbuduj i uruchom testy z katalogu tests/
#
# Każdy program to osobny plik wykonywalny, bo procesy są tworzone
# przez fork() + exec() (wymóg projektu), a exec() potrzebuje pliku.

CC      ?= gcc
CFLAGS  += -Wall -Wextra -std=gnu11 -O2 -Iinclude
LDFLAGS +=

# Moduły wspólne, linkowane do każdego programu.
COMMON_SRC := src/error.c src/util.c src/ipc.c
COMMON_OBJ := $(COMMON_SRC:src/%.c=build/%.o)

# Programy (każdy ma swój plik src/<nazwa>.c z funkcją main).
PROGRAMS := manager reservation cashier employee generator
BINS     := $(PROGRAMS:%=bin/%)

.PHONY: all clean run test ipc-clean

all: $(BINS)

# bin/X powstaje z build/X.o i modułów wspólnych.
bin/%: build/%.o $(COMMON_OBJ) | bin
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

# Każdy .o zależy od swojego .c i od wszystkich nagłówków
# (prosto i bezpiecznie: zmiana nagłówka = przebudowa wszystkiego).
build/%.o: src/%.c $(wildcard include/*.h) | build
	$(CC) $(CFLAGS) -c -o $@ $<

bin build logs:
	mkdir -p $@

# Pliki .o są potrzebne tylko w trakcie budowania.
.SECONDARY: $(COMMON_OBJ) $(PROGRAMS:%=build/%.o)

run: all | logs
	./bin/manager

test: all
	./tests/run_all.sh

# Awaryjne usunięcie obiektów IPC tego użytkownika (np. po kill -9 Kierownika).
# ipcs wypisuje tabelę, awk wybiera identyfikatory (kolumna 2) z naszym loginem,
# xargs wywołuje ipcrm dla każdego z nich.
ipc-clean:
	-ipcs -m | awk -v u="$$(whoami)" '$$3 == u { print $$2 }' | xargs -n1 ipcrm -m
	-ipcs -s | awk -v u="$$(whoami)" '$$3 == u { print $$2 }' | xargs -n1 ipcrm -s
	-ipcs -q | awk -v u="$$(whoami)" '$$3 == u { print $$2 }' | xargs -n1 ipcrm -q

clean:
	rm -rf build bin logs/*.log
