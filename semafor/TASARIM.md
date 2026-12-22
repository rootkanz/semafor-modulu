# Semafor modülü tasarımı

Hedef platform Linux, dil C11, kütüphane pthread. Arayüz: `include/ksem.h`.

## Gereksinimler nasıl karşılanıyor

| Gereksinim | Çözüm |
|---|---|
| Deadlock engellenmeli | Kaynaklar yalnızca artan sırayla alınabilir. Sırayı bozan istek beklemeye girmeden `KSEM_EDEADLOCK` ile reddedilir. |
| Tek kaynağa tek erişim | Kapasitesi 1 olan kaynak semaforu. Kaynağı yalnızca tutan işçi bırakabilir. |
| En fazla 10 süreç ya da 20 iş parçacığı | Her işçi modüle kaydolur. Sınır dolduğunda kayıt `KSEM_ELIMIT` döndürür. |

"Ya da" ifadesi iki ayrı mod olarak yorumlandı: yönetici ya süreç ya da iş parçacığı modunda açılır.
Kaydolan her iş parçacığı veya süreç sayılır; ana program da kaydolursa buna dahildir.

## İki semafor türü

- **Kaynak semaforu:** Yazıcı veya dosya gibi paylaşılan bir şeyi korur. Sahibi ve sıra numarası (`rank`) vardır.
- **Sinyal semaforu:** "Tamponda veri var" gibi bir olayı bildirir. Sahibi yoktur, herhangi bir işçi `ksem_post` çağırabilir.

## Deadlock neden oluşamaz

Kaynak deadlock'u için işçilerin birbirini halka biçiminde beklemesi gerekir. Üç kural bunu engeller:

1. Bir işçi, yalnızca elindeki en büyük `rank` değerinden daha büyük `rank` değerli bir kaynağı isteyebilir.
2. Bu kuralın sonucu olarak aynı kaynaktan ikinci bir birim istenemez.
3. Kaynak tutan bir işçi sinyal semaforunda bekleyemez.

Bekleme halkası oluşsaydı `rank` değerleri halka boyunca sürekli artıp başa dönmek zorunda kalırdı. Bu imkânsızdır.

`ksem_trywait` ve `ksem_timedwait` de aynı kurallara uyar.

## İç yapı

- `sem_t` kullanılmaz. Semafor; sayaç, `pthread_mutex_t` ve `pthread_cond_t` ile kurulur.
- Yönetici `mmap` ile paylaşımlı bellekte durur, mutex ve koşul değişkenleri süreçler arası paylaşıma açıktır. Aynı kod iki modda da çalışır.
- Bekleyenler geliş sırasına göre (FIFO) alınır, böylece bir işçi sürekli atlanmaz.
- Süreler sistem saatinin değişmesinden etkilenmeyen `CLOCK_MONOTONIC` ile ölçülür.

## Sınırlar

- Hiç gönderilmeyen bir sinyali bekleyen işçi sonsuza kadar bekler. Bu durumda `ksem_timedwait` kullanılmalıdır.
- Kaynak tutan bir işçi onu bırakmadan çökerse kaynak kendiliğinden serbest kalmaz.
- Süreç modu yalnızca aynı programdan `fork()` ile oluşturulan süreçleri kapsar.
- Deadlock garantisi yalnızca bu modülün semaforları içindir. Ayrıca kullanılan başka kilitleri kapsamaz.
