/* ============================================================
 * ai_researchers.c
 * CENG-302 Operating Systems - Project 2
 * Problem 2: AI Researchers and GPUs Simulation
 *
 * Açıklama:
 *   5 AI araştırmacısı ya "Veri Analizi" (düşünme) ya da
 *   "Model Eğitimi" (eğitim) yapar. Model eğitmek için
 *   2 bitişik GPU gerekir. 5 paylaşımlı GPU vardır.
 *
 *   Kullanım: ./ai_researchers <mod>
 *     Mod 1 — Maximum n-1 Researchers
 *     Mod 2 — GPU Availability Check
 *     Mod 3 — Asymmetric Resource Acquisition
 *     Mod 4 — Right-GPU Preference
 * ============================================================ */

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>

/* ── Sabitler ─────────────────────────────────────────────── */
#define NUM_RESEARCHERS 5   /* Araştırmacı (thread) sayısı  */
#define NUM_GPUS        5   /* Paylaşımlı GPU sayısı        */
#define THINK_TIME      500000   /* Veri analizi süresi (0.5 sn) */
#define TRAIN_TIME      800000   /* Model eğitim süresi  (0.8 sn) */
#define ROUNDS          3        /* Her araştırmacının kaç tur döneceği */

/* ── Paylaşımlı GPU kaynakları ────────────────────────────── */
pthread_mutex_t gpu_mutex[NUM_GPUS]; /* Her GPU için ayrı kilit */

/* ── İstatistik sayaçları ─────────────────────────────────── */
int train_count[NUM_RESEARCHERS]; /* Her araştırmacının eğitim sayısı */
pthread_mutex_t stats_mutex = PTHREAD_MUTEX_INITIALIZER;

/* ── Mod seçimi ───────────────────────────────────────────── */
int current_mode = 0;

/* ── İleri bildirimler (forward declarations) ─────────────── */
void mode1_train(int id);   /* Max n-1 Researchers       */
void mode2_train(int id);   /* GPU Availability Check    */
void mode3_train(int id);   /* Asymmetric Acquisition    */
void mode4_train(int id);   /* Right-GPU Preference      */

/* ============================================================
 * gpu_left() / gpu_right()
 * Araştırmacı id'ye göre sol ve sağ GPU indekslerini döndürür.
 * GPU'lar dairesel: araştırmacı i → sol GPU: i, sağ GPU: (i+1)%5
 * ============================================================ */
static inline int gpu_left(int id)  { return id; }
static inline int gpu_right(int id) { return (id + 1) % NUM_GPUS; }

/* ============================================================
 * think()
 * Araştırmacı "Veri Analizi" moduna girer → belirli süre bekler.
 * ============================================================ */
void think(int id) {
    printf("  [Araştırmacı %d]  Veri analizi yapıyor...\n", id + 1);
    usleep(THINK_TIME);
}

/* ============================================================
 * researcher_thread()
 * Her araştırmacı ROUNDS kez:
 *   1. Veri analizi (düşün)
 *   2. Model eğitimi (moda göre GPU al → eğit → GPU bırak)
 * döngüsünü çalıştırır.
 * ============================================================ */
void *researcher_thread(void *arg) {
    int id = *((int *)arg);

    for (int r = 0; r < ROUNDS; r++) {

        /* — Veri Analizi — */
        think(id);

        /* — Model Eğitimi (moda göre farklı strateji) — */
        switch (current_mode) {
            case 1: mode1_train(id); break;
            case 2: mode2_train(id); break;
            case 3: mode3_train(id); break;
            case 4: mode4_train(id); break;
            default:
                fprintf(stderr, "Geçersiz mod: %d\n", current_mode);
                return NULL;
        }

        /* — İstatistiği güncelle — */
        pthread_mutex_lock(&stats_mutex);
        train_count[id]++;
        pthread_mutex_unlock(&stats_mutex);
    }

    printf("  [Araştırmacı %d]  %d tur tamamladı, çıkıyor.\n", id + 1, ROUNDS);
    return NULL;
}

/* ============================================================
 * MODE 1 — Maximum n-1 Researchers
 * (Öğrenci 2 tarafından doldurulacak)
 * ============================================================ */
sem_t table_sem; /* Masaya oturma izni semaforu */

void mode1_train(int id) {
    int left  = gpu_left(id);
    int right = gpu_right(id);

    /* 1. Masaya oturma izni al → en fazla N-1 (4) araştırmacı aynı anda
     *    sem_wait: sayaç > 0 ise 1 azaltıp geç; sayaç = 0 ise blokla.
     *    Bu sayede en az 1 GPU her zaman boşta kalır → deadlock imkânsız. */
    sem_wait(&table_sem);
    printf("  [Araştırmacı %d]  Masaya oturdu (Mod 1).\n", id + 1);

    /* 2. Sol GPU'yu kilitle */
    pthread_mutex_lock(&gpu_mutex[left]);
    printf("  [Araştırmacı %d]  Sol GPU-%d alındı.\n", id + 1, left);

    /* 3. Sağ GPU'yu kilitle */
    pthread_mutex_lock(&gpu_mutex[right]);
    printf("  [Araştırmacı %d]  Sağ GPU-%d alındı. Model eğitimi başlıyor...\n",
           id + 1, right);

    /* 4. Model eğitimi */
    usleep(TRAIN_TIME);
    printf("  [Araştırmacı %d]  Model eğitimi tamamlandı.\n", id + 1);

    /* 5. GPU'ları serbest bırak */
    pthread_mutex_unlock(&gpu_mutex[right]);
    pthread_mutex_unlock(&gpu_mutex[left]);

    /* 6. Masadan kalk → semaforu geri ver, başka biri oturabilir */
    sem_post(&table_sem);
    printf("  [Araştırmacı %d]  Masadan kalktı (Mod 1).\n", id + 1);
}

/* ============================================================
 * MODE 2 — GPU Availability Check
 * (Öğrenci 2 tarafından doldurulacak)
 * ============================================================ */
pthread_mutex_t availability_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t  gpus_available     = PTHREAD_COND_INITIALIZER;
int gpu_in_use[NUM_GPUS];  /* 0 = boş, 1 = meşgul */

void mode2_train(int id) {
    int left  = gpu_left(id);
    int right = gpu_right(id);

    /* 1. availability_mutex'i al → GPU durumlarına erişim kritik bölge */
    pthread_mutex_lock(&availability_mutex);

    /* 2. Her iki GPU da boş olana kadar bekle (while → sahte uyanmaya karşı) */
    while (gpu_in_use[left] || gpu_in_use[right]) {
        printf("  [Araştırmacı %d]  GPU-%d veya GPU-%d meşgul, bekleniyor...\n",
               id + 1, left, right);
        /* pthread_cond_wait: mutex'i bırakır ve uyur.
         * Başka biri GPU bırakınca sinyal gelir, mutex tekrar kilitlenir. */
        pthread_cond_wait(&gpus_available, &availability_mutex);
    }

    /* 3. Her iki GPU da boş → atomik olarak ikisini birden rezerve et
     *    (mutex hâlâ elimizde, başka araştırmacı aynı GPU'yu alamaz) */
    gpu_in_use[left]  = 1;
    gpu_in_use[right] = 1;
    printf("  [Araştırmacı %d]  GPU-%d ve GPU-%d alındı. Model eğitimi başlıyor...\n",
           id + 1, left, right);

    /* 4. Kritik bölgeden çık → diğerleri GPU durumunu kontrol edebilir */
    pthread_mutex_unlock(&availability_mutex);

    /* 5. Model eğitimi (mutex dışında → paralel eğitim mümkün) */
    usleep(TRAIN_TIME);
    printf("  [Araştırmacı %d]  Model eğitimi tamamlandı.\n", id + 1);

    /* 6. GPU'ları serbest bırak → bekleyenleri uyandır */
    pthread_mutex_lock(&availability_mutex);
    gpu_in_use[left]  = 0;
    gpu_in_use[right] = 0;
    printf("  [Araştırmacı %d]  GPU-%d ve GPU-%d bırakıldı.\n", id + 1, left, right);
    /* broadcast: birden fazla araştırmacı farklı GPU çifti bekliyor olabilir */
    pthread_cond_broadcast(&gpus_available);
    pthread_mutex_unlock(&availability_mutex);
}

/* ============================================================
 * MODE 3 — Asymmetric Resource Acquisition
 * (Öğrenci 3 tarafından doldurulacak)
 * ============================================================ */
void mode3_train(int id) {
    int left  = gpu_left(id);
    int right = gpu_right(id);

    /* Asimetrik kilit sırası: cyclic wait'i kırar.
     * Tek numaralılar (id+1 tek) sol→sağ, çift numaralılar sağ→sol alır.
     * En az bir araştırmacı farklı yönde ilerlediği için
     * dairesel bekleme zinciri kapanmaz → deadlock imkânsız. */
    if (id % 2 != 0) {
        /* Tek numaralı araştırmacı: önce sol, sonra sağ GPU */
        printf("  [Araştırmacı %d]  (Mod 3, tek) Sol→Sağ sırasıyla GPU alıyor.\n", id + 1);
        pthread_mutex_lock(&gpu_mutex[left]);
        printf("  [Araştırmacı %d]  Sol GPU-%d alındı.\n", id + 1, left);
        pthread_mutex_lock(&gpu_mutex[right]);
        printf("  [Araştırmacı %d]  Sağ GPU-%d alındı. Model eğitimi başlıyor...\n", id + 1, right);
    } else {
        /* Çift numaralı araştırmacı: önce sağ, sonra sol GPU */
        printf("  [Araştırmacı %d]  (Mod 3, çift) Sağ→Sol sırasıyla GPU alıyor.\n", id + 1);
        pthread_mutex_lock(&gpu_mutex[right]);
        printf("  [Araştırmacı %d]  Sağ GPU-%d alındı.\n", id + 1, right);
        pthread_mutex_lock(&gpu_mutex[left]);
        printf("  [Araştırmacı %d]  Sol GPU-%d alındı. Model eğitimi başlıyor...\n", id + 1, left);
    }

    /* Model eğitimi */
    usleep(TRAIN_TIME);
    printf("  [Araştırmacı %d]  Model eğitimi tamamlandı (Mod 3).\n", id + 1);

    /* GPU'ları serbest bırak */
    pthread_mutex_unlock(&gpu_mutex[right]);
    pthread_mutex_unlock(&gpu_mutex[left]);
    printf("  [Araştırmacı %d]  GPU-%d ve GPU-%d bırakıldı (Mod 3).\n", id + 1, left, right);
}

/* ============================================================
 * MODE 4 — Right-GPU Preference
 * (Öğrenci 3 tarafından doldurulacak)
 * ============================================================ */
void mode4_train(int id) {
    int left  = gpu_left(id);
    int right = gpu_right(id);

    /* Right-GPU Preference: Araştırmacı 1 (id=0) her zaman önce sağ GPU'yu alır.
     * Diğerleri standart sol→sağ protokolünü izler.
     * Araştırmacı 0'ın ters sırada alması döngüsel bekleme zincirini kırar
     * → deadlock imkânsız hale gelir. */
    if (id == 0) {
        /* Araştırmacı 1 (id=0): sağ GPU önce → sol GPU sonra */
        printf("  [Araştırmacı %d]  (Mod 4, özel) Sağ GPU öncelikli alıyor.\n", id + 1);
        pthread_mutex_lock(&gpu_mutex[right]);
        printf("  [Araştırmacı %d]  Sağ GPU-%d alındı.\n", id + 1, right);
        pthread_mutex_lock(&gpu_mutex[left]);
        printf("  [Araştırmacı %d]  Sol GPU-%d alındı. Model eğitimi başlıyor...\n", id + 1, left);
    } else {
        /* Diğer araştırmacılar: standart sol→sağ sırası */
        printf("  [Araştırmacı %d]  (Mod 4, standart) Sol→Sağ sırasıyla GPU alıyor.\n", id + 1);
        pthread_mutex_lock(&gpu_mutex[left]);
        printf("  [Araştırmacı %d]  Sol GPU-%d alındı.\n", id + 1, left);
        pthread_mutex_lock(&gpu_mutex[right]);
        printf("  [Araştırmacı %d]  Sağ GPU-%d alındı. Model eğitimi başlıyor...\n", id + 1, right);
    }

    /* Model eğitimi */
    usleep(TRAIN_TIME);
    printf("  [Araştırmacı %d]  Model eğitimi tamamlandı (Mod 4).\n", id + 1);

    /* GPU'ları serbest bırak */
    pthread_mutex_unlock(&gpu_mutex[right]);
    pthread_mutex_unlock(&gpu_mutex[left]);
    printf("  [Araştırmacı %d]  GPU-%d ve GPU-%d bırakıldı (Mod 4).\n", id + 1, left, right);
}

/* ============================================================
 * print_summary()
 * Simülasyon sonunda istatistikleri ekrana basar.
 * ============================================================ */
void print_summary() {
    printf("\n╔══════════════════════════════════════════════╗\n");
    printf("║        Simülasyon Tamamlandı (Mod %d)         ║\n", current_mode);
    printf("╠══════════════════════════════════════════════╣\n");
    for (int i = 0; i < NUM_RESEARCHERS; i++) {
        printf("║  Araştırmacı %d  →  %d eğitim tamamladı       ║\n",
               i + 1, train_count[i]);
    }
    printf("╚══════════════════════════════════════════════╝\n\n");
}

/* ============================================================
 * main()
 * Komut satırından mod alır, kaynakları başlatır,
 * thread'leri oluşturur, bekler ve özeti basar.
 * ============================================================ */
int main(int argc, char *argv[]) {

    /* ── 1. Mod kontrolü ── */
    if (argc != 2) {
        fprintf(stderr, "Kullanım: %s <mod (1-4)>\n", argv[0]);
        return EXIT_FAILURE;
    }
    current_mode = atoi(argv[1]);
    if (current_mode < 1 || current_mode > 4) {
        fprintf(stderr, "Hata: Mod 1-4 arasında olmalı.\n");
        return EXIT_FAILURE;
    }

    printf("\n╔══════════════════════════════════════════════╗\n");
    printf("║  AI Researchers Simülasyonu — Mod %-2d         ║\n", current_mode);
    printf("╚══════════════════════════════════════════════╝\n\n");

    /* ── 2. GPU mutex'lerini başlat ── */
    for (int i = 0; i < NUM_GPUS; i++) {
        pthread_mutex_init(&gpu_mutex[i], NULL);
    }

    /* ── 3. Mod'a özel kaynakları başlat ── */
    if (current_mode == 1) {
        sem_init(&table_sem, 0, NUM_RESEARCHERS - 1); /* max 4 araştırmacı */
    }
    if (current_mode == 2) {
        for (int i = 0; i < NUM_GPUS; i++)
            gpu_in_use[i] = 0; /* tüm GPU'lar başlangıçta boş */
    }

    /* ── 4. İstatistik dizisini sıfırla ── */
    for (int i = 0; i < NUM_RESEARCHERS; i++) {
        train_count[i] = 0;
    }

    /* ── 5. Araştırmacı thread'lerini oluştur ── */
    pthread_t threads[NUM_RESEARCHERS];
    int ids[NUM_RESEARCHERS];

    for (int i = 0; i < NUM_RESEARCHERS; i++) {
        ids[i] = i;
        pthread_create(&threads[i], NULL, researcher_thread, &ids[i]);
    }

    /* ── 6. Tüm thread'lerin bitmesini bekle ── */
    for (int i = 0; i < NUM_RESEARCHERS; i++) {
        pthread_join(threads[i], NULL);
    }

    /* ── 7. Özet istatistik ── */
    print_summary();

    /* ── 8. Kaynakları temizle ── */
    for (int i = 0; i < NUM_GPUS; i++) {
        pthread_mutex_destroy(&gpu_mutex[i]);
    }
    if (current_mode == 1) {
        sem_destroy(&table_sem);
    }
    if (current_mode == 2) {
        pthread_cond_destroy(&gpus_available);
    }
    pthread_mutex_destroy(&availability_mutex);
    pthread_mutex_destroy(&stats_mutex);

    return EXIT_SUCCESS;
}