/*
 * error.h - własny moduł obsługi błędów i walidacji danych wejściowych.
 *
 * Wymaganie z wytycznych: każde wywołanie systemowe musi być sprawdzone,
 * a błąd zgłoszony przez perror()/errno. Żeby nie powtarzać tego samego
 * kodu w kilkudziesięciu miejscach, wszystko jest zebrane tutaj.
 */
#ifndef ERROR_H
#define ERROR_H

/*
 * Błąd krytyczny: wypisuje "[program:PID] gdzie: opis błędu z errno"
 * przez perror() i kończy proces kodem EXIT_FAILURE.
 * Używamy jej, gdy dalsze działanie procesu nie ma sensu
 * (np. nie udało się podłączyć pamięci dzielonej).
 */
void die(const char *where);

/*
 * Błąd niekrytyczny: tylko wypisuje komunikat przez perror(),
 * proces działa dalej (np. nieudane zapisanie jednej linii logu).
 */
void warn_errno(const char *where);

/*
 * Błąd logiczny (nie z wywołania systemowego, więc errno nie ma sensu):
 * wypisuje komunikat na stderr i kończy proces.
 */
void die_msg(const char *fmt, ...);

/*
 * Ustawia nazwę programu używaną w komunikatach błędów
 * (np. "manager", "employee W3"). Wywoływana na początku main().
 */
void error_set_progname(const char *name);

/*
 * Walidacja liczby całkowitej z tekstu (argument wywołania lub linia
 * wpisana przez użytkownika). Używa strtol() i sprawdza:
 *  - czy w ogóle jest liczba (np. "abc" -> błąd),
 *  - czy po liczbie nie ma śmieci (np. "12x" -> błąd),
 *  - czy nie było przepełnienia (errno == ERANGE),
 *  - czy wartość mieści się w przedziale [min, max].
 * Zwraca 0 gdy OK (wynik w *out), -1 gdy błąd (wtedy wypisuje
 * czytelny komunikat dla użytkownika, który zawiera nazwę parametru).
 */
int parse_int(const char *text, const char *what, long min, long max, long *out);

#endif
