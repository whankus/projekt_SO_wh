/*
 * common.h - wspólne stałe i struktury danych całej symulacji wypożyczalni.
 *
 * Dołączają go wszystkie programy (manager, employee, reservation,
 * cashier, generator, client), więc wszystkie procesy "widzą"
 * pamięć dzieloną i komunikaty w dokładnie tym samym układzie bajtów.
 *
 * Słowniczek nazw (kod po angielsku, temat po polsku):
 *   manager     = Kierownik          employee  = Pracownik obsługi
 *   reservation = Rezerwacja         cashier   = Kasa
 *   client      = Klient             generator = proces tworzący klientów
 *   point       = punkt W1..W5       fleet     = flota samochodów
 */
#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>
#include <sys/types.h>

/* ------------------------------------------------------------------ */
/* Punkty wypożyczalni                                                */
/* ------------------------------------------------------------------ */

#define NUM_POINTS 5     /* W1, W2, W3, W4, W5 */
#define AIRPORT_POINT 4  /* indeks punktu W5 (lotnisko), liczymy od 0 */

/* ------------------------------------------------------------------ */
/* Klasy samochodów                                                   */
/* ------------------------------------------------------------------ */

/*
 * Klasy są uporządkowane od najniższej do najwyższej. Dzięki temu
 * "ta sama lub wyższa klasa" (zasada z rezerwacji) to po prostu
 * warunek: klasa_auta >= klasa_zamówiona.
 */
enum car_class {
    CLASS_A = 0, /* Mini: Fiat 500, Hyundai i10 */
    CLASS_B,     /* Małe/Miejskie: Toyota Yaris, Skoda Fabia */
    CLASS_C,     /* Kompakty: VW Golf, Toyota Corolla */
    CLASS_D,     /* Średnia/Wyższa (D/E, "premium"): Skoda Superb, Audi A6 */
    CLASS_SUV,   /* SUV/Crossover: Nissan Qashqai, Toyota Tucson */
    CLASS_VAN,   /* Vany/Busy 7-9 osób: Renault Trafic, Opel Movano */
    NUM_CLASSES
};

/* Maksymalna liczba aut jednej klasy w jednym punkcie (temat: 0..5). */
#define MAX_PER_POINT_CLASS 5

/* Górne ograniczenie liczby wszystkich aut (5 punktów * 6 klas * 5). */
#define MAX_CARS (NUM_POINTS * NUM_CLASSES * MAX_PER_POINT_CLASS)

/* Maksymalna liczebność grupy klientów (temat: do 9 osób). */
#define MAX_GROUP 9

/* Wiek minimalny kierowcy: 21 lat, dla aut premium (klasa D/E) 25 lat. */
#define MIN_AGE 21
#define MIN_AGE_PREMIUM 25
/* Minimalny staż prawa jazdy w miesiącach. */
#define MIN_LICENSE_MONTHS 12

/* Najdłuższy wynajem z rezerwacją: 23 h, bez rezerwacji: do 24 h. */
#define MAX_RENT_HOURS_RESERVED 23
#define MAX_RENT_HOURS 24

/* ------------------------------------------------------------------ */
/* Stan pojedynczego auta                                             */
/* ------------------------------------------------------------------ */

enum car_state {
    CAR_AVAILABLE = 0, /* stoi w punkcie, można wypożyczyć */
    CAR_RESERVED,      /* stoi w punkcie, zarezerwowane dla klienta (holder) */
    CAR_RENTED,        /* jeździ nim klient (holder) */
    CAR_CLEANING,      /* zwrócone, sprzątane do chwili ready_at_ms */
    CAR_DAMAGED        /* zwrócone uszkodzone: wyłączone do końca dnia */
};

struct car {
    int id;              /* numer auta, 0..n_cars-1 */
    int cls;             /* enum car_class */
    int point;           /* punkt, w którym stoi (lub z którego wyjechało) */
    int state;           /* enum car_state */
    pid_t holder;        /* PID klienta, który zarezerwował/wypożyczył; 0 = nikt */
    int64_t ready_at_ms; /* dla CAR_CLEANING: od kiedy auto jest znowu czyste */
};

/* ------------------------------------------------------------------ */
/* Statystyki symulacji (w pamięci dzielonej, chronione semaforem)    */
/* ------------------------------------------------------------------ */

struct stats {
    int clients_created;     /* ilu klientów (procesów) powstało */
    int clients_finished;    /* ilu klientów skończyło działanie */
    int reservations_made;   /* udane rezerwacje internetowe */
    int rentals;             /* wydane auta */
    int upgrades;            /* wydano auto wyższej klasy bez dopłaty */
    int rejected_documents;  /* klient nie spełnił wymogów (ok. 2%) */
    int no_car;              /* klient odszedł, bo nie było auta */
    int redirected;          /* klient przyjął propozycję innego punktu */
    int redirect_declined;   /* klient odrzucił propozycję (ok. 50%) */
    int returns;             /* zwrócone auta */
    int returned_damaged;    /* zwrócone uszkodzone */
    int returned_low_fuel;   /* zwrócone z niepełnym bakiem (ok. 5%) */
    int returns_redirected;  /* zwrot przekierowany, bo punkt zamknięty */
    long revenue;            /* przychód kasy w zł */
};

/* ------------------------------------------------------------------ */
/* Pamięć dzielona: wspólny stan całej wypożyczalni                   */
/* ------------------------------------------------------------------ */

struct shared_state {
    /* --- flota: dostęp TYLKO pod semaforem SEM_STATE --- */
    int n_cars;
    struct car cars[MAX_CARS];

    /* --- flagi sterowane przez Kierownika (sygnały 1, 2, 3) --- */
    int point_open[NUM_POINTS]; /* 1 = punkt otwarty, 0 = zamknięty (sygnał 1) */
    int reservations_enabled;   /* 1 = rezerwacje działają, 0 = wyłączone (sygnał 2) */
    int return_all;             /* 1 = wszyscy oddają auta natychmiast (sygnał 3) */
    int shutting_down;          /* 1 = symulacja się kończy */

    /* --- czas symulacji --- */
    int64_t start_ms;  /* chwila startu (zegar CLOCK_MONOTONIC, w ms) */
    int ms_per_hour;   /* ile ms rzeczywistych trwa 1 godzina symulacji */
    unsigned int seed; /* ziarno losowania podane Kierownikowi */
    int total_clients; /* ilu klientów ma utworzyć generator */

    /* --- PIDy procesów, żeby Kierownik wiedział, komu wysłać sygnał --- */
    pid_t manager_pid;
    pid_t reservation_pid;
    pid_t cashier_pid;
    pid_t generator_pid;
    pid_t employee_pid[NUM_POINTS];

    struct stats stats;
};

/* ------------------------------------------------------------------ */
/* Semafory (jeden zestaw System V, kolejne numery w zestawie)        */
/* ------------------------------------------------------------------ */

enum sem_index {
    SEM_STATE = 0,    /* mutex (wartość 1) na całą struct shared_state */
    SEM_LOG,          /* mutex (wartość 1) na plik z logami */
    SEM_CLIENT_SLOTS, /* licznik wolnych miejsc na procesy klientów */
    NUM_SEMS
};

/* ------------------------------------------------------------------ */
/* Kolejki komunikatów                                                */
/* ------------------------------------------------------------------ */

/*
 * Mamy dwie kolejki:
 *  1) kolejka PUNKTÓW: klient -> pracownik punktu i odpowiedzi do klienta.
 *     Prośba do pracownika punktu p ma mtype = p + 1 (1..5),
 *     odpowiedź do klienta ma mtype = PID klienta.
 *  2) kolejka USŁUG: pracownik/klient -> Rezerwacja lub Kasa.
 *     Prośba do Rezerwacji ma mtype = MTYPE_RESERVATION, do Kasy
 *     MTYPE_CASHIER, odpowiedź wraca z mtype = PID pytającego.
 *
 * PID procesu użytkownika nigdy nie wynosi 1..5 (1 to init/systemd,
 * nasze procesy mają duże PIDy), więc typy się nie pomylą.
 */
#define MTYPE_RESERVATION 1
#define MTYPE_CASHIER 2

/* Rodzaj komunikatu (pole kind). */
enum msg_kind {
    /* klient -> pracownik */
    MSG_RENT = 1,           /* chcę wypożyczyć auto */
    MSG_RETURN,             /* oddaję auto */
    /* klient/pracownik -> rezerwacja */
    MSG_RESERVE,            /* rezerwacja internetowa auta w danym punkcie */
    MSG_RESERVE_ELSEWHERE,  /* pracownik szuka auta w INNYM punkcie */
    /* pracownik -> kasa */
    MSG_DEPOSIT,            /* zablokuj kaucję przy wydaniu auta */
    MSG_SETTLE,             /* rozlicz zwrot (opłaty dodatkowe) */
    /* każdy -> pytający */
    MSG_REPLY,
    /* Kierownik -> pracownik/rezerwacja/kasa: zakończ pracę */
    MSG_SHUTDOWN
};

/* Wynik w odpowiedzi (pole result). */
enum msg_result {
    RES_OK = 0,           /* sukces (auto wydane / przyjęte / zarezerwowane) */
    RES_REJECTED,         /* klient nie spełnia wymogów kierowcy */
    RES_NO_CAR,           /* brak auta, klient odchodzi */
    RES_REDIRECT,         /* auto zarezerwowane w punkcie alt_point - idź tam */
    RES_CLOSED,           /* punkt zamknięty - idź do alt_point */
    RES_DISABLED,         /* rezerwacje wyłączone (sygnał 2) */
    RES_STOPPED           /* koniec wypożyczeń (sygnał 3 / koniec symulacji) */
};

/* Bity pola flags - cechy klienta i przebiegu wynajmu. */
#define FLAG_HAS_RESERVATION   0x001 /* klient ma rezerwację (ok. 80%) */
#define FLAG_FULL_INSURANCE    0x002 /* dokupił pełne ubezpieczenie (2%) */
#define FLAG_EXTRA_DRIVER      0x004 /* dodatkowy kierowca (1%) */
#define FLAG_ACCEPTS_REDIRECT  0x008 /* zgodzi się na inny punkt (ok. 50%) */
#define FLAG_OVER_KM           0x010 /* przekroczył limit km (10%) */
#define FLAG_LOW_FUEL          0x020 /* oddał z niepełnym bakiem (5%) */
#define FLAG_DAMAGED           0x040 /* oddał uszkodzone auto */
#define FLAG_PICKUP_AIRPORT    0x080 /* odebrał auto na lotnisku W5 */
#define FLAG_RETURN_AIRPORT    0x100 /* oddał auto na lotnisku W5 */

/*
 * Jeden format komunikatu dla wszystkich rodzajów rozmów.
 * Pierwsze pole MUSI być typu long (mtype) - tego wymaga msgsnd/msgrcv.
 * Do msgsnd/msgrcv podajemy rozmiar BEZ pola mtype (MSG_SIZE).
 */
struct message {
    long mtype;
    int kind;            /* enum msg_kind */
    pid_t sender;        /* PID nadawcy: na ten mtype przyjdzie odpowiedź */
    pid_t client_pid;    /* PID klienta, którego dotyczy sprawa */
    int client_id;       /* numer klienta (do logów) */
    int point;           /* punkt, którego dotyczy sprawa */
    int cls;             /* klasa zamówiona / wydana */
    int group;           /* liczba osób w grupie */
    int car_id;          /* numer auta (-1 = brak) */
    int result;          /* enum msg_result (w odpowiedziach) */
    int alt_point;       /* punkt alternatywny (przekierowanie) */
    int hours;           /* czas wynajmu w godzinach */
    int flags;           /* bity FLAG_* */
    int age;             /* wiek kierowcy */
    int license_months;  /* staż prawa jazdy w miesiącach */
    int has_card;        /* czy ma kartę kredytową na swoje nazwisko */
    int extra_km;        /* ile km ponad limit */
    long amount;         /* kwota w zł (kaucja / należność) */
};

#define MSG_SIZE (sizeof(struct message) - sizeof(long))

/* ------------------------------------------------------------------ */
/* Pomocnicze tablice opisowe (definicje w util.c)                    */
/* ------------------------------------------------------------------ */

extern const char *const CLASS_NAMES[NUM_CLASSES]; /* "A", "B", ..., "VAN" */
extern const int CLASS_LIMIT[NUM_CLASSES];         /* K1..K6 */
extern const int CLASS_SEATS[NUM_CLASSES];         /* liczba miejsc */

#endif
