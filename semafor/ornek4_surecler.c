/*
 * Örnek 4: Süreçler ve 10 süreç sınırı.
 * 12 süreç başlar. "yer" semaforu 10 ile başladığı için aynı anda en fazla
 * 10 tanesi çalışır. Yazıcıyı ise aynı anda tek süreç kullanır.
 */
#define _GNU_SOURCE
#include "semafor.h"
#include <stdio.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define TOPLAM 12

typedef struct {
    semaphore yer;       /* 10: çalışabilecek süreç sayısı   */
    semaphore yazici;    /* 1: yazıcıyı tek süreç kullanır   */
    int calisan;         /* şu anda çalışan süreç sayısı     */
} ortak_alan;

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    /* Süreçlerin belleği ayrıdır, semaforu ortak belleğe koymak gerekir. */
    ortak_alan *o = mmap(NULL, sizeof *o, PROT_READ | PROT_WRITE,
                         MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (o == MAP_FAILED) {
        perror("mmap");
        return 1;
    }
    semaphore_init(&o->yer, MAX_SUREC);
    semaphore_init(&o->yazici, 1);

    for (int no = 1; no <= TOPLAM; no++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            break;
        }
        if (pid == 0) {                       /* çocuk süreç */
            semaphore_wait(&o->yer);          /* 11. süreç burada bekler */

            semaphore_wait(&o->yazici);
            o->calisan++;
            printf("Süreç %2d başladı, çalışan: %d\n", no, o->calisan);
            semaphore_signal(&o->yazici);

            usleep(100000);                   /* iş yapıyor */

            semaphore_wait(&o->yazici);
            o->calisan--;
            semaphore_signal(&o->yazici);

            semaphore_signal(&o->yer);
            _exit(0);
        }
    }
    while (wait(NULL) > 0)
        ;
    printf("Bütün süreçler bitti\n");
    return 0;
}
