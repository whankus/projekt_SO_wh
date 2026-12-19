/*
 * ipc.c - implementacja modułu IPC (opis funkcji w ipc.h).
 */
#include "ipc.h"
#include "error.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/shm.h>

/*
 * Na Linuksie programista musi sam zdefiniować union semun
 * (mówi o tym man semctl). macOS definiuje ją w <sys/sem.h>.
 */
#if defined(__linux__)
union semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};
#endif

/*
 * Prawa 0600: czytać i pisać może tylko właściciel (my).
 * Wytyczne wymagają minimalnych praw - inni użytkownicy torusa
 * nie powinni mieć dostępu do naszych obiektów.
 */
#define IPC_PERMS 0600

/* Liczy klucz ftok() dla danej litery; błąd ftok jest krytyczny. */
static key_t make_key(int letter)
{
    key_t key = ftok(FTOK_PATH, letter);
    if (key == -1)
        die("ftok");
    return key;
}

void ipc_create(struct ipc_ids *ids, int client_slots)
{
    union semun arg;
    unsigned short init[NUM_SEMS];
    /*
     * IPC_EXCL: jeśli obiekt o tym kluczu JUŻ istnieje, shmget/semget/
     * msgget zwróci błąd EEXIST zamiast podpiąć się do starego obiektu.
     * Dzięki temu nie zaczniemy symulacji na "śmieciach" po poprzednim,
     * przerwanym uruchomieniu (np. po kill -9).
     */
    int flags = IPC_CREAT | IPC_EXCL | IPC_PERMS;
    int saved_errno;

    /* -1 = "jeszcze nie utworzono"; ipc_remove() takie pola pominie. */
    ids->shmid = ids->semid = ids->qid_points = ids->qid_service = -1;

    ids->shmid = shmget(make_key(FTOK_SHM), sizeof(struct shared_state), flags);
    if (ids->shmid == -1)
        goto fail_shm;

    ids->semid = semget(make_key(FTOK_SEM), NUM_SEMS, flags);
    if (ids->semid == -1)
        goto fail_sem;

    ids->qid_points = msgget(make_key(FTOK_Q_POINTS), flags);
    if (ids->qid_points == -1)
        goto fail_msg;

    ids->qid_service = msgget(make_key(FTOK_Q_SERVICE), flags);
    if (ids->qid_service == -1)
        goto fail_msg;

    /* Wartości początkowe: dwa mutexy = 1 (wolne), licznik = client_slots. */
    init[SEM_STATE] = 1;
    init[SEM_LOG] = 1;
    init[SEM_CLIENT_SLOTS] = (unsigned short)client_slots;
    arg.array = init;
    if (semctl(ids->semid, 0, SETALL, arg) == -1)
        goto fail_semctl;
    return;

    /*
     * goto do obsługi błędów: jedna ścieżka sprzątania zamiast
     * powtarzania ipc_remove() w każdym if.
     */
fail_shm:
    warn_errno("shmget");
    goto cleanup;
fail_sem:
    warn_errno("semget");
    goto cleanup;
fail_msg:
    warn_errno("msgget");
    goto cleanup;
fail_semctl:
    warn_errno("semctl(SETALL)");
cleanup:
    saved_errno = errno; /* warn_errno nie zmienia errno, ale fprintf mógłby */
    if (saved_errno == EEXIST)
        fprintf(stderr, "IPC objects from a previous run still exist. "
                        "Remove them with 'make ipc-clean' and try again.\n");
    /*
     * Usuwamy tylko to, co utworzyliśmy w TYM uruchomieniu (pola != -1),
     * nigdy starych obiektów, przez które dostaliśmy EEXIST.
     */
    ipc_remove(ids);
    exit(EXIT_FAILURE);
}

void ipc_open(struct ipc_ids *ids)
{
    /* Flaga 0 (bez IPC_CREAT): tylko otwieramy obiekty Kierownika. */
    ids->shmid = shmget(make_key(FTOK_SHM), 0, 0);
    if (ids->shmid == -1)
        die("shmget (is the manager running?)");
    ids->semid = semget(make_key(FTOK_SEM), 0, 0);
    if (ids->semid == -1)
        die("semget");
    ids->qid_points = msgget(make_key(FTOK_Q_POINTS), 0);
    if (ids->qid_points == -1)
        die("msgget(points)");
    ids->qid_service = msgget(make_key(FTOK_Q_SERVICE), 0);
    if (ids->qid_service == -1)
        die("msgget(service)");
}

void ipc_remove(struct ipc_ids *ids)
{
    /* Każdy obiekt usuwamy osobno: błąd jednego nie blokuje reszty. */
    if (ids->shmid != -1 && shmctl(ids->shmid, IPC_RMID, NULL) == -1)
        warn_errno("shmctl(IPC_RMID)");
    if (ids->semid != -1 && semctl(ids->semid, 0, IPC_RMID) == -1)
        warn_errno("semctl(IPC_RMID)");
    if (ids->qid_points != -1 && msgctl(ids->qid_points, IPC_RMID, NULL) == -1)
        warn_errno("msgctl(IPC_RMID points)");
    if (ids->qid_service != -1 && msgctl(ids->qid_service, IPC_RMID, NULL) == -1)
        warn_errno("msgctl(IPC_RMID service)");
    ids->shmid = ids->semid = ids->qid_points = ids->qid_service = -1;
}

struct shared_state *shm_attach(int shmid)
{
    void *p = shmat(shmid, NULL, 0); /* NULL: jądro samo wybiera adres */
    if (p == (void *)-1)             /* shmat zwraca (void*)-1, nie NULL */
        die("shmat");
    return (struct shared_state *)p;
}

void shm_detach(struct shared_state *st)
{
    if (st != NULL && shmdt(st) == -1)
        warn_errno("shmdt");
}

/* Wspólna funkcja: zmiana semafora idx o delta z podanymi flagami. */
static int sem_change(int semid, int idx, int delta, int flags)
{
    struct sembuf op;
    op.sem_num = (unsigned short)idx;
    op.sem_op = (short)delta;
    op.sem_flg = (short)flags;
    return semop(semid, &op, 1);
}

void sem_lock(int semid, int idx)
{
    /* P: czeka (śpi w jądrze, nie zużywa CPU), aż semafor > 0, i zmniejsza o 1. */
    while (sem_change(semid, idx, -1, SEM_UNDO) == -1) {
        if (errno == EINTR)
            continue; /* przerwał sygnał - czekamy dalej */
        die("semop(lock)");
    }
}

void sem_unlock(int semid, int idx)
{
    /* V: zwiększa o 1 i budzi jeden czekający proces. */
    while (sem_change(semid, idx, +1, SEM_UNDO) == -1) {
        if (errno == EINTR)
            continue;
        die("semop(unlock)");
    }
}

int sem_take(int semid, int idx)
{
    if (sem_change(semid, idx, -1, 0) == -1) {
        if (errno == EINTR)
            return -1; /* decyzja należy do wołającego */
        die("semop(take)");
    }
    return 0;
}

void sem_give(int semid, int idx)
{
    while (sem_change(semid, idx, +1, 0) == -1) {
        if (errno == EINTR)
            continue;
        /* Zestaw usunięty (koniec symulacji) - nie ma już czego oddawać. */
        if (errno == EIDRM || errno == EINVAL)
            return;
        die("semop(give)");
    }
}

int sem_value(int semid, int idx)
{
    int v = semctl(semid, idx, GETVAL);
    if (v == -1)
        warn_errno("semctl(GETVAL)");
    return v;
}

int msg_send(int qid, struct message *m)
{
    /* msgsnd bez IPC_NOWAIT: gdy kolejka pełna, proces śpi aż zwolni się miejsce. */
    while (msgsnd(qid, m, MSG_SIZE, 0) == -1) {
        if (errno == EINTR)
            continue;
        if (errno == EIDRM || errno == EINVAL)
            return -1; /* kolejka usunięta - koniec symulacji */
        die("msgsnd");
    }
    return 0;
}

int msg_recv(int qid, struct message *m, long mtype)
{
    /*
     * msgrcv z dodatnim mtype pobiera najstarszy komunikat DOKŁADNIE
     * tego typu - dzięki temu każdy proces czyta tylko "swoje" sprawy
     * z jednej wspólnej kolejki.
     */
    if (msgrcv(qid, m, MSG_SIZE, mtype, 0) == -1) {
        if (errno == EINTR || errno == EIDRM || errno == EINVAL)
            return -1;
        die("msgrcv");
    }
    return 0;
}
