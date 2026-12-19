/*
 * util.c - funkcje pomocnicze i tablice używane przez wszystkie programy.
 */
#include "util.h"
#include "error.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Nazwy klas do logów; indeks = enum car_class. */
const char *const CLASS_NAMES[NUM_CLASSES] = { "A", "B", "C", "D", "SUV", "VAN" };

/*
 * K1..K6 z tematu: łączna liczba aut danej klasy we wszystkich punktach
 * nie może przekroczyć tej wartości (A, B: 15; C, D: 10; SUV: 8; VAN: 4).
 */
const int CLASS_LIMIT[NUM_CLASSES] = { 15, 15, 10, 10, 8, 4 };

/* Ile osób mieści auto danej klasy (decyduje, czy grupa się zmieści). */
const int CLASS_SEATS[NUM_CLASSES] = { 4, 5, 5, 5, 5, 9 };

/* ------------------------------------------------------------------ */

int64_t now_ms(void)
{
    struct timespec ts;
    /*
     * CLOCK_MONOTONIC jest wspólny dla całego systemu, więc wszystkie
     * procesy liczą czas od tej samej chwili startu (st->start_ms).
     */
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == -1)
        die("clock_gettime");
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

double sim_hours(const struct shared_state *st)
{
    return (double)(now_ms() - st->start_ms) / st->ms_per_hour;
}

int sleep_sim_hours(const struct shared_state *st, double hours,
                    volatile sig_atomic_t *wake_flag)
{
    struct timespec req, rem;
    double ms = hours * st->ms_per_hour;

    if (ms <= 0)
        return 0;
    req.tv_sec = (time_t)(ms / 1000);
    req.tv_nsec = (long)((ms - (double)req.tv_sec * 1000) * 1000000);

    /*
     * nanosleep usypia proces w jądrze (nie zużywa CPU - to NIE jest
     * aktywne czekanie). Po przerwaniu sygnałem zwraca -1/EINTR i w `rem`
     * zostawia czas, który jeszcze został do przespania.
     */
    while (nanosleep(&req, &rem) == -1) {
        if (errno != EINTR)
            die("nanosleep");
        if (wake_flag != NULL && *wake_flag)
            return 1; /* sygnał "obudź się" (np. polecenie 3 Kierownika) */
        req = rem;    /* inny sygnał - śpimy pozostały czas */
    }
    return 0;
}

/* ------------------------------------------------------------------ */

void random_seed(unsigned int seed)
{
    srand(seed);
}

int rand_range(int lo, int hi)
{
    /* rand() % n ma minimalne obciążenie, ale do symulacji wystarcza. */
    return lo + rand() % (hi - lo + 1);
}

int chance(double percent)
{
    /* rand() / (RAND_MAX + 1.0) daje liczbę z [0, 1). */
    return (rand() / (RAND_MAX + 1.0)) * 100.0 < percent;
}

/* ------------------------------------------------------------------ */

void set_signal_handler(int sig, void (*handler)(int))
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handler;
    /* Na czas obsługi nie blokujemy dodatkowych sygnałów (handlery tylko ustawiają flagi). */
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* bez SA_RESTART - patrz komentarz w util.h */
    if (sigaction(sig, &sa, NULL) == -1)
        die("sigaction");
}

/* ------------------------------------------------------------------ */

const char *point_name(int point)
{
    static const char *const names[NUM_POINTS] = { "W1", "W2", "W3", "W4", "W5" };
    if (point < 0 || point >= NUM_POINTS)
        return "W?";
    return names[point];
}
