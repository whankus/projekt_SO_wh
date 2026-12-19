/*
 * manager.c - proces KIEROWNIK (proces główny symulacji).
 *
 * Zadania:
 *  1. wczytuje i waliduje parametry,
 *  2. tworzy obiekty IPC i losuje flotę samochodów,
 *  3. uruchamia procesy fork() + exec(): Rezerwację, Kasę, 5 Pracowników
 *     obsługi (W1..W5) i generator Klientów,
 *  4. czeka na zakończenie procesów potomnych (waitpid),
 *  5. na koniec usuwa wszystkie obiekty IPC.
 *
 * Użycie:
 *   ./bin/manager [-n klienci] [-c max_naraz] [-t ms_na_godzine] [-s ziarno]
 *
 * Pseudokod:
 *   parse_args(); ipc_create(); init_fleet();
 *   uruchom: reservation, cashier, employee x5, generator   (fork + exec)
 *   dopóki żyją dzieci:
 *       pid = waitpid(-1)
 *       jeśli to generator (wszyscy klienci skończyli) -> wyślij MSG_SHUTDOWN do reszty
 *       jeśli dziecko zakończyło się błędem -> zatrzymanie awaryjne (SIGTERM do wszystkich)
 *   ipc_remove()
 */
#include "common.h"
#include "error.h"
#include "ipc.h"
#include "util.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/msg.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Parametry symulacji z linii poleceń (z wartościami domyślnymi). */
struct config {
    long clients;     /* ilu klientów (procesów) ma przyjść w sumie */
    long max_active;  /* ile procesów klientów może istnieć naraz */
    long ms_per_hour; /* ile ms trwa jedna godzina symulacji */
    long seed;        /* ziarno losowania (ta sama wartość = ta sama flota) */
};

/* Jeden proces potomny Kierownika. */
struct child {
    pid_t pid;     /* 0 = proces już się zakończył (albo nie powstał) */
    char name[24]; /* do komunikatów, np. "employee W2" */
};

/* Indeksy w tablicy dzieci: rezerwacja, kasa, 5 pracowników, generator. */
enum {
    CH_RESERVATION = 0,
    CH_CASHIER,
    CH_EMPLOYEE0,                         /* pracownik W1; W2..W5 to kolejne indeksy */
    CH_GENERATOR = CH_EMPLOYEE0 + NUM_POINTS,
    NUM_CHILDREN
};

/* ---- stan globalny (potrzebny także w funkcji obsługi sygnału) ---- */
static struct ipc_ids g_ids = { -1, -1, -1, -1 };
static struct shared_state *g_st = NULL;
static struct child g_children[NUM_CHILDREN];

/* Ustawiana w funkcji obsługi SIGINT/SIGTERM; sig_atomic_t = zapis atomowy. */
static volatile sig_atomic_t g_stop = 0;

/* ------------------------------------------------------------------ */
/* Parametry                                                          */
/* ------------------------------------------------------------------ */

static void usage(const char *prog)
{
    fprintf(stderr,
            "Usage: %s [-n clients] [-c max_active] [-t ms_per_hour] [-s seed]\n"
            "  -n  total number of clients (1..10000, default 50)\n"
            "  -c  max client processes at once (1..100, default 50)\n"
            "  -t  real milliseconds per simulated hour (10..10000, default 100)\n"
            "  -s  random seed (0..2147483647, default: current time)\n",
            prog);
}

/*
 * Wczytuje opcje przez getopt() i sprawdza każdą wartość funkcją
 * parse_int(). Przy błędzie kończy program z komunikatem - symulacja
 * z błędnymi parametrami nie ma sensu.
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
        /*
         * Górna granica 100 wynika z pojemności kolejki komunikatów
         * (patrz check_queue_capacity) i z limitu procesów użytkownika.
         */
        case 'c': bad = parse_int(optarg, "-c max_active", 1, 100, &cfg->max_active); break;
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

/*
 * Kolejka System V ma ograniczoną pojemność w bajtach (msg_qbytes,
 * na Linuksie domyślnie 16384). Gdy kolejka jest pełna, msgsnd() zasypia.
 * Gdyby zasnęła Rezerwacja wysyłająca odpowiedź, a kolejkę zapychały
 * prośby czekających klientów, nikt by jej nie opróżnił -> ZAKLESZCZENIE.
 * Każdy klient ma naraz najwyżej jeden komunikat w kolejce usług,
 * pracownicy po jednym, plus zapas - sprawdzamy, czy to się zmieści.
 */
static void check_queue_capacity(long max_active)
{
    struct msqid_ds info;
    size_t need = (size_t)(max_active + NUM_POINTS + 2) * MSG_SIZE;

    if (msgctl(g_ids.qid_service, IPC_STAT, &info) == -1) {
        warn_errno("msgctl(IPC_STAT)");
        return;
    }
    if (need > info.msg_qbytes) {
        fprintf(stderr, "Error: -c %ld needs %zu bytes in a message queue, system limit is %lu. "
                        "Use a smaller -c.\n",
                max_active, need, (unsigned long)info.msg_qbytes);
        ipc_remove(&g_ids);
        exit(EXIT_FAILURE);
    }
}

/* ------------------------------------------------------------------ */
/* Flota                                                              */
/* ------------------------------------------------------------------ */

/*
 * Losuje flotę: w każdym punkcie 0..5 aut każdej klasy, ale łącznie
 * w klasie nie więcej niż limit K (CLASS_LIMIT). Punkty dla danej klasy
 * odwiedzamy od losowego, żeby limit nie wyczerpywał się zawsze na W5.
 */
static void init_fleet(struct shared_state *st)
{
    int cls, i, n = 0;

    for (cls = 0; cls < NUM_CLASSES; cls++) {
        int left = CLASS_LIMIT[cls];
        int first = rand_range(0, NUM_POINTS - 1);
        for (i = 0; i < NUM_POINTS; i++) {
            int p = (first + i) % NUM_POINTS;
            int count = rand_range(0, MAX_PER_POINT_CLASS);
            if (count > left)
                count = left;
            left -= count;
            while (count-- > 0) {
                struct car *c = &st->cars[n];
                c->id = n;
                c->cls = cls;
                c->point = p;
                c->state = CAR_AVAILABLE;
                c->holder = 0;
                c->ready_at_ms = 0;
                n++;
            }
        }
    }
    st->n_cars = n;
}

/* Wypisuje tabelę: ile aut której klasy stoi w którym punkcie. */
static void print_fleet(const struct shared_state *st, const char *title)
{
    int table[NUM_POINTS][NUM_CLASSES];
    int p, k, i;

    memset(table, 0, sizeof(table));
    for (i = 0; i < st->n_cars; i++)
        table[st->cars[i].point][st->cars[i].cls]++;

    printf("%s (%d cars):\n     ", title, st->n_cars);
    for (k = 0; k < NUM_CLASSES; k++)
        printf("%5s", CLASS_NAMES[k]);
    printf("\n");
    for (p = 0; p < NUM_POINTS; p++) {
        printf("  %s ", point_name(p));
        for (k = 0; k < NUM_CLASSES; k++)
            printf("%5d", table[p][k]);
        printf("\n");
    }
}

/* ------------------------------------------------------------------ */
/* Procesy potomne                                                    */
/* ------------------------------------------------------------------ */

/*
 * Uruchamia program `prog` (plik obok pliku managera, np. bin/employee)
 * przez fork() + execv(). arg1 to opcjonalny argument (np. numer punktu).
 * new_group != 0: dziecko dostaje własną grupę procesów (setpgid), którą
 * odziedziczą jego dzieci - tak robimy z generatorem, żeby jednym
 * kill(-pgid, sig) wysłać sygnał do generatora i wszystkich klientów.
 */
static pid_t spawn(const char *bindir, const char *prog, const char *arg1, int new_group)
{
    char path[512];
    pid_t pid;

    snprintf(path, sizeof(path), "%s/%s", bindir, prog);

    /*
     * fflush PRZED fork(): fork kopiuje też bufor stdout. Bez tego tekst,
     * który jeszcze nie został wypisany, pojawiłby się dwa razy
     * (raz z rodzica, raz z dziecka).
     */
    fflush(stdout);

    pid = fork();
    if (pid == -1) {
        warn_errno("fork");
        return -1;
    }
    if (pid == 0) {
        /* ---- proces potomny ---- */
        char *args[3];
        args[0] = (char *)prog;
        args[1] = (char *)arg1; /* NULL, gdy brak argumentu - wtedy kończy listę */
        args[2] = NULL;
        if (new_group && setpgid(0, 0) == -1)
            die("setpgid(child)");
        execv(path, args);
        /* exec wraca TYLKO przy błędzie (np. brak pliku). */
        warn_errno(path);
        _exit(127); /* _exit: bez opróżniania skopiowanych buforów rodzica */
    }
    /*
     * setpgid także u rodzica: nie wiadomo, który proces pierwszy dostanie
     * procesor, a Kierownik może chcieć wysłać sygnał do grupy od razu.
     * EACCES = dziecko już wykonało exec (wtedy grupę ustawiło samo).
     */
    if (new_group && setpgid(pid, pid) == -1 && errno != EACCES)
        warn_errno("setpgid(parent)");
    return pid;
}

/*
 * Funkcja obsługi SIGINT (Ctrl+C) i SIGTERM: zatrzymanie awaryjne.
 * Wolno tu wołać tylko funkcje async-signal-safe - kill() do nich należy
 * (printf NIE). SIGTERM rozsyłamy od razu z handlera, a nie w pętli
 * głównej, żeby nie było wyścigu "flaga ustawiona tuż przed zaśnięciem
 * w waitpid()" - wtedy Kierownik czekałby w nieskończoność.
 */
static void on_stop_signal(int sig)
{
    int i;
    (void)sig;
    g_stop = 1;
    if (g_st != NULL)
        g_st->shutting_down = 1;
    for (i = 0; i < NUM_CHILDREN; i++) {
        pid_t pid = g_children[i].pid;
        if (pid <= 0)
            continue; /* proces nie istnieje */
        if (i == CH_GENERATOR)
            kill(-pid, SIGTERM); /* minus = cała grupa: generator + klienci */
        else
            kill(pid, SIGTERM);
    }
}

/*
 * Normalne zakończenie: każdy proces usługowy dostaje komunikat
 * MSG_SHUTDOWN na "swój" typ. Komunikat (a nie sygnał) jest pewniejszy:
 * czeka w kolejce, nawet jeśli proces akurat obsługuje kogoś innego,
 * więc nie może się "zgubić".
 */
static void send_shutdown_messages(void)
{
    struct message m;
    int p;

    memset(&m, 0, sizeof(m));
    m.kind = MSG_SHUTDOWN;
    m.sender = getpid();

    for (p = 0; p < NUM_POINTS; p++) {
        m.mtype = p + 1; /* pracownik punktu p czyta typ p + 1 */
        msg_send(g_ids.qid_points, &m);
    }
    m.mtype = MTYPE_RESERVATION;
    msg_send(g_ids.qid_service, &m);
    m.mtype = MTYPE_CASHIER;
    msg_send(g_ids.qid_service, &m);
}

/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    struct config cfg;
    char bindir[512];
    char *slash;
    char point_arg[NUM_POINTS][4];
    int alive = 0, i, failed = 0;

    error_set_progname("manager");
    parse_args(argc, argv, &cfg);

    /* Programy potomne leżą w tym samym katalogu co manager (np. ./bin). */
    snprintf(bindir, sizeof(bindir), "%s", argv[0]);
    slash = strrchr(bindir, '/');
    if (slash != NULL)
        *slash = '\0';
    else
        snprintf(bindir, sizeof(bindir), ".");

    /* --- IPC --- */
    ipc_create(&g_ids, (int)cfg.max_active);
    check_queue_capacity(cfg.max_active);
    g_st = shm_attach(g_ids.shmid);

    /* --- stan początkowy (dzieci jeszcze nie ma, więc semafor niepotrzebny) --- */
    memset(g_st, 0, sizeof(*g_st));
    random_seed((unsigned int)cfg.seed);
    init_fleet(g_st);
    for (i = 0; i < NUM_POINTS; i++)
        g_st->point_open[i] = 1;
    g_st->reservations_enabled = 1;
    g_st->start_ms = now_ms();
    g_st->ms_per_hour = (int)cfg.ms_per_hour;
    g_st->seed = (unsigned int)cfg.seed;
    g_st->total_clients = (int)cfg.clients;
    g_st->manager_pid = getpid();

    printf("Car rental simulation: clients=%ld max_active=%ld ms_per_hour=%ld seed=%ld\n",
           cfg.clients, cfg.max_active, cfg.ms_per_hour, cfg.seed);
    print_fleet(g_st, "Initial fleet");

    /*
     * Obsługa sygnałów ustawiona PRZED fork(): gdyby Ctrl+C przyszedł
     * w trakcie uruchamiania, i tak posprzątamy. Dzieci po exec() wracają
     * do domyślnej obsługi (exec kasuje funkcje obsługi sygnałów).
     */
    set_signal_handler(SIGINT, on_stop_signal);
    set_signal_handler(SIGTERM, on_stop_signal);

    /* --- fork + exec procesów --- */
    snprintf(g_children[CH_RESERVATION].name, sizeof(g_children[0].name), "reservation");
    snprintf(g_children[CH_CASHIER].name, sizeof(g_children[0].name), "cashier");
    snprintf(g_children[CH_GENERATOR].name, sizeof(g_children[0].name), "generator");

    g_children[CH_RESERVATION].pid = spawn(bindir, "reservation", NULL, 0);
    g_children[CH_CASHIER].pid = spawn(bindir, "cashier", NULL, 0);
    for (i = 0; i < NUM_POINTS; i++) {
        snprintf(point_arg[i], sizeof(point_arg[i]), "%d", i + 1); /* "1".."5" */
        snprintf(g_children[CH_EMPLOYEE0 + i].name, sizeof(g_children[0].name),
                 "employee %s", point_name(i));
        g_children[CH_EMPLOYEE0 + i].pid = spawn(bindir, "employee", point_arg[i], 0);
    }
    g_children[CH_GENERATOR].pid = spawn(bindir, "generator", NULL, 1);

    /* PIDy do pamięci dzielonej - Kierownik i inne procesy wiedzą, kto jest kim. */
    sem_lock(g_ids.semid, SEM_STATE);
    g_st->reservation_pid = g_children[CH_RESERVATION].pid;
    g_st->cashier_pid = g_children[CH_CASHIER].pid;
    g_st->generator_pid = g_children[CH_GENERATOR].pid;
    for (i = 0; i < NUM_POINTS; i++)
        g_st->employee_pid[i] = g_children[CH_EMPLOYEE0 + i].pid;
    sem_unlock(g_ids.semid, SEM_STATE);

    for (i = 0; i < NUM_CHILDREN; i++) {
        if (g_children[i].pid > 0)
            alive++;
        else
            failed = 1; /* fork się nie udał */
    }
    if (failed) {
        printf("manager: could not start all processes - stopping\n");
        on_stop_signal(SIGTERM);
    }

    /* --- czekamy na zakończenie dzieci --- */
    while (alive > 0) {
        int status;
        pid_t pid = waitpid(-1, &status, 0); /* blokująco - bez aktywnego czekania */

        if (pid == -1) {
            if (errno == EINTR)
                continue; /* przerwał sygnał (np. Ctrl+C) - handler już rozesłał SIGTERM */
            if (errno == ECHILD)
                break;    /* nie ma już żadnych dzieci */
            die("waitpid");
        }

        for (i = 0; i < NUM_CHILDREN; i++)
            if (g_children[i].pid == pid)
                break;
        if (i == NUM_CHILDREN)
            continue; /* nie nasze dziecko (nie powinno się zdarzyć) */
        g_children[i].pid = 0; /* już nie istnieje - nie wysyłamy mu sygnałów */
        alive--;

        if (WIFEXITED(status))
            printf("manager: %s (pid %d) finished, exit code %d\n",
                   g_children[i].name, (int)pid, WEXITSTATUS(status));
        else if (WIFSIGNALED(status))
            printf("manager: %s (pid %d) killed by signal %d\n",
                   g_children[i].name, (int)pid, WTERMSIG(status));

        /* Błąd któregoś procesu = dalsza symulacja nie ma sensu. */
        if (!g_stop && !(WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
            printf("manager: %s failed - emergency stop\n", g_children[i].name);
            failed = 1;
            on_stop_signal(SIGTERM);
        }
        /* Generator kończy się, gdy wszyscy klienci skończyli -> zamykamy wypożyczalnię. */
        if (i == CH_GENERATOR && !g_stop) {
            printf("manager: all clients finished - closing the rental\n");
            g_st->shutting_down = 1;
            send_shutdown_messages();
        }
    }

    /* --- sprzątanie --- */
    printf("manager: removing IPC objects\n");
    shm_detach(g_st);
    g_st = NULL;
    ipc_remove(&g_ids);
    return (failed || g_stop) ? EXIT_FAILURE : EXIT_SUCCESS;
}
