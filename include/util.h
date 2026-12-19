/*
 * util.h - funkcje pomocnicze: czas symulacji, losowanie, sygnały.
 */
#ifndef UTIL_H
#define UTIL_H

#include "common.h"

#include <signal.h>
#include <stdint.h>

/* ---------------- czas ---------------- */

/* Aktualny czas w ms z zegara CLOCK_MONOTONIC (nie cofa się przy zmianie daty). */
int64_t now_ms(void);

/* Ile godzin symulacji minęło od startu (np. 7.5 = 07:30). */
double sim_hours(const struct shared_state *st);

/*
 * Śpi przez `hours` godzin symulacji (nanosleep). Jeśli sen przerwie
 * sygnał, a *wake_flag jest ustawiona (!= 0), kończy wcześniej i zwraca 1.
 * Jeśli sygnał przyszedł, ale flaga nie jest ustawiona - śpi dalej
 * przez pozostały czas. Zwraca 0, gdy przespał całość.
 * wake_flag może być NULL (wtedy zawsze śpi do końca).
 */
int sleep_sim_hours(const struct shared_state *st, double hours,
                    volatile sig_atomic_t *wake_flag);

/* ---------------- losowanie ---------------- */

/* Ustawia ziarno generatora rand() (każdy proces osobno). */
void random_seed(unsigned int seed);

/* Losowa liczba całkowita z przedziału [lo, hi] (włącznie). */
int rand_range(int lo, int hi);

/* Zwraca 1 z prawdopodobieństwem percent/100 (np. chance(2) = 2%). */
int chance(double percent);

/* ---------------- sygnały ---------------- */

/*
 * Instaluje funkcję obsługi sygnału przez sigaction() (lab 6).
 * Celowo BEZ flagi SA_RESTART: sygnał przerywa blokujące wywołania
 * (msgrcv, nanosleep, semop) z błędem EINTR, dzięki czemu proces
 * od razu "zauważa" polecenie Kierownika, zamiast spać dalej.
 */
void set_signal_handler(int sig, void (*handler)(int));

/* "W1".."W5" dla indeksu 0..4. */
const char *point_name(int point);

#endif
