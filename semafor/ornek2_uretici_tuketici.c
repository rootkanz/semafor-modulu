/*
 * Örnek 2: Üretici-tüketici (bounded buffer).
 * Üretici 5 yerlik tampona 10 ürün koyar, tüketici bunları alır.
 */
#include "semafor.h"
#include <stdio.h>

#define N    5      /* tampondaki yer sayısı */
#define URUN 10

int tampon[N];
semaphore mutex;    /* 1: tampona aynı anda tek kişi dokunur */
semaphore empty;    /* N: boş yer sayısı                     */
semaphore full;     /* 0: dolu yer sayısı                    */

void *uretici(void *arg)
{
    (void)arg;
    for (int i = 0; i < URUN; i++) {
        semaphore_wait(&empty);      /* boş yer bekle      */
        semaphore_wait(&mutex);
        tampon[i % N] = i;
        printf("Üretici koydu : %d\n", i);
        semaphore_signal(&mutex);
        semaphore_signal(&full);     /* "bir ürün hazır"   */
    }
    return NULL;
}

void *tuketici(void *arg)
{
    (void)arg;
    for (int i = 0; i < URUN; i++) {
        semaphore_wait(&full);       /* ürün bekle         */
        semaphore_wait(&mutex);
        printf("Tüketici aldı : %d\n", tampon[i % N]);
        semaphore_signal(&mutex);
        semaphore_signal(&empty);    /* "bir yer boşaldı"  */
    }
    return NULL;
}

int main(void)
{
    pthread_t u, t;
    semaphore_init(&mutex, 1);
    semaphore_init(&empty, N);
    semaphore_init(&full, 0);

    pthread_create(&u, NULL, uretici, NULL);
    pthread_create(&t, NULL, tuketici, NULL);
    pthread_join(u, NULL);
    pthread_join(t, NULL);
    printf("Bitti\n");
    return 0;
}
