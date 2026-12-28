/*
 * Örnek 3: Yemek yiyen filozoflar (deadlock önleme).
 * Her filozofa iki çatal gerekir. Herkes önce solundakini alsaydı hepsi
 * birbirini sonsuza kadar bekleyebilirdi. semaphore_wait_two bunu önler.
 */
#include "semafor.h"
#include <stdio.h>
#include <unistd.h>

#define N 5

semaphore catal[N];

void *filozof(void *arg)
{
    int no = *(int *)arg;
    semaphore *sol = &catal[no];
    semaphore *sag = &catal[(no + 1) % N];

    for (int tur = 1; tur <= 3; tur++) {
        semaphore_wait_two(sol, sag);    /* küçük numaralı çatal önce */
        printf("Filozof %d yiyor (tur %d)\n", no, tur);
        usleep(1000);
        semaphore_signal(sol);
        semaphore_signal(sag);
    }
    return NULL;
}

int main(void)
{
    pthread_t t[N];
    int no[N];

    for (int i = 0; i < N; i++)
        semaphore_init(&catal[i], 1);
    for (int i = 0; i < N; i++) {
        no[i] = i;
        pthread_create(&t[i], NULL, filozof, &no[i]);
    }
    for (int i = 0; i < N; i++)
        pthread_join(t[i], NULL);
    printf("Herkes doydu, deadlock olmadı\n");
    return 0;
}
