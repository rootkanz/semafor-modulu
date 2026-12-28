/*
 * Örnek 5: Yemek yiyen filozoflar, ikinci çözüm.
 * Masaya aynı anda en fazla 4 filozof oturur. 5 çatal olduğu için
 * oturanlardan en az biri iki çatalı da alabilir ve deadlock olmaz.
 */
#include "semafor.h"
#include <stdio.h>
#include <unistd.h>

#define N 5

semaphore masa;        /* N-1 = 4: masadaki yer sayısı */
semaphore catal[N];

void *filozof(void *arg)
{
    int no = *(int *)arg;
    semaphore *sol = &catal[no];
    semaphore *sag = &catal[(no + 1) % N];

    for (int tur = 1; tur <= 3; tur++) {
        semaphore_wait(&masa);       /* 5. filozof burada bekler */
        semaphore_wait(sol);
        usleep(1000);                /* deadlock'u kolaylaştırır, yine de olmaz */
        semaphore_wait(sag);

        printf("Filozof %d yiyor (tur %d)\n", no, tur);
        usleep(1000);

        semaphore_signal(sag);
        semaphore_signal(sol);
        semaphore_signal(&masa);     /* masadan kalkar */
    }
    return NULL;
}

int main(void)
{
    pthread_t t[N];
    int no[N];

    semaphore_init(&masa, N - 1);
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
