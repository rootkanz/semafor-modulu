/*
 * 10 süreç tek bir yazıcıyı paylaşır. Yazıcı ikili semaforla korunduğu için
 * bir sürecin üç satırı arasına başka bir sürecin satırı giremez.
 */
#define _GNU_SOURCE
#include "ksem.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static void dene(ksem_status_t st)
{
    if (st != KSEM_OK) {
        fprintf(stderr, "ksem hatası: %s\n", ksem_strerror(st));
        exit(1);
    }
}

int main(void)
{
    ksem_manager_t *m;
    ksem_id_t yazici;
    int hata = 0;

    setvbuf(stdout, NULL, _IONBF, 0);
    dene(ksem_manager_create(KSEM_MODE_PROCESS, &m));   /* fork'tan önce */
    dene(ksem_create_resource(m, 1, 0, &yazici));

    for (int no = 1; no <= KSEM_MAX_PROCESSES; no++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            hata = 1;
            break;
        }
        if (pid == 0) {
            dene(ksem_worker_register(m));
            /* Yazıcıyı tutan süreç çökerse sonsuza kadar beklenmez. */
            dene(ksem_timedwait(m, yazici, 5000));
            for (int satir = 1; satir <= 3; satir++) {
                printf("süreç %2d: satır %d/3\n", no, satir);
                usleep(1000);
            }
            dene(ksem_post(m, yazici));
            dene(ksem_worker_unregister(m));
            exit(0);
        }
    }

    int st;
    while (wait(&st) > 0)
        if (st != 0)
            hata = 1;
    dene(ksem_manager_destroy(m));
    return hata;
}
