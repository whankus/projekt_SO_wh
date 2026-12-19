/*
 * ipc.h - moduł mechanizmów IPC System V: pamięć dzielona, semafory,
 * kolejki komunikatów. Opakowuje wywołania systemowe tak, żeby każde
 * było sprawdzone (perror) i żeby reszta kodu była krótka i czytelna.
 * (Odpowiednik biblioteki operacje.c/operacje.h z laboratorium 9.)
 */
#ifndef IPC_H
#define IPC_H

#include "common.h"

#include <sys/types.h>

/*
 * Klucze IPC liczymy funkcją ftok(FTOK_PATH, litera) - tak jak na
 * laboratorium 9. Wszystkie procesy startują w tym samym katalogu
 * (dzieci dziedziczą katalog bieżący po fork/exec), więc wszystkie
 * wyliczą te same klucze i dostaną te same obiekty.
 */
#define FTOK_PATH "."
#define FTOK_SHM 'S'
#define FTOK_SEM 'M'
#define FTOK_Q_POINTS 'P'
#define FTOK_Q_SERVICE 'Q'

/* Identyfikatory wszystkich obiektów IPC symulacji. */
struct ipc_ids {
    int shmid;       /* pamięć dzielona: struct shared_state */
    int semid;       /* zestaw NUM_SEMS semaforów */
    int qid_points;  /* kolejka: klient <-> pracownik punktu */
    int qid_service; /* kolejka: -> rezerwacja / kasa i odpowiedzi */
};

/*
 * Tworzy wszystkie obiekty IPC (IPC_CREAT | IPC_EXCL, prawa 0600)
 * i ustawia początkowe wartości semaforów. client_slots = wartość
 * startowa semafora SEM_CLIENT_SLOTS (ile procesów klientów naraz).
 * Wywołuje ją tylko Kierownik. Przy błędzie usuwa to, co zdążyło
 * powstać, i kończy proces.
 */
void ipc_create(struct ipc_ids *ids, int client_slots);

/*
 * Otwiera istniejące obiekty IPC (bez IPC_CREAT) - wywołują ją
 * procesy potomne po exec(). Gdy obiektów nie ma (np. program
 * uruchomiono ręcznie, bez Kierownika), kończy proces z komunikatem.
 */
void ipc_open(struct ipc_ids *ids);

/* Usuwa wszystkie obiekty IPC (IPC_RMID). Pola równe -1 pomija. */
void ipc_remove(struct ipc_ids *ids);

/* Podłącza / odłącza pamięć dzieloną (shmat / shmdt). */
struct shared_state *shm_attach(int shmid);
void shm_detach(struct shared_state *st);

/*
 * Semafor jako MUTEX (SEM_STATE, SEM_LOG): opuszczenie P i podniesienie V
 * z flagą SEM_UNDO. SEM_UNDO powoduje, że gdy proces zginie w trakcie
 * sekcji krytycznej, jądro samo odda semafor - inne procesy się nie zakleszczą.
 * Przerwanie sygnałem (EINTR) jest ponawiane - sekcje krytyczne są krótkie.
 */
void sem_lock(int semid, int idx);
void sem_unlock(int semid, int idx);

/*
 * Semafor jako LICZNIK (SEM_CLIENT_SLOTS): bez SEM_UNDO, bo miejsce
 * zajmuje generator, a zwalnia proces klienta (inny proces).
 * sem_take() zwraca -1 z errno == EINTR, gdy oczekiwanie przerwał sygnał
 * (wołający sam decyduje, czy czekać dalej).
 */
int sem_take(int semid, int idx);
void sem_give(int semid, int idx);

/* Aktualna wartość semafora (semctl GETVAL) - do statusu i testów. */
int sem_value(int semid, int idx);

/*
 * Wysłanie komunikatu (msgsnd). Ponawia po EINTR.
 * Zwraca 0 albo -1, gdy kolejka została usunięta (koniec symulacji).
 */
int msg_send(int qid, struct message *m);

/*
 * Odbiór komunikatu o typie mtype (msgrcv, czeka blokująco - bez
 * aktywnego czekania). Zwraca 0 albo -1:
 *   errno == EINTR  - przerwał sygnał, wołający sprawdza swoje flagi,
 *   errno == EIDRM/EINVAL - kolejkę usunięto, trzeba kończyć.
 */
int msg_recv(int qid, struct message *m, long mtype);

#endif
