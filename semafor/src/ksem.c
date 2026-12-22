/* ksem.c - Semafor modülünün gerçekleştirimi. Kurallar: TASARIM.md */
#define _GNU_SOURCE
#include "ksem.h"

#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define MAX_WORKERS KSEM_MAX_THREADS  /* iki sınırın büyüğü */

_Static_assert(KSEM_MAX_PROCESSES <= MAX_WORKERS, "işçi dizisi yetersiz");

typedef enum { SEM_FREE = 0, SEM_RESOURCE, SEM_SIGNAL } sem_kind_t;

typedef struct {
    pid_t tid;                   /* 0: boş yer */
    bool granted;                /* beklediği semafor kendisine verildi */
    bool holds[KSEM_MAX_SEMS];   /* tuttuğu kaynaklar */
    pthread_cond_t wake;
} worker_t;

typedef struct {
    sem_kind_t kind;
    unsigned value;              /* boş birim veya bekleyen sinyal sayısı */
    unsigned max;
    int rank;                    /* yalnızca kaynaklar için */
    int queue[MAX_WORKERS];      /* bekleyen işçiler, geliş sırasıyla */
    int queue_len;
} sem_entry_t;

struct ksem_manager {
    pthread_mutex_t lock;        /* aşağıdaki bütün alanları korur */
    ksem_mode_t mode;
    pid_t creator;
    int worker_limit;
    int worker_count;
    worker_t workers[MAX_WORKERS];
    sem_entry_t sems[KSEM_MAX_SEMS];
};

static pid_t current_tid(void)
{
    return (pid_t)syscall(SYS_gettid);
}

/*
 * Mutex "robust" türündedir: bir süreç kilidi tutarken ölürse diğerleri sonsuza
 * kadar beklemez. Veriler yarım kalmış olabileceği için kilit onarılmaz ve
 * sonraki bütün çağrılar KSEM_ESYS döndürür.
 */
static ksem_status_t lock_manager(ksem_manager_t *m)
{
    int rc = pthread_mutex_lock(&m->lock);
    if (rc == EOWNERDEAD)
        pthread_mutex_unlock(&m->lock);
    return rc == 0 ? KSEM_OK : KSEM_ESYS;
}

static ksem_status_t unlock_with(ksem_manager_t *m, ksem_status_t status)
{
    pthread_mutex_unlock(&m->lock);
    return status;
}

/* Bundan sonraki yardımcılar kilit tutulurken çağrılır. */

static int find_worker(const ksem_manager_t *m, pid_t tid)
{
    for (int i = 0; i < m->worker_limit; i++)
        if (m->workers[i].tid == tid)
            return i;
    return -1;
}

static sem_entry_t *find_sem(ksem_manager_t *m, ksem_id_t id)
{
    if (id < 0 || id >= KSEM_MAX_SEMS || m->sems[id].kind == SEM_FREE)
        return NULL;
    return &m->sems[id];
}

/* Deadlock kuralı: yalnızca eldeki bütün kaynaklardan büyük rank istenebilir. */
static bool order_allows(const ksem_manager_t *m, const worker_t *w,
                         const sem_entry_t *s)
{
    for (int i = 0; i < KSEM_MAX_SEMS; i++) {
        if (!w->holds[i])
            continue;
        if (s->kind == SEM_SIGNAL || s->rank <= m->sems[i].rank)
            return false;
    }
    return true;
}

static void queue_remove(sem_entry_t *s, int worker)
{
    int i = 0;
    while (i < s->queue_len && s->queue[i] != worker)
        i++;
    if (i == s->queue_len)
        return;
    s->queue_len--;
    memmove(&s->queue[i], &s->queue[i + 1],
            (size_t)(s->queue_len - i) * sizeof s->queue[0]);
}

/* Bir birimi sıradaki işçiye doğrudan verir; bekleyen yoksa sayacı artırır. */
static void release_unit(ksem_manager_t *m, ksem_id_t id)
{
    sem_entry_t *s = &m->sems[id];
    if (s->queue_len == 0) {
        s->value++;
        return;
    }
    int next = s->queue[0];
    queue_remove(s, next);
    worker_t *w = &m->workers[next];
    if (s->kind == SEM_RESOURCE)
        w->holds[id] = true;
    w->granted = true;
    pthread_cond_signal(&w->wake);
}

/* --- Yönetici --- */

static bool init_sync(ksem_manager_t *m)
{
    pthread_mutexattr_t ma;
    if (pthread_mutexattr_init(&ma) != 0)
        return false;
    bool ok = pthread_mutexattr_setpshared(&ma, PTHREAD_PROCESS_SHARED) == 0
           && pthread_mutexattr_setrobust(&ma, PTHREAD_MUTEX_ROBUST) == 0
           && pthread_mutex_init(&m->lock, &ma) == 0;
    pthread_mutexattr_destroy(&ma);
    if (!ok)
        return false;

    pthread_condattr_t ca;
    if (pthread_condattr_init(&ca) != 0) {
        pthread_mutex_destroy(&m->lock);
        return false;
    }
    ok = pthread_condattr_setpshared(&ca, PTHREAD_PROCESS_SHARED) == 0
      && pthread_condattr_setclock(&ca, CLOCK_MONOTONIC) == 0;
    int ready = 0;
    while (ok && ready < MAX_WORKERS) {
        ok = pthread_cond_init(&m->workers[ready].wake, &ca) == 0;
        if (ok)
            ready++;
    }
    pthread_condattr_destroy(&ca);
    if (!ok) {
        while (ready > 0)
            pthread_cond_destroy(&m->workers[--ready].wake);
        pthread_mutex_destroy(&m->lock);
    }
    return ok;
}

ksem_status_t ksem_manager_create(ksem_mode_t mode, ksem_manager_t **out)
{
    if (!out || (mode != KSEM_MODE_PROCESS && mode != KSEM_MODE_THREAD))
        return KSEM_EINVAL;

    /* Anonim bellek sıfırlanmış gelir: bütün yerler boş başlar. */
    ksem_manager_t *m = mmap(NULL, sizeof *m, PROT_READ | PROT_WRITE,
                             MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (m == MAP_FAILED)
        return KSEM_ESYS;
    m->mode = mode;
    m->creator = getpid();
    m->worker_limit = mode == KSEM_MODE_PROCESS ? KSEM_MAX_PROCESSES
                                                : KSEM_MAX_THREADS;
    if (!init_sync(m)) {
        munmap(m, sizeof *m);
        return KSEM_ESYS;
    }
    *out = m;
    return KSEM_OK;
}

ksem_status_t ksem_manager_destroy(ksem_manager_t *m)
{
    if (!m || m->creator != getpid())
        return KSEM_EINVAL;
    ksem_status_t st = lock_manager(m);
    if (st != KSEM_OK)
        return st;
    if (m->worker_count > 0)
        return unlock_with(m, KSEM_EBUSY);
    pthread_mutex_unlock(&m->lock);

    for (int i = 0; i < MAX_WORKERS; i++)
        pthread_cond_destroy(&m->workers[i].wake);
    pthread_mutex_destroy(&m->lock);
    munmap(m, sizeof *m);
    return KSEM_OK;
}

/* --- İşçi kaydı --- */

ksem_status_t ksem_worker_register(ksem_manager_t *m)
{
    if (!m)
        return KSEM_EINVAL;
    pid_t tid = current_tid();
    if (m->mode == KSEM_MODE_PROCESS ? tid != getpid()
                                     : m->creator != getpid())
        return KSEM_EINVAL;
    ksem_status_t st = lock_manager(m);
    if (st != KSEM_OK)
        return st;
    if (find_worker(m, tid) >= 0)
        return unlock_with(m, KSEM_EINVAL);
    int slot = find_worker(m, 0);
    if (slot < 0)
        return unlock_with(m, KSEM_ELIMIT);
    m->workers[slot].tid = tid;
    m->worker_count++;
    return unlock_with(m, KSEM_OK);
}

ksem_status_t ksem_worker_unregister(ksem_manager_t *m)
{
    if (!m)
        return KSEM_EINVAL;
    ksem_status_t st = lock_manager(m);
    if (st != KSEM_OK)
        return st;
    int self = find_worker(m, current_tid());
    if (self < 0)
        return unlock_with(m, KSEM_ENOTREG);
    for (int i = 0; i < KSEM_MAX_SEMS; i++)
        if (m->workers[self].holds[i])
            return unlock_with(m, KSEM_EBUSY);
    m->workers[self].tid = 0;
    m->worker_count--;
    return unlock_with(m, KSEM_OK);
}

/* --- Semafor oluşturma --- */

static ksem_status_t create_sem(ksem_manager_t *m, sem_kind_t kind,
                                unsigned value, unsigned max, int rank,
                                ksem_id_t *out)
{
    ksem_status_t st = lock_manager(m);
    if (st != KSEM_OK)
        return st;
    int slot = -1;
    for (int i = 0; i < KSEM_MAX_SEMS; i++) {
        const sem_entry_t *s = &m->sems[i];
        if (s->kind == SEM_FREE) {
            if (slot < 0)
                slot = i;
        } else if (kind == SEM_RESOURCE && s->kind == SEM_RESOURCE
                   && s->rank == rank) {
            return unlock_with(m, KSEM_EINVAL);
        }
    }
    if (slot < 0)
        return unlock_with(m, KSEM_ELIMIT);
    m->sems[slot] = (sem_entry_t){
        .kind = kind, .value = value, .max = max, .rank = rank
    };
    *out = slot;
    return unlock_with(m, KSEM_OK);
}

ksem_status_t ksem_create_resource(ksem_manager_t *m, unsigned capacity,
                                   int rank, ksem_id_t *out)
{
    if (!m || !out || capacity == 0 || rank < 0)
        return KSEM_EINVAL;
    return create_sem(m, SEM_RESOURCE, capacity, capacity, rank, out);
}

ksem_status_t ksem_create_signal(ksem_manager_t *m, unsigned initial,
                                 unsigned max, ksem_id_t *out)
{
    if (!m || !out || max == 0 || initial > max)
        return KSEM_EINVAL;
    return create_sem(m, SEM_SIGNAL, initial, max, 0, out);
}

ksem_status_t ksem_destroy(ksem_manager_t *m, ksem_id_t id)
{
    if (!m)
        return KSEM_EINVAL;
    ksem_status_t st = lock_manager(m);
    if (st != KSEM_OK)
        return st;
    sem_entry_t *s = find_sem(m, id);
    if (!s)
        return unlock_with(m, KSEM_EINVAL);
    if (s->queue_len > 0 || (s->kind == SEM_RESOURCE && s->value < s->max))
        return unlock_with(m, KSEM_EBUSY);
    s->kind = SEM_FREE;
    return unlock_with(m, KSEM_OK);
}

/* --- Bekleme ve bırakma --- */

static struct timespec deadline_after(unsigned ms)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    t.tv_sec += ms / 1000;
    t.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (t.tv_nsec >= 1000000000L) {
        t.tv_sec++;
        t.tv_nsec -= 1000000000L;
    }
    return t;
}

/* block false ise beklemez; deadline NULL ise süresiz bekler. */
static ksem_status_t acquire(ksem_manager_t *m, ksem_id_t id, bool block,
                             const struct timespec *deadline)
{
    if (!m)
        return KSEM_EINVAL;
    ksem_status_t st = lock_manager(m);
    if (st != KSEM_OK)
        return st;
    int self = find_worker(m, current_tid());
    if (self < 0)
        return unlock_with(m, KSEM_ENOTREG);
    sem_entry_t *s = find_sem(m, id);
    if (!s)
        return unlock_with(m, KSEM_EINVAL);
    worker_t *w = &m->workers[self];
    if (!order_allows(m, w, s))
        return unlock_with(m, KSEM_EDEADLOCK);

    /* Birimler bekleyene doğrudan verildiği için value > 0 ise kuyruk boştur. */
    if (s->value > 0) {
        s->value--;
        if (s->kind == SEM_RESOURCE)
            w->holds[id] = true;
        return unlock_with(m, KSEM_OK);
    }
    if (!block)
        return unlock_with(m, KSEM_EAGAIN);

    w->granted = false;
    s->queue[s->queue_len++] = self;
    while (!w->granted) {
        int rc = deadline
            ? pthread_cond_timedwait(&w->wake, &m->lock, deadline)
            : pthread_cond_wait(&w->wake, &m->lock);
        if (rc == ETIMEDOUT && !w->granted) {
            queue_remove(s, self);
            return unlock_with(m, KSEM_ETIMEDOUT);
        }
        if (rc != 0 && rc != ETIMEDOUT) {
            /* Kilit sahibi öldü: ENOTRECOVERABLE ise kilit zaten bizde değil. */
            if (rc == EOWNERDEAD)
                pthread_mutex_unlock(&m->lock);
            return KSEM_ESYS;
        }
    }
    return unlock_with(m, KSEM_OK);
}

ksem_status_t ksem_wait(ksem_manager_t *m, ksem_id_t id)
{
    return acquire(m, id, true, NULL);
}

ksem_status_t ksem_trywait(ksem_manager_t *m, ksem_id_t id)
{
    return acquire(m, id, false, NULL);
}

ksem_status_t ksem_timedwait(ksem_manager_t *m, ksem_id_t id,
                             unsigned timeout_ms)
{
    struct timespec deadline = deadline_after(timeout_ms);
    return acquire(m, id, true, &deadline);
}

ksem_status_t ksem_post(ksem_manager_t *m, ksem_id_t id)
{
    if (!m)
        return KSEM_EINVAL;
    ksem_status_t st = lock_manager(m);
    if (st != KSEM_OK)
        return st;
    int self = find_worker(m, current_tid());
    if (self < 0)
        return unlock_with(m, KSEM_ENOTREG);
    sem_entry_t *s = find_sem(m, id);
    if (!s)
        return unlock_with(m, KSEM_EINVAL);
    if (s->kind == SEM_RESOURCE) {
        if (!m->workers[self].holds[id])
            return unlock_with(m, KSEM_ENOTOWNER);
        m->workers[self].holds[id] = false;
    } else if (s->value == s->max) {
        return unlock_with(m, KSEM_EOVERFLOW);
    }
    release_unit(m, id);
    return unlock_with(m, KSEM_OK);
}

const char *ksem_strerror(ksem_status_t status)
{
    switch (status) {
    case KSEM_OK:        return "başarılı";
    case KSEM_EINVAL:    return "geçersiz parametre veya semafor";
    case KSEM_ELIMIT:    return "işçi veya semafor sınırı doldu";
    case KSEM_ENOTREG:   return "işçi kayıtlı değil";
    case KSEM_EDEADLOCK: return "deadlock kuralı ihlali, istek reddedildi";
    case KSEM_ENOTOWNER: return "kaynak bu işçide değil";
    case KSEM_EAGAIN:    return "semafor şu anda alınamıyor";
    case KSEM_ETIMEDOUT: return "bekleme süresi doldu";
    case KSEM_EBUSY:     return "hâlâ kullanımda";
    case KSEM_EOVERFLOW: return "sinyal sayacı üst sınırda";
    case KSEM_ESYS:      return "sistem çağrısı başarısız";
    }
    return "bilinmeyen hata";
}
