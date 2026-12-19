/*
 * generator.c - proces tworzący KLIENTÓW.
 *
 * Etap 3: na razie tylko szkielet - otwiera obiekty IPC i od razu się
 * kończy, co dla Kierownika oznacza "wszyscy klienci obsłużeni".
 * Tworzenie procesów klientów (fork + exec) dojdzie w kolejnym etapie.
 */
#include "common.h"
#include "error.h"
#include "ipc.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
    struct ipc_ids ids;
    struct shared_state *st;

    error_set_progname("generator");
    ipc_open(&ids);
    st = shm_attach(ids.shmid);

    printf("generator: started (pid %d, group %d), clients to create: %d\n",
           (int)getpid(), (int)getpgrp(), st->total_clients);
    printf("generator: no clients yet in this stage - finishing\n");

    shm_detach(st);
    return EXIT_SUCCESS;
}
