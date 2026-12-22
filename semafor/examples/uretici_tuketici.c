/*
 * Üretici-tüketici: 3 üretici, 5 yerlik tampona ürün koyar; 2 tüketici alır.
 * "bos" ve "dolu" sinyal semaforları, "kilit" ise tamponu koruyan ikili
 * semafordur. Sinyal, kilit alınmadan önce beklenir.
 */
#include "ksem.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

enum { YER = 5, URETICI = 3, TUKETICI = 2, URETIM = 4,
       TOPLAM = URETICI * URETIM, TUKETIM = TOPLAM / TUKETICI };

static ksem_manager_t *m;
static ksem_id_t bos, dolu, kilit;
static int tampon[YER], bas, son;

static void dene(ksem_status_t st)
{
    if (st != KSEM_OK) {
        fprintf(stderr, "ksem hatası: %s\n", ksem_strerror(st));
        exit(1);
    }
}

static void *uretici(void *arg)
{
    int no = (int)(long)arg;
    dene(ksem_worker_register(m));
    for (int i = 0; i < URETIM; i++) {
        int urun = no * 100 + i;
        dene(ksem_wait(m, bos));
        dene(ksem_wait(m, kilit));
        tampon[son] = urun;
        son = (son + 1) % YER;
        printf("üretici %d  -> %d\n", no, urun);
        dene(ksem_post(m, kilit));
        dene(ksem_post(m, dolu));
    }
    dene(ksem_worker_unregister(m));
    return NULL;
}

static void *tuketici(void *arg)
{
    int no = (int)(long)arg;
    dene(ksem_worker_register(m));
    for (int i = 0; i < TUKETIM; i++) {
        dene(ksem_wait(m, dolu));
        dene(ksem_wait(m, kilit));
        int urun = tampon[bas];
        bas = (bas + 1) % YER;
        printf("tüketici %d <- %d\n", no, urun);
        dene(ksem_post(m, kilit));
        dene(ksem_post(m, bos));
    }
    dene(ksem_worker_unregister(m));
    return NULL;
}

int main(void)
{
    pthread_t t[URETICI + TUKETICI];
    dene(ksem_manager_create(KSEM_MODE_THREAD, &m));
    dene(ksem_create_signal(m, YER, YER, &bos));
    dene(ksem_create_signal(m, 0, YER, &dolu));
    dene(ksem_create_resource(m, 1, 0, &kilit));

    for (long i = 0; i < URETICI + TUKETICI; i++) {
        int rc = i < URETICI
            ? pthread_create(&t[i], NULL, uretici, (void *)(i + 1))
            : pthread_create(&t[i], NULL, tuketici, (void *)(i - URETICI + 1));
        if (rc != 0) {
            fprintf(stderr, "iş parçacığı oluşturulamadı\n");
            return 1;
        }
    }
    for (int i = 0; i < URETICI + TUKETICI; i++)
        pthread_join(t[i], NULL);
    dene(ksem_manager_destroy(m));
    printf("%d ürün üretildi ve tüketildi\n", TOPLAM);
    return 0;
}
