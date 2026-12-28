# Semafor modülü

C ile yazılmış basit bir semafor. Linux'ta çalışır, `gcc` ve `make` gerekir.

## Fonksiyonlar

| Fonksiyon | Ne yapar |
|---|---|
| `semaphore_init(&S, değer)` | Semaforu başlatır |
| `semaphore_wait(&S)` | Sayaç 0 ise bekler, sonra 1 azaltır |
| `semaphore_signal(&S)` | Sayacı 1 artırır, bekleyen birini uyandırır |
| `semaphore_wait_two(&A, &B)` | İki kaynağı hep aynı sırayla alır, deadlock'u önler |

Derste `wait(S)` ve `signal(S)` diye geçen işlemlerdir. C kütüphanesinde bu
adlar başka işler için kullanıldığından başlarına `semaphore_` eklendi.

## Çalıştırma

```sh
make                          # örnekleri derler
make test                     # testleri çalıştırır
./ornek1_sayac                # semaforsuz ve semaforlu sayaç
./ornek2_uretici_tuketici     # üretici-tüketici
./ornek3_filozoflar           # deadlock önleme
./ornek4_surecler             # 12 süreç, aynı anda en fazla 10
./ornek5_filozoflar_masa      # filozoflar, ikinci çözüm: masada en fazla 4 kişi
./ornek6_banker               # Banker algoritması
```

## Projenin koşulları

- **Deadlock:** İki kaynak gerekiyorsa `semaphore_wait_two` kullanılır. Küçük
  numaralı semafor hep önce alındığı için bekleme halkası oluşmaz.
- **Tek kaynağa tek erişim:** Semafor 1 ile başlatılır.
- **10 süreç ya da 20 iş parçacığı:** 10 ya da 20 ile başlatılan bir semafor
  kullanılır. Fazladan gelen, yer açılana kadar bekler.

## Sınırlar

- İki kaynak `semaphore_wait_two` yerine ayrı ayrı ve ters sırayla alınırsa
  deadlock olabilir.
- 10 ve 20 sınırı, her iş parçacığı veya süreç işe başlarken `wait`, bitince
  `signal` çağırırsa geçerlidir.
- Semaforu tutan bir süreç çökerse `signal` çağrılmaz, bekleyenler bekler.
