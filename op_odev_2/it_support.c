/* ============================================================
 * it_support.c
 * CENG-302 Operating Systems - Project 2
 * Problem 1: Sleeping IT Support Simulation
 *
 * Açıklama:
 *   2 IT uzmanı thread olarak çalışır. Kuyruk boşsa uyurlar.
 *   Yeni ticket gelince uyanır, işler, tekrar kontrol ederler.
 *   Kuyruk doluysa (5/5) yeni ticket düşürülür.
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

/* ── Sabitler ─────────────────────────────────────────────── */
#define MAX_QUEUE       5   /* Bekleme kuyruğunun maksimum kapasitesi */
#define NUM_SPECIALISTS 2   /* Eş zamanlı çalışan IT uzmanı sayısı   */
#define NUM_TICKETS     12  /* Simülasyonda oluşturulacak toplam ticket */

/* ── Kuyruk yapısı (Circular Buffer) ─────────────────────── */
int ticket_queue[MAX_QUEUE]; /* Bekleyen ticket ID'lerini tutan dizi  */
int queue_count = 0;         /* Kuyrukta şu an bekleyen ticket sayısı */
int queue_head  = 0;         /* Kuyruğun başı (okunacak yer)          */
int queue_tail  = 0;         /* Kuyruğun sonu (yazılacak yer)         */

/* ── Senkronizasyon araçları ──────────────────────────────── */
pthread_mutex_t mutex      = PTHREAD_MUTEX_INITIALIZER; /* Kuyruk erişim kilidi       */
pthread_cond_t  has_ticket = PTHREAD_COND_INITIALIZER;  /* Uzmanları uyandıran sinyal */

/* ── Sayaçlar ─────────────────────────────────────────────── */
int next_ticket_id   = 1; /* Bir sonraki ticket'a verilecek ID */
int dropped_count    = 0; /* Düşürülen ticket sayısı           */
int processed_count  = 0; /* İşlenen ticket sayısı             */

/* ============================================================
 * specialist_thread()
 * Her uzman sürekli döngüde çalışır:
 * Kuyruk boşsa uyur, ticket gelince uyanır, işler, tekrar kontrol eder.
 * ============================================================ */
void *specialist_thread(void *arg) {
    int specialist_id = *((int *)arg);

    while (1) {
        /* 1. Kuyruğa erişmek için kilidi al */
        pthread_mutex_lock(&mutex);

        /* 2. Kuyruk boşsa uyu (while → sahte uyanmaya karşı koruma) */
        while (queue_count == 0) {
            printf("  [Uzman %d]  Kuyruk boş, uyuyorum...\n", specialist_id);
            pthread_cond_wait(&has_ticket, &mutex);
            /* pthread_cond_wait: mutex'i bırakır ve uyur.
             * Sinyal gelince mutex'i tekrar kilitleyerek devam eder. */
        }

        /* 3. Kuyruktan ticket al (FIFO) */
        int ticket_id = ticket_queue[queue_head];
        queue_head = (queue_head + 1) % MAX_QUEUE; /* Dairesel ilerleme */
        queue_count--;

        printf("  [Uzman %d]  Ticket #%d alındı. Kuyrukta kalan: %d/%d\n",
               specialist_id, ticket_id, queue_count, MAX_QUEUE);

        /* 4. Kilidi serbest bırak (işlem sırasında başkaları kuyruğa erişebilsin) */
        pthread_mutex_unlock(&mutex);

        /* 5. Ticket'ı işle */
        printf("  [Uzman %d]   Ticket #%d işleniyor...\n", specialist_id, ticket_id);
        usleep(800000); /* 0.8 saniye → ticket işleme süresi simülasyonu */

        /* 6. İşlem tamamlandı, sayacı güncelle */
        pthread_mutex_lock(&mutex);
        processed_count++;
        pthread_mutex_unlock(&mutex);

        printf("  [Uzman %d]  Ticket #%d tamamlandı.\n", specialist_id, ticket_id);
    }

    return NULL;
}

/* ============================================================
 * ticket_thread()
 * Her ticket thread'i kuyruğa girmeye çalışır.
 * Kuyruk doluysa ticket düşürülür, boşsa eklenir ve uzman uyandırılır.
 * ============================================================ */
void *ticket_thread(void *arg) {
    int ticket_id = *((int *)arg);

    /* 1. Kuyruğa erişmek için kilidi al */
    pthread_mutex_lock(&mutex);

    /* 2. Kuyruk dolu mu? */
    if (queue_count >= MAX_QUEUE) {
        /* Kuyruk dolu → ticket düşürülür */
        dropped_count++;
        printf("  [Ticket #%2d]  DÜŞÜRÜLDÜ - Kuyruk dolu! (%d/%d)\n",
               ticket_id, queue_count, MAX_QUEUE);
        pthread_mutex_unlock(&mutex);
        return NULL;
    }

    /* 3. Kuyruğa ekle (FIFO: kuyruğun sonuna yaz) */
    ticket_queue[queue_tail] = ticket_id;
    queue_tail = (queue_tail + 1) % MAX_QUEUE; /* Dairesel ilerleme */
    queue_count++;

    printf("  [Ticket #%2d]  Kuyruğa eklendi. (Kuyruk: %d/%d)\n",
           ticket_id, queue_count, MAX_QUEUE);

    /* 4. Uyuyan bir uzmanı uyandır (1 ticket → 1 uzman yeterli) */
    pthread_cond_signal(&has_ticket);

    /* 5. Kilidi serbest bırak */
    pthread_mutex_unlock(&mutex);

    return NULL;
}

/* ============================================================
 * main()
 * Uzman thread'lerini başlatır, aralıklı ticket'lar oluşturur,
 * tüm thread'lerin bitmesini bekler ve programı sonlandırır.
 * ============================================================ */
int main() {
    printf("\n╔══════════════════════════════════════════════╗\n");
    printf("║   Sleeping IT Support Simülasyonu Başlıyor  ║\n");
    printf("╚══════════════════════════════════════════════╝\n\n");

    /* ── 1. Uzman thread'lerini oluştur ── */
    pthread_t specialists[NUM_SPECIALISTS];
    int specialist_ids[NUM_SPECIALISTS];

    for (int i = 0; i < NUM_SPECIALISTS; i++) {
        specialist_ids[i] = i + 1;
        pthread_create(&specialists[i], NULL, specialist_thread, &specialist_ids[i]);
    }

    /* Uzmanların başlayıp uyku moduna girmesi için kısa bekle */
    usleep(100000);

    /* ── 2. Ticket thread'lerini aralıklı oluştur ── */
    pthread_t tickets[NUM_TICKETS];
    int ticket_ids[NUM_TICKETS];

    printf("--- Ticket'lar gönderiliyor ---\n\n");

    for (int i = 0; i < NUM_TICKETS; i++) {
        ticket_ids[i] = next_ticket_id++;
        pthread_create(&tickets[i], NULL, ticket_thread, &ticket_ids[i]);

        /* Ticket gönderim aralıkları:
         * Her 4 ticket'ta bir 1.5 sn bekle → uzmanlar kuyruğu temizler
         * Diğerleri 0.1 sn arayla gelir   → kuyruk dolar, bazıları düşer */
        if (i % 4 == 3) {
            usleep(1500000); /* 1.5 saniye bekle */
        } else {
            usleep(100000);  /* 0.1 saniye bekle */
        }
    }

    /* ── 3. Tüm ticket thread'lerinin bitmesini bekle ── */
    for (int i = 0; i < NUM_TICKETS; i++) {
        pthread_join(tickets[i], NULL);
    }

    /* ── 4. Uzmanların kalan ticket'ları işlemesi için bekle ── */
    sleep(3);

    /* ── 5. Özet istatistik ── */
    printf("\n╔══════════════════════════════════════════════╗\n");
    printf("║            Simülasyon Tamamlandı             ║\n");
    printf("╠══════════════════════════════════════════════╣\n");
    printf("║  Toplam oluşturulan ticket : %-3d             ║\n", NUM_TICKETS);
    printf("║  Başarıyla işlenen ticket  : %-3d             ║\n", processed_count);
    printf("║  Düşürülen ticket          : %-3d             ║\n", dropped_count);
    printf("╚══════════════════════════════════════════════╝\n\n");

    /* ── 6. Senkronizasyon araçlarını temizle ── */
    pthread_mutex_destroy(&mutex);
    pthread_cond_destroy(&has_ticket);

    return 0;
}