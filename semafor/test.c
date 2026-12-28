/* test.c - Projenin üç koşulunu denetler. Takılırsa 30 saniyede durur. */
#define _GNU_SOURCE
#include "semafor.h"
#include <stdio.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define N 5

static semaphore mutex, yer, catal[N];
static int sayac, icerde, en_cok, hata;

static void sonuc(const char *ad, int dogru)
{
    printf("%s  %s\n", dogru ? "GEÇTİ" : "KALDI", ad);
    if (!dogru) hata = 1;
}

static void calistir(int adet, void *(*is)(void *))
{
    pthread_t t[25];
    int no[25];
    for (int i = 0; i < adet; i++) {
        no[i] = i;
        pthread_create(&t[i], NULL, is, &no[i]);
    }
    for (int i = 0; i < adet; i++)
        pthread_join(t[i], NULL);
}

static void *artir(void *arg)
{
    (void)arg;
    for (int i = 0; i < 1000; i++) {
        semaphore_wait(&mutex);
        int eski = sayac;
        if (i % 50 == 0) usleep(10);
        sayac = eski + 1;
        semaphore_signal(&mutex);
    }
    return NULL;
}

static void *yere_gir(void *arg)
{
    (void)arg;
    semaphore_wait(&yer);
    semaphore_wait(&mutex);
    icerde++;
    if (icerde > en_cok) en_cok = icerde;
    semaphore_signal(&mutex);
    usleep(50000);
    semaphore_wait(&mutex);
    icerde--;
    semaphore_signal(&mutex);
    semaphore_signal(&yer);
    return NULL;
}

static void *ye(void *arg)
{
    int no = *(int *)arg;
    for (int i = 0; i < 1000; i++) {
        semaphore_wait_two(&catal[no], &catal[(no + 1) % N]);
        semaphore_signal(&catal[no]);
        semaphore_signal(&catal[(no + 1) % N]);
    }
    return NULL;
}

int main(void)
{
    alarm(30);
    setvbuf(stdout, NULL, _IONBF, 0);
    semaphore_init(&mutex, 1);

    calistir(20, artir);
    sonuc("20 iş parçacığı, tek kaynak: sayaç 20000", sayac == 20000);

    semaphore_init(&yer, MAX_IS_PARCACIGI);
    calistir(25, yere_gir);
    sonuc("25 iş parçacığından aynı anda en fazla 20'si içeride",
          en_cok == MAX_IS_PARCACIGI);

    for (int i = 0; i < N; i++)
        semaphore_init(&catal[i], 1);
    calistir(N, ye);
    sonuc("5 filozof 1000'er tur: deadlock yok", 1);

    struct { semaphore s; int sayac; } *o =
        mmap(NULL, sizeof *o, PROT_READ | PROT_WRITE,
             MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    semaphore_init(&o->s, 1);
    for (int i = 0; i < MAX_SUREC; i++)
        if (fork() == 0) {
            for (int k = 0; k < 1000; k++) {
                semaphore_wait(&o->s);
                int eski = o->sayac;
                if (k % 50 == 0) usleep(10);
                o->sayac = eski + 1;
                semaphore_signal(&o->s);
            }
            _exit(0);
        }
    while (wait(NULL) > 0)
        ;
    sonuc("10 süreç, tek kaynak: sayaç 10000", o->sayac == 10000);

    return hata;
}
