/*
 * Örnek 1: Tek kaynağa tek erişim.
 * 20 iş parçacığı aynı sayacı 1000'er kez artırır. Doğru sonuç 20000'dir.
 * Önce semaforsuz, sonra semaforlu çalışır.
 */
#include "semafor.h"
#include <stdio.h>
#include <unistd.h>

semaphore mutex;          /* 1 ile başlar: içeri tek kişi girer */
volatile int sayac;
int semafor_var;

void *artir(void *arg)
{
    (void)arg;
    for (int i = 0; i < 1000; i++) {
        if (semafor_var) semaphore_wait(&mutex);

        int eski = sayac;              /* kritik bölge */
        if (i % 50 == 0) usleep(10);   /* çakışmayı görünür yapar */
        sayac = eski + 1;

        if (semafor_var) semaphore_signal(&mutex);
    }
    return NULL;
}

int main(void)
{
    pthread_t t[MAX_IS_PARCACIGI];
    semaphore_init(&mutex, 1);

    for (semafor_var = 0; semafor_var <= 1; semafor_var++) {
        sayac = 0;
        for (int i = 0; i < MAX_IS_PARCACIGI; i++)
            pthread_create(&t[i], NULL, artir, NULL);
        for (int i = 0; i < MAX_IS_PARCACIGI; i++)
            pthread_join(t[i], NULL);
        printf("%s: %d\n", semafor_var ? "Semaforlu " : "Semaforsuz", sayac);
    }
    return 0;
}
