/*
 * reservation.c - proces REZERWACJA (system rezerwacji internetowej).
 *
 * Etap 3: na razie tylko szkielet procesu uruchamianego przez Kierownika
 * (fork + exec): otwiera obiekty IPC, czeka w kolejce na swoje komunikaty
 * i kończy pracę po otrzymaniu MSG_SHUTDOWN. Właściwa logika dojdzie
 * w kolejnych etapach.
 */
#include "common.h"
#include "error.h"
#include "ipc.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    struct ipc_ids ids;
    struct shared_state *st;
    struct message m;
    long mtype;

    (void)argc;
    (void)argv;
    error_set_progname("reservation");
    ipc_open(&ids);           /* obiekty utworzył Kierownik - tylko je otwieramy */
    st = shm_attach(ids.shmid);
    mtype = MTYPE_RESERVATION;

    printf("reservation: started (pid %d)\n", (int)getpid());
    fflush(stdout);

    /* Czekamy blokująco na komunikaty swojego typu (bez aktywnego czekania). */
    for (;;) {
        if (msg_recv(ids.qid_service, &m, mtype) == -1)
            break;            /* kolejka usunięta albo przerwanie - kończymy */
        if (m.kind == MSG_SHUTDOWN)
            break;
    }

    printf("reservation: finished\n");
    shm_detach(st);
    return EXIT_SUCCESS;
}
