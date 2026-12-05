/*
 * error.c - implementacja modułu obsługi błędów (opis w error.h).
 */
#include "error.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Nazwa programu do komunikatów; domyślnie "?" zanim main() ją ustawi. */
static char g_progname[32] = "?";

void error_set_progname(const char *name)
{
    /* snprintf zamiast strcpy: nigdy nie wyjdziemy poza bufor. */
    snprintf(g_progname, sizeof(g_progname), "%s", name);
}

void warn_errno(const char *where)
{
    /*
     * Zapamiętujemy errno OD RAZU, bo snprintf() poniżej mógłby je
     * nadpisać, a wtedy perror() wypisałby zły powód błędu.
     */
    int saved = errno;
    char buf[160];
    snprintf(buf, sizeof(buf), "[%s:%d] %s", g_progname, (int)getpid(), where);
    errno = saved;
    perror(buf); /* perror dopisuje ": " + strerror(errno) */
}

void die(const char *where)
{
    warn_errno(where);
    exit(EXIT_FAILURE);
}

void die_msg(const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "[%s:%d] ", g_progname, (int)getpid());
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}

int parse_int(const char *text, const char *what, long min, long max, long *out)
{
    char *end = NULL;
    long value;

    if (text == NULL || *text == '\0') {
        fprintf(stderr, "Error: %s: empty value.\n", what);
        return -1;
    }

    /*
     * strtol ustawia errno tylko przy błędzie, więc trzeba je wyzerować
     * przed wywołaniem - inaczej zobaczylibyśmy stary błąd.
     */
    errno = 0;
    value = strtol(text, &end, 10);

    if (errno == ERANGE) {
        fprintf(stderr, "Error: %s: '%s' is out of range.\n", what, text);
        return -1;
    }
    if (end == text) { /* nie wczytano żadnej cyfry */
        fprintf(stderr, "Error: %s: '%s' is not a number.\n", what, text);
        return -1;
    }
    /* Dopuszczamy białe znaki na końcu (np. '\n' z fgets), nic wiecej. */
    while (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r')
        end++;
    if (*end != '\0') {
        fprintf(stderr, "Error: %s: '%s' contains extra characters.\n", what, text);
        return -1;
    }
    if (value < min || value > max) {
        fprintf(stderr, "Error: %s must be between %ld and %ld (got %ld).\n",
                what, min, max, value);
        return -1;
    }
    *out = value;
    return 0;
}
