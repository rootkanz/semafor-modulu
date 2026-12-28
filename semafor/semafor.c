/* semafor.c - Semafor fonksiyonlarının içi */
#include "semafor.h"

static int sonraki_id = 0;   /* her semafora sırayla 0, 1, 2... verilir */

void semaphore_init(semaphore *S, int value)
{
    S->value = value;
    S->id = sonraki_id++;

    /* PROCESS_SHARED: semafor süreçler arasında da kullanılabilsin */
    pthread_mutexattr_t ma;
    pthread_mutexattr_init(&ma);
    pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED);
    pthread_mutex_init(&S->mutex, &ma);

    pthread_condattr_t ca;
    pthread_condattr_init(&ca);
    pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED);
    pthread_cond_init(&S->cond, &ca);
}

void semaphore_wait(semaphore *S)
{
    pthread_mutex_lock(&S->mutex);
    while (S->value <= 0)                         /* yer yok        */
        pthread_cond_wait(&S->cond, &S->mutex);   /* uyu ve bekle   */
    S->value--;                                   /* bir yer al     */
    pthread_mutex_unlock(&S->mutex);
}

void semaphore_signal(semaphore *S)
{
    pthread_mutex_lock(&S->mutex);
    S->value++;                                   /* bir yer bırak  */
    pthread_cond_signal(&S->cond);                /* birini uyandır */
    pthread_mutex_unlock(&S->mutex);
}

void semaphore_wait_two(semaphore *A, semaphore *B)
{
    if (A->id < B->id) {
        semaphore_wait(A);
        semaphore_wait(B);
    } else {
        semaphore_wait(B);
        semaphore_wait(A);
    }
}
