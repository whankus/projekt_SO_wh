/*
 * employee.c - proces PRACOWNIK OBSŁUGI punktu W1..W5 (numer punktu w argv[1]).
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

    long point_no;
    int point;

    error_set_progname("employee");
    /* Numer punktu podaje Kierownik w argv[1]; sprawdzamy go jak każde wejście. */
    if (argc != 2 || parse_int(argv[1], "point number", 1, NUM_POINTS, &point_no) != 0)
        die_msg("usage: employee <point 1..%d> (started by the manager)", NUM_POINTS);
    point = (int)point_no - 1; /* wewnętrznie punkty liczymy od 0 */
    ipc_open(&ids);           /* obiekty utworzył Kierownik - tylko je otwieramy */
    st = shm_attach(ids.shmid);
    mtype = point + 1;

    printf("employee W%d: started (pid %d)\n", point + 1, (int)getpid());
    fflush(stdout);

    /* Czekamy blokująco na komunikaty swojego typu (bez aktywnego czekania). */
    for (;;) {
        if (msg_recv(ids.qid_points, &m, mtype) == -1)
            break;            /* kolejka usunięta albo przerwanie - kończymy */
        if (m.kind == MSG_SHUTDOWN)
            break;
    }

    printf("employee W%d: finished\n", point + 1);
    shm_detach(st);
    return EXIT_SUCCESS;
}
