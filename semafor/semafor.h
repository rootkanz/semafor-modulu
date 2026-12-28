/* semafor.h - Basit semafor modülü (Linux, C, pthread) */
#ifndef SEMAFOR_H
#define SEMAFOR_H

#include <pthread.h>

#define MAX_SUREC        10   /* aynı anda en fazla 10 süreç        */
#define MAX_IS_PARCACIGI 20   /* ya da en fazla 20 iş parçacığı     */

typedef struct {
    int value;               /* sayaç: kaç kişi daha geçebilir     */
    int id;                  /* sıra numarası: deadlock önlemi için */
    pthread_mutex_t mutex;   /* sayacı korur                       */
    pthread_cond_t  cond;    /* bekleyenler burada uyur            */
} semaphore;

void semaphore_init(semaphore *S, int value);
void semaphore_wait(semaphore *S);     /* P: sayaç 0 ise bekle, sonra 1 azalt */
void semaphore_signal(semaphore *S);   /* V: 1 artır, bekleyen birini uyandır */

/* İki kaynak birden gerekiyorsa: her zaman küçük numaralıyı önce alır. */
void semaphore_wait_two(semaphore *A, semaphore *B);

#endif
