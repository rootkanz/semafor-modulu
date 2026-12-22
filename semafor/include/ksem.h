/*
 * ksem.h - Semafor tabanlı eşzamanlama modülü (Linux, C11, pthread)
 *
 * Kurallar ve gerekçeleri için TASARIM.md dosyasına bakın.
 */
#ifndef KSEM_H
#define KSEM_H

#ifdef __cplusplus
extern "C" {
#endif

#define KSEM_MAX_PROCESSES 10  /* süreç modunda en fazla kayıtlı işçi */
#define KSEM_MAX_THREADS   20  /* iş parçacığı modunda en fazla kayıtlı işçi */
#define KSEM_MAX_SEMS      32  /* bir yöneticideki en fazla semafor */

typedef enum {
    KSEM_MODE_PROCESS,  /* işçiler fork() ile oluşturulan süreçlerdir */
    KSEM_MODE_THREAD    /* işçiler aynı sürecin iş parçacıklarıdır */
} ksem_mode_t;

/* Başarıda KSEM_OK, hatada negatif bir kod döner. */
typedef enum {
    KSEM_OK         =  0,
    KSEM_EINVAL     = -1,  /* geçersiz parametre veya semafor */
    KSEM_ELIMIT     = -2,  /* işçi veya semafor sınırı doldu */
    KSEM_ENOTREG    = -3,  /* çağıran işçi kayıtlı değil */
    KSEM_EDEADLOCK  = -4,  /* istek deadlock kuralını bozuyor, reddedildi */
    KSEM_ENOTOWNER  = -5,  /* kaynağı tutmayan işçi bırakmaya çalıştı */
    KSEM_EAGAIN     = -6,  /* trywait: şu anda alınamıyor */
    KSEM_ETIMEDOUT  = -7,  /* timedwait: süre doldu */
    KSEM_EBUSY      = -8,  /* hâlâ kullanımda */
    KSEM_EOVERFLOW  = -9,  /* sinyal sayacı üst sınırda */
    KSEM_ESYS       = -10  /* işletim sistemi çağrısı başarısız */
} ksem_status_t;

typedef struct ksem_manager ksem_manager_t;  /* içeriği gizlidir */
typedef int ksem_id_t;                       /* 0 veya büyük: geçerli semafor */

/* --- Yönetici --- */

/* Süreç modunda fork() çağrılarından önce oluşturulmalıdır. */
ksem_status_t ksem_manager_create(ksem_mode_t mode, ksem_manager_t **out);
/*
 * Yalnızca yöneticiyi oluşturan süreç, bütün işçiler bittikten (join/wait)
 * sonra çağırır. Kayıtlı işçi varsa KSEM_EBUSY döner.
 */
ksem_status_t ksem_manager_destroy(ksem_manager_t *m);

/* --- İşçi kaydı: 10 süreç / 20 iş parçacığı sınırı burada uygulanır --- */

/*
 * Her işçi kendisi çağırır. Sınır doluysa KSEM_ELIMIT, zaten kayıtlıysa
 * KSEM_EINVAL döner. Süreç modunda yalnızca sürecin ana iş parçacığı kaydolur.
 */
ksem_status_t ksem_worker_register(ksem_manager_t *m);
/* İşçi hâlâ bir kaynak tutuyorsa KSEM_EBUSY döner. */
ksem_status_t ksem_worker_unregister(ksem_manager_t *m);

/* --- Semafor oluşturma --- */

/*
 * Kaynak semaforu. capacity = 1 ise ikili semafordur: kaynağa aynı anda
 * yalnızca bir işçi erişir. rank, kaynağın alınma sırasıdır (0 veya büyük,
 * yönetici içinde benzersiz).
 */
ksem_status_t ksem_create_resource(ksem_manager_t *m, unsigned capacity,
                                   int rank, ksem_id_t *out);
/* Sinyal semaforu: olay bildirmek içindir, sahibi yoktur. */
ksem_status_t ksem_create_signal(ksem_manager_t *m, unsigned initial,
                                 unsigned max, ksem_id_t *out);
/* Tutan veya bekleyen işçi varsa KSEM_EBUSY döner. */
ksem_status_t ksem_destroy(ksem_manager_t *m, ksem_id_t id);

/* --- İşlemler (çağıran işçi kayıtlı olmalıdır) --- */

ksem_status_t ksem_wait(ksem_manager_t *m, ksem_id_t id);       /* P */
ksem_status_t ksem_trywait(ksem_manager_t *m, ksem_id_t id);
ksem_status_t ksem_timedwait(ksem_manager_t *m, ksem_id_t id,
                             unsigned timeout_ms);
ksem_status_t ksem_post(ksem_manager_t *m, ksem_id_t id);       /* V */

const char *ksem_strerror(ksem_status_t status);

#ifdef __cplusplus
}
#endif
#endif
