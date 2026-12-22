/*
 * Her test ayrı bir süreçte ve süre sınırıyla çalışır. Böylece bir test
 * kilitlenirse program donmaz, o test başarısız sayılır.
 */
#define _GNU_SOURCE
#include "ksem.h"

#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define TEST_TIMEOUT_S 30

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "  %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        _exit(1); \
    } } while (0)

#define EXPECT(expr, want) do { \
    ksem_status_t got_ = (expr); \
    if (got_ != (want)) { \
        fprintf(stderr, "  %s:%d: %s -> %s\n", __FILE__, __LINE__, #expr, \
                ksem_strerror(got_)); \
        _exit(1); \
    } } while (0)

#define OK(expr) EXPECT(expr, KSEM_OK)

static ksem_manager_t *m;
static ksem_id_t res[KSEM_MAX_SEMS];
static pthread_barrier_t gate;

static void run_threads(int n, void *(*fn)(void *))
{
    pthread_t t[KSEM_MAX_THREADS];
    for (long i = 0; i < n; i++)
        CHECK(pthread_create(&t[i], NULL, fn, (void *)i) == 0);
    for (int i = 0; i < n; i++)
        CHECK(pthread_join(t[i], NULL) == 0);
}

/* --- Tek erişim --- */

static long *counter;    /* bilerek atomik değil: koruma semafordan gelmeli */
static atomic_int inside;
static atomic_int peak;

static void increment(int times)
{
    for (int i = 0; i < times; i++) {
        OK(ksem_wait(m, res[0]));
        long v = *counter;
        if (i % 50 == 0)
            usleep(10);
        *counter = v + 1;
        OK(ksem_post(m, res[0]));
    }
}

static void *increment_thread(void *arg)
{
    (void)arg;
    OK(ksem_worker_register(m));
    increment(1000);
    OK(ksem_worker_unregister(m));
    return NULL;
}

static void test_exclusive_threads(void)
{
    long value = 0;
    counter = &value;
    OK(ksem_manager_create(KSEM_MODE_THREAD, &m));
    OK(ksem_create_resource(m, 1, 0, &res[0]));
    run_threads(KSEM_MAX_THREADS, increment_thread);
    CHECK(value == 1000L * KSEM_MAX_THREADS);
    OK(ksem_destroy(m, res[0]));
    OK(ksem_manager_destroy(m));
}

static void test_exclusive_processes(void)
{
    counter = mmap(NULL, sizeof *counter, PROT_READ | PROT_WRITE,
                   MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    CHECK(counter != MAP_FAILED);
    OK(ksem_manager_create(KSEM_MODE_PROCESS, &m));
    OK(ksem_create_resource(m, 1, 0, &res[0]));
    for (int i = 0; i < KSEM_MAX_PROCESSES; i++) {
        pid_t pid = fork();
        CHECK(pid >= 0);
        if (pid == 0) {
            alarm(TEST_TIMEOUT_S);
            OK(ksem_worker_register(m));
            increment(1000);
            OK(ksem_worker_unregister(m));
            _exit(0);
        }
    }
    for (int i = 0; i < KSEM_MAX_PROCESSES; i++) {
        int st;
        CHECK(wait(&st) > 0 && st == 0);
    }
    CHECK(*counter == 1000L * KSEM_MAX_PROCESSES);
    OK(ksem_manager_destroy(m));
}

static void *use_pool(void *arg)
{
    (void)arg;
    OK(ksem_worker_register(m));
    for (int i = 0; i < 50; i++) {
        OK(ksem_wait(m, res[0]));
        int now = atomic_fetch_add(&inside, 1) + 1;
        int old = atomic_load(&peak);
        while (now > old && !atomic_compare_exchange_weak(&peak, &old, now))
            ;
        usleep(200);
        atomic_fetch_sub(&inside, 1);
        OK(ksem_post(m, res[0]));
    }
    OK(ksem_worker_unregister(m));
    return NULL;
}

static void test_capacity(void)
{
    OK(ksem_manager_create(KSEM_MODE_THREAD, &m));
    OK(ksem_create_resource(m, 3, 0, &res[0]));
    run_threads(10, use_pool);
    CHECK(atomic_load(&peak) == 3);
    OK(ksem_manager_destroy(m));
}

/* --- Sınırlar --- */

static void *hold_registration(void *arg)
{
    (void)arg;
    OK(ksem_worker_register(m));
    pthread_barrier_wait(&gate);
    pthread_barrier_wait(&gate);
    OK(ksem_worker_unregister(m));
    return NULL;
}

static void test_thread_limit(void)
{
    pthread_t t[KSEM_MAX_THREADS];
    OK(ksem_manager_create(KSEM_MODE_THREAD, &m));
    pthread_barrier_init(&gate, NULL, KSEM_MAX_THREADS + 1);
    for (int i = 0; i < KSEM_MAX_THREADS; i++)
        CHECK(pthread_create(&t[i], NULL, hold_registration, NULL) == 0);
    pthread_barrier_wait(&gate);
    EXPECT(ksem_worker_register(m), KSEM_ELIMIT);
    EXPECT(ksem_manager_destroy(m), KSEM_EBUSY);
    pthread_barrier_wait(&gate);
    for (int i = 0; i < KSEM_MAX_THREADS; i++)
        pthread_join(t[i], NULL);
    OK(ksem_worker_register(m));      /* yer açıldı */
    OK(ksem_worker_unregister(m));
    OK(ksem_manager_destroy(m));
}

static void test_process_limit(void)
{
    int ready[2], go[2];
    char c;
    CHECK(pipe(ready) == 0 && pipe(go) == 0);
    OK(ksem_manager_create(KSEM_MODE_PROCESS, &m));
    for (int i = 0; i < KSEM_MAX_PROCESSES; i++) {
        pid_t pid = fork();
        CHECK(pid >= 0);
        if (pid == 0) {
            alarm(TEST_TIMEOUT_S);
            close(go[1]);
            OK(ksem_worker_register(m));
            CHECK(write(ready[1], "x", 1) == 1);
            CHECK(read(go[0], &c, 1) == 0);
            OK(ksem_worker_unregister(m));
            _exit(0);
        }
    }
    close(ready[1]);
    for (int i = 0; i < KSEM_MAX_PROCESSES; i++)
        CHECK(read(ready[0], &c, 1) == 1);
    EXPECT(ksem_worker_register(m), KSEM_ELIMIT);
    close(go[1]);
    for (int i = 0; i < KSEM_MAX_PROCESSES; i++) {
        int st;
        CHECK(wait(&st) > 0 && st == 0);
    }
    OK(ksem_worker_register(m));
    OK(ksem_worker_unregister(m));
    OK(ksem_manager_destroy(m));
}

static void test_semaphore_limit(void)
{
    ksem_id_t extra;
    OK(ksem_manager_create(KSEM_MODE_THREAD, &m));
    for (int i = 0; i < KSEM_MAX_SEMS; i++)
        OK(ksem_create_resource(m, 1, i, &res[i]));
    EXPECT(ksem_create_signal(m, 0, 1, &extra), KSEM_ELIMIT);
    OK(ksem_destroy(m, res[5]));
    OK(ksem_create_signal(m, 0, 1, &extra));
    OK(ksem_manager_destroy(m));
}

/* --- Deadlock --- */

#define PHILOSOPHERS 5
static atomic_int refused;

static void *dine_ordered(void *arg)
{
    int left = (int)(long)arg, right = (left + 1) % PHILOSOPHERS;
    int first = left < right ? left : right;
    int second = left < right ? right : left;
    OK(ksem_worker_register(m));
    for (int i = 0; i < 1000; i++) {
        OK(ksem_wait(m, res[first]));
        OK(ksem_wait(m, res[second]));
        OK(ksem_post(m, res[second]));
        OK(ksem_post(m, res[first]));
    }
    OK(ksem_worker_unregister(m));
    return NULL;
}

/*
 * Klasik deadlock: herkes önce sol çatalını alır, sonra sağdakini ister.
 * Kural olmasa hepsi sonsuza kadar beklerdi.
 */
static void *dine_naive(void *arg)
{
    int left = (int)(long)arg, right = (left + 1) % PHILOSOPHERS;
    OK(ksem_worker_register(m));
    OK(ksem_wait(m, res[left]));
    pthread_barrier_wait(&gate);
    ksem_status_t st = ksem_wait(m, res[right]);
    if (st == KSEM_OK) {
        OK(ksem_post(m, res[right]));
    } else {
        CHECK(st == KSEM_EDEADLOCK);
        atomic_fetch_add(&refused, 1);
    }
    OK(ksem_post(m, res[left]));
    OK(ksem_worker_unregister(m));
    return NULL;
}

static void test_philosophers(void)
{
    OK(ksem_manager_create(KSEM_MODE_THREAD, &m));
    for (int i = 0; i < PHILOSOPHERS; i++)
        OK(ksem_create_resource(m, 1, i, &res[i]));
    run_threads(PHILOSOPHERS, dine_ordered);
    pthread_barrier_init(&gate, NULL, PHILOSOPHERS);
    run_threads(PHILOSOPHERS, dine_naive);
    CHECK(atomic_load(&refused) == 1);
    OK(ksem_manager_destroy(m));
}

static void test_order_rules(void)
{
    ksem_id_t low, high, sig;
    OK(ksem_manager_create(KSEM_MODE_THREAD, &m));
    OK(ksem_create_resource(m, 2, 1, &low));
    OK(ksem_create_resource(m, 1, 2, &high));
    OK(ksem_create_signal(m, 1, 1, &sig));
    OK(ksem_worker_register(m));
    OK(ksem_wait(m, high));
    EXPECT(ksem_wait(m, low), KSEM_EDEADLOCK);
    EXPECT(ksem_trywait(m, low), KSEM_EDEADLOCK);
    EXPECT(ksem_timedwait(m, low, 10), KSEM_EDEADLOCK);
    EXPECT(ksem_wait(m, sig), KSEM_EDEADLOCK);
    OK(ksem_post(m, high));
    OK(ksem_wait(m, low));
    EXPECT(ksem_wait(m, low), KSEM_EDEADLOCK);   /* ikinci birim */
    OK(ksem_wait(m, high));
    OK(ksem_post(m, low));                       /* bırakma sırası serbest */
    OK(ksem_post(m, high));
    OK(ksem_wait(m, sig));
    OK(ksem_worker_unregister(m));
    OK(ksem_manager_destroy(m));
}

/* --- Bekleme davranışı --- */

static int order[4];
static int order_len;    /* res[0] tutulurken değişir */

static void *join_queue(void *arg)
{
    OK(ksem_worker_register(m));
    usleep(100000 * (useconds_t)((long)arg + 1));
    OK(ksem_wait(m, res[0]));
    order[order_len++] = (int)(long)arg;
    OK(ksem_post(m, res[0]));
    OK(ksem_worker_unregister(m));
    return NULL;
}

static void test_fifo(void)
{
    pthread_t t[4];
    OK(ksem_manager_create(KSEM_MODE_THREAD, &m));
    OK(ksem_create_resource(m, 1, 0, &res[0]));
    OK(ksem_worker_register(m));
    OK(ksem_wait(m, res[0]));
    for (long i = 0; i < 4; i++)
        CHECK(pthread_create(&t[i], NULL, join_queue, (void *)i) == 0);
    usleep(600000);
    OK(ksem_post(m, res[0]));
    for (int i = 0; i < 4; i++)
        pthread_join(t[i], NULL);
    for (int i = 0; i < 4; i++)
        CHECK(order[i] == i);
    OK(ksem_worker_unregister(m));
    OK(ksem_manager_destroy(m));
}

static void test_timeout_and_signal(void)
{
    ksem_id_t sig;
    OK(ksem_manager_create(KSEM_MODE_THREAD, &m));
    OK(ksem_create_signal(m, 0, 2, &sig));
    OK(ksem_worker_register(m));
    EXPECT(ksem_trywait(m, sig), KSEM_EAGAIN);
    EXPECT(ksem_timedwait(m, sig, 30), KSEM_ETIMEDOUT);
    /* Süresi dolan bekleyen kuyruktan çıkmış olmalı: sinyal kaybolmaz. */
    OK(ksem_post(m, sig));
    OK(ksem_post(m, sig));
    EXPECT(ksem_post(m, sig), KSEM_EOVERFLOW);
    OK(ksem_wait(m, sig));
    OK(ksem_timedwait(m, sig, 30));
    EXPECT(ksem_trywait(m, sig), KSEM_EAGAIN);
    OK(ksem_worker_unregister(m));
    OK(ksem_manager_destroy(m));
}

/* Bilinen sınır: çöken işçinin kaynağı geri gelmez, ama modül çalışmaya devam eder. */
static void test_crashed_holder(void)
{
    int st;
    OK(ksem_manager_create(KSEM_MODE_PROCESS, &m));
    OK(ksem_create_resource(m, 1, 0, &res[0]));
    OK(ksem_create_resource(m, 1, 1, &res[1]));
    pid_t pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        OK(ksem_worker_register(m));
        OK(ksem_wait(m, res[0]));
        raise(SIGKILL);
    }
    CHECK(waitpid(pid, &st, 0) == pid && WIFSIGNALED(st));
    OK(ksem_worker_register(m));
    EXPECT(ksem_timedwait(m, res[0], 50), KSEM_ETIMEDOUT);
    OK(ksem_wait(m, res[1]));
    OK(ksem_post(m, res[1]));
    OK(ksem_worker_unregister(m));
}

/* --- Hatalı kullanım --- */

static void test_misuse(void)
{
    ksem_id_t a, b;
    EXPECT(ksem_manager_create(KSEM_MODE_THREAD, NULL), KSEM_EINVAL);
    EXPECT(ksem_worker_register(NULL), KSEM_EINVAL);
    OK(ksem_manager_create(KSEM_MODE_THREAD, &m));
    EXPECT(ksem_create_resource(m, 0, 0, &a), KSEM_EINVAL);
    EXPECT(ksem_create_resource(m, 1, -1, &a), KSEM_EINVAL);
    EXPECT(ksem_create_signal(m, 2, 1, &a), KSEM_EINVAL);
    OK(ksem_create_resource(m, 1, 0, &a));
    EXPECT(ksem_create_resource(m, 1, 0, &b), KSEM_EINVAL);   /* aynı rank */
    EXPECT(ksem_wait(m, a), KSEM_ENOTREG);
    EXPECT(ksem_post(m, a), KSEM_ENOTREG);
    EXPECT(ksem_worker_unregister(m), KSEM_ENOTREG);
    OK(ksem_worker_register(m));
    EXPECT(ksem_worker_register(m), KSEM_EINVAL);
    EXPECT(ksem_post(m, a), KSEM_ENOTOWNER);
    EXPECT(ksem_wait(m, -1), KSEM_EINVAL);
    EXPECT(ksem_wait(m, KSEM_MAX_SEMS), KSEM_EINVAL);
    OK(ksem_wait(m, a));
    EXPECT(ksem_destroy(m, a), KSEM_EBUSY);
    EXPECT(ksem_worker_unregister(m), KSEM_EBUSY);
    OK(ksem_post(m, a));
    OK(ksem_destroy(m, a));
    EXPECT(ksem_wait(m, a), KSEM_EINVAL);
    OK(ksem_worker_unregister(m));
    OK(ksem_manager_destroy(m));
}

static const struct {
    const char *name;
    void (*fn)(void);
} tests[] = {
    { "tek erişim: 20 iş parçacığı",          test_exclusive_threads },
    { "tek erişim: 10 süreç",                 test_exclusive_processes },
    { "kapasite 3: aynı anda en fazla 3",     test_capacity },
    { "sınır: 21. iş parçacığı reddedilir",   test_thread_limit },
    { "sınır: 11. süreç reddedilir",          test_process_limit },
    { "sınır: 33. semafor reddedilir",        test_semaphore_limit },
    { "deadlock: yemek yiyen filozoflar",     test_philosophers },
    { "deadlock: sıra kuralları",             test_order_rules },
    { "bekleme: geliş sırası korunur",        test_fifo },
    { "bekleme: süre dolumu ve sinyaller",    test_timeout_and_signal },
    { "çöken süreç diğerlerini kilitlemez",   test_crashed_holder },
    { "hatalı kullanım hata kodu döndürür",   test_misuse },
};

int main(void)
{
    enum { COUNT = sizeof tests / sizeof tests[0] };
    int failed = 0;
    for (int i = 0; i < COUNT; i++) {
        fflush(stdout);
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            return 1;
        }
        if (pid == 0) {
            alarm(TEST_TIMEOUT_S);
            tests[i].fn();
            _exit(0);
        }
        int st;
        waitpid(pid, &st, 0);
        const char *result = "GEÇTİ";
        if (st != 0) {
            failed++;
            result = WIFSIGNALED(st) && WTERMSIG(st) == SIGALRM
                   ? "KİLİTLENDİ" : "KALDI";
        }
        printf("[%s] %s\n", result, tests[i].name);
    }
    printf("%d testten %d tanesi geçti\n", COUNT, COUNT - failed);
    return failed != 0;
}
