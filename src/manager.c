/*
 * manager.c - proces Kierownik (proces główny symulacji).
 *
 * Etap 1: tylko wczytanie i walidacja parametrów uruchomienia.
 *
 * Użycie:
 *   ./bin/manager [-n klienci] [-c max_naraz] [-t ms_na_godzine] [-s ziarno]
 */
#include "common.h"
#include "error.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

/* Parametry symulacji z linii poleceń (z wartościami domyślnymi). */
struct config {
    long clients;     /* ilu klientów (procesów) ma przyjść w sumie */
    long max_active;  /* ile procesów klientów może istnieć naraz */
    long ms_per_hour; /* ile ms trwa jedna godzina symulacji */
    long seed;        /* ziarno losowania (ta sama wartość = ten sam przebieg floty) */
};

static void usage(const char *prog)
{
    fprintf(stderr,
            "Usage: %s [-n clients] [-c max_active] [-t ms_per_hour] [-s seed]\n"
            "  -n  total number of clients (1..10000, default 50)\n"
            "  -c  max client processes at once (1..200, default 50)\n"
            "  -t  real milliseconds per simulated hour (10..10000, default 100)\n"
            "  -s  random seed (0..2147483647, default: current time)\n",
            prog);
}

/*
 * Wczytuje opcje przez getopt() i sprawdza każdą wartość funkcją
 * parse_int() (zakresy jak w usage). Przy błędzie kończy program
 * z komunikatem - symulacja z błędnymi parametrami nie ma sensu.
 */
static void parse_args(int argc, char **argv, struct config *cfg)
{
    int opt;

    cfg->clients = 50;
    cfg->max_active = 50;
    cfg->ms_per_hour = 100;
    cfg->seed = (long)time(NULL);

    while ((opt = getopt(argc, argv, "n:c:t:s:h")) != -1) {
        int bad = 0;
        switch (opt) {
        case 'n': bad = parse_int(optarg, "-n clients", 1, 10000, &cfg->clients); break;
        case 'c': bad = parse_int(optarg, "-c max_active", 1, 200, &cfg->max_active); break;
        case 't': bad = parse_int(optarg, "-t ms_per_hour", 10, 10000, &cfg->ms_per_hour); break;
        case 's': bad = parse_int(optarg, "-s seed", 0, 2147483647L, &cfg->seed); break;
        case 'h': usage(argv[0]); exit(EXIT_SUCCESS);
        default:  bad = -1; break; /* nieznana opcja - getopt już wypisał komunikat */
        }
        if (bad) {
            usage(argv[0]);
            exit(EXIT_FAILURE);
        }
    }
    /* Argumenty bez opcji (np. "./manager 5") są błędem - nie zgadujemy, o co chodziło. */
    if (optind < argc) {
        fprintf(stderr, "Error: unexpected argument '%s'.\n", argv[optind]);
        usage(argv[0]);
        exit(EXIT_FAILURE);
    }
}

int main(int argc, char **argv)
{
    struct config cfg;

    error_set_progname("manager");
    parse_args(argc, argv, &cfg);

    printf("Car rental simulation: clients=%ld max_active=%ld ms_per_hour=%ld seed=%ld\n",
           cfg.clients, cfg.max_active, cfg.ms_per_hour, cfg.seed);
    return EXIT_SUCCESS;
}
