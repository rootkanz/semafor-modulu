# Semafor modülü

Linux için C ile yazılmış bir semafor modülü. En fazla 10 süreci ya da 20 iş
parçacığını koordine eder, tek erişimi sağlar ve deadlock'a yol açacak
istekleri reddeder. Hazır `sem_t` kullanılmaz.

## Derleme ve çalıştırma

`gcc` ve `make` gerekir.

```sh
make                              # kütüphane ve örnekler
make test                         # testler
./examples/uretici_tuketici       # 5 iş parçacığı, ortak tampon
./examples/yazici_surecler        # 10 süreç, tek yazıcı
```

## Kullanım

```c
ksem_manager_t *m;
ksem_id_t yazici;

ksem_manager_create(KSEM_MODE_THREAD, &m);
ksem_create_resource(m, 1, 0, &yazici);   /* kapasite 1, sıra numarası 0 */

/* her iş parçacığında: */
ksem_worker_register(m);
if (ksem_wait(m, yazici) == KSEM_OK) {
    /* yazıcıyı yalnızca bu iş parçacığı kullanıyor */
    ksem_post(m, yazici);
}
ksem_worker_unregister(m);

/* bütün iş parçacıkları bitince: */
ksem_manager_destroy(m);
```

Kendi programınızı derlemek için:
`gcc -Iinclude -pthread program.c libksem.a`

## Dikkat edilecekler

- Birden çok kaynak gerekiyorsa küçük `rank` değerinden büyüğe doğru alın. Ters
  sırada istek `KSEM_EDEADLOCK` döndürür. Bu durumda eldekini bırakıp doğru
  sırayla yeniden deneyin.
- Dönüş değerini her zaman kontrol edin. `KSEM_OK` dışında bir sonuç, kaynağın
  alınmadığı anlamına gelir.
- Kaynağı tutan süreç çökerse kaynak serbest kalmaz. Bu olasılık varsa
  `ksem_wait` yerine `ksem_timedwait` kullanın.
- Süreç modunda yöneticiyi ve semaforları `fork()` çağrısından önce oluşturun.

Kuralların gerekçesi `TASARIM.md`, bütün fonksiyonlar `include/ksem.h` içindedir.
