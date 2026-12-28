/*
 * Örnek 6: Banker algoritması (deadlock'tan kaçınma).
 * Bir istek ancak sistem güvenli durumda kalacaksa kabul edilir. Güvenli
 * durum: herkesin sırayla işini bitirebileceği bir sıra var demektir.
 */
#include "semafor.h"
#include <stdio.h>
#include <unistd.h>

#define N 5      /* iş parçacığı sayısı (P0..P4) */
#define M 3      /* kaynak türü sayısı (A, B, C) */

/* Ders kitabındaki örneğin sayıları */
int bos[M] = {3, 3, 2};                /* available: boştaki birimler    */
int elinde[N][M] = {                   /* allocation: şu anda tuttukları */
    {0, 1, 0}, {2, 0, 0}, {3, 0, 2}, {2, 1, 1}, {0, 0, 2}};
int gerek[N][M] = {                    /* need: daha isteyecekleri       */
    {7, 4, 3}, {1, 2, 2}, {6, 0, 0}, {0, 1, 1}, {4, 3, 1}};

semaphore mutex;     /* 1: tabloları aynı anda tek kişi değiştirir */

/* Herkesin bitebileceği bir sıra bulursa 1, bulamazsa 0 döner. */
int guvenli_mi(int sira[N])
{
    int kalan[M], bitti[N] = {0}, sayi = 0, ilerledi = 1;

    for (int j = 0; j < M; j++)
        kalan[j] = bos[j];

    while (ilerledi) {
        ilerledi = 0;
        for (int i = 0; i < N; i++) {
            int yeter = !bitti[i];
            for (int j = 0; j < M; j++)
                if (gerek[i][j] > kalan[j])
                    yeter = 0;
            if (yeter) {                      /* i bitebilir ve geri verir */
                for (int j = 0; j < M; j++)
                    kalan[j] += elinde[i][j];
                bitti[i] = 1;
                sira[sayi++] = i;
                ilerledi = 1;
            }
        }
    }
    return sayi == N;
}

/* j türünden 1 birim ister. Verildiyse 1, beklemesi gerekiyorsa 0 döner. */
int iste(int no, int j)
{
    int sira[N], verildi = 0;

    semaphore_wait(&mutex);
    if (bos[j] > 0) {
        bos[j]--; elinde[no][j]++; gerek[no][j]--;       /* vermeyi dene */
        verildi = guvenli_mi(sira);
        if (!verildi) {                  /* güvenli değilse geri al */
            bos[j]++; elinde[no][j]--; gerek[no][j]++;
        }
    }
    semaphore_signal(&mutex);
    return verildi;
}

void *calis(void *arg)
{
    int no = *(int *)arg;

    for (int j = 0; j < M; j++) {
        int yazildi = 0;
        while (gerek[no][j] > 0) {
            if (iste(no, j)) {
                yazildi = 0;
            } else if (!yazildi) {
                printf("P%d bekliyor (kaynak %c)\n", no, 'A' + j);
                yazildi = 1;
            }
            usleep(1000);                     /* biraz sonra yeniden dene */
        }
    }

    semaphore_wait(&mutex);                   /* işi bitti, hepsini bırak */
    for (int j = 0; j < M; j++) {
        bos[j] += elinde[no][j];
        elinde[no][j] = 0;
    }
    printf("P%d bitti, boşta: %d %d %d\n", no, bos[0], bos[1], bos[2]);
    semaphore_signal(&mutex);
    return NULL;
}

int main(void)
{
    pthread_t t[N];
    int no[N], sira[N];

    semaphore_init(&mutex, 1);

    if (!guvenli_mi(sira)) {
        printf("Başlangıç durumu güvenli değil\n");
        return 1;
    }
    printf("Başlangıç güvenli, örnek sıra:");
    for (int i = 0; i < N; i++)
        printf(" P%d", sira[i]);
    printf("\n");

    for (int i = 0; i < N; i++) {
        no[i] = i;
        pthread_create(&t[i], NULL, calis, &no[i]);
    }
    for (int i = 0; i < N; i++)
        pthread_join(t[i], NULL);
    printf("Herkes bitti, deadlock olmadı\n");
    return 0;
}
