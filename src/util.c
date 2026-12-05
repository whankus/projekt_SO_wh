/*
 * util.c - drobne funkcje i tablice pomocnicze używane przez wszystkie programy.
 */
#include "common.h"

/* Nazwy klas do logów; indeks = enum car_class. */
const char *const CLASS_NAMES[NUM_CLASSES] = { "A", "B", "C", "D", "SUV", "VAN" };

/*
 * K1..K6 z tematu: łączna liczba aut danej klasy we wszystkich punktach
 * nie może przekroczyć tej wartości (A, B: 15; C, D: 10; SUV: 8; VAN: 4).
 */
const int CLASS_LIMIT[NUM_CLASSES] = { 15, 15, 10, 10, 8, 4 };

/* Ile osób mieści auto danej klasy (decyduje, czy grupa się zmieści). */
const int CLASS_SEATS[NUM_CLASSES] = { 4, 5, 5, 5, 5, 9 };
