/* kontrol.c - Akilli Sera: kontrol merkezi programi
 * OKUYUCU thread'i FIFO'dan olcumleri okur, ekrana ve kayit.txt'ye yazar,
 * alarm isaretler, istatistik tutar. RAPORCU thread'i 5 sn'de bir tabloyu basar.
 * Kullanim: ./kontrol <fifo_adi> */
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include "ortak.h"               
#include <stdlib.h>
#include <time.h>
#include <errno.h>

#define BEKLENEN_DATA 22   /* 12 sicaklik + 6 nem + 4 isik */


int report_count = 0;       /* basilan rapor sayisi */
int alarm_count = 0;        /* toplam alarm sayisi */
int queue_error_count = 0;  /* sira numarasi hatalari */
int finish = 0;             /* okuyucu bitince 1 olur, raporcu bunu kontrol eder */

int son_alindi = 0;         /* SON mesaji alindi mi */
int son_deger = 0;          /* SON mesajinda sera'nin bildirdigi olcum sayisi */
int beklenen_no = 1;        /* siradaki beklenen mesaj numarasi */
int alinan = 0;

time_t baslangic;
int fd;                     /* FIFO'nun okuma ucu */
FILE  *kayit;               /* kayit.txt */
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;


//// Stats (istatistik tablosu, mutex ile korunur)
int temp_data_count = 0;
int humidity_data_count = 0;
int light_data_count = 0;
double min_temp = 100000.0;
double max_temp = -100000.0;
double sum_temp = 0.0;
double min_humidity = 100000.0;
double max_humidity = -100000.0;
double sum_humidity = 0.0;
double min_light = 100000.0;
double max_light = -100000.0;
double sum_light = 0.0;


void print_row(char *ad, int adet, double min, double max, double toplam) {
    if (adet == 0)
        printf("%-10s %6d %12s %12s %12s\n", ad, adet, "-", "-", "-");
    else
        printf("%-10s %6d %12.1f %12.1f %12.1f\n", ad, adet, min, max, toplam / adet);
}

/* Bir olcumu ekrana ve kayit.txt'ye yazar, alarmi isaretler, istatistigi gunceller.
 * Cagiran thread mutex'i kilitlemis olmalidir. */
void handleMessage(Mesaj m) {
    if (strcmp(m.sensor, "SICAKLIK") == 0) {
            int alarm = (m.deger > 30.0);   /* 30.0 C ustu alarm */
            if (alarm) alarm_count++;
            printf("[t=%2ld sn] #%d %-8s %7.1f °C %s\n",
               (long)(time(NULL) - baslangic), m.no, m.sensor, m.deger, alarm ? " *** ALARM ***" : "");
        fprintf(kayit, "[t=%2ld sn] #%d %-8s %7.1f °C %s\n",
                (long)(time(NULL) - baslangic), m.no, m.sensor, m.deger, alarm ? " ALARM" : "");
        fflush(kayit);

        temp_data_count++;
        sum_temp += m.deger;
        if (m.deger < min_temp) min_temp = m.deger;
        if (m.deger > max_temp) max_temp = m.deger;
    } else if (strcmp(m.sensor, "NEM") == 0) {
        int alarm = (m.deger < 30.0);       /* %30 alti alarm */
        if (alarm) alarm_count++;
        printf("[t=%2ld sn] #%d %-8s %7.1f %% %s\n",
               (long)(time(NULL) - baslangic), m.no, m.sensor, m.deger, alarm ? " *** ALARM ***" : "");
        fprintf(kayit, "[t=%2ld sn] #%d %-8s %7.1f %% %s\n",
                (long)(time(NULL) - baslangic), m.no, m.sensor, m.deger, alarm ? " ALARM" : "");
        fflush(kayit);
        humidity_data_count++;
        sum_humidity += m.deger;
        if (m.deger < min_humidity) min_humidity = m.deger;
        if (m.deger > max_humidity) max_humidity = m.deger;
    } else if (strcmp(m.sensor, "ISIK") == 0) {
        int alarm = (m.deger < 100.0);      /* 100 lux alti alarm */
        if (alarm) alarm_count++;
        printf("[t=%2ld sn] #%d %-8s %7.1f lux %s\n",
               (long)(time(NULL) - baslangic), m.no, m.sensor, m.deger, alarm ? " *** ALARM ***" : "");
        fprintf(kayit, "[t=%2ld sn] #%d %-8s %7.1f lux %s\n",
                (long)(time(NULL) - baslangic), m.no, m.sensor, m.deger, alarm ? " ALARM" : "");
        fflush(kayit);
        light_data_count++;
        sum_light += m.deger;
        if (m.deger < min_light) min_light = m.deger;
        if (m.deger > max_light) max_light = m.deger;
    }
}

/* RAPORCU thread'i: 5 sn'de bir istatistik tablosunu basar */
void* report(void *arg) {
    (void)arg;
    while(1) {
        // 5 saniye bekle, her saniye finish bayragina bak
        int bitti = 0;
        for (int i = 0; i < 5 && !bitti; i++) {
            sleep(1);
            pthread_mutex_lock(&lock);
            bitti = finish;
            pthread_mutex_unlock(&lock);
        }
        if (bitti) break;
        /* Tablo tek kritik bolgede basilir, araya baska satir girmez */
        pthread_mutex_lock(&lock);
        printf("--------------- RAPOR %d (t= %ld sn) ---------------\n", report_count + 1, (long)(time(NULL) - baslangic));
        printf("%-11s %6s %15s %14s %12s\n", "SENSÖR", "ADET", "EN KÜÇÜK", "EN BÜYÜK", "ORTALAMA");
        print_row("SICAKLIK", temp_data_count, min_temp, max_temp, sum_temp);
        print_row("NEM", humidity_data_count, min_humidity, max_humidity, sum_humidity);
        print_row("ISIK", light_data_count, min_light, max_light, sum_light);
        printf("---------------------------------------------------\n");
        report_count++;
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

/* OKUYUCU thread'i: FIFO'dan mesajlari okur (read mutex disindadir, bloklanabilir) */
void* read_pipe(void *arg) {
    (void)arg;
    Mesaj m;
    ssize_t n;

    while ((n = read(fd, &m, sizeof(Mesaj))) == (ssize_t)sizeof(Mesaj)) {
        pthread_mutex_lock(&lock);

        /* Sıra kontrolü: beklenen numara değilse hata say */
        if (m.no != beklenen_no) queue_error_count++;
        beklenen_no = m.no + 1;

        if (strcmp(m.sensor, "SON") == 0) {
            son_alindi = 1;
            son_deger = (int)m.deger;
            printf("[KONTROL] SON mesajı alındı (#%d): sera %d ölçüm gönderdiğini bildirdi.\n",
                   m.no, (int)m.deger);
            pthread_mutex_unlock(&lock);
            break;
        }

        handleMessage(m);
        pthread_mutex_unlock(&lock);
    }

    /* Dongu bitti: SON geldi, baglanti koptu (n==0) ya da hata/eksik mesaj */
    pthread_mutex_lock(&lock);
    if (!son_alindi) {
        if (n == 0)
            printf("[KONTROL] Bağlantı koptu (sera kapandı, SON mesajı gelmedi).\n");
        else if (n < 0)
            perror("read");
        else
            printf("[KONTROL] Eksik mesaj alındı, bağlantı kesildi.\n");
    }
    finish = 1;                      
    pthread_mutex_unlock(&lock);
    return NULL;
}

int main(int argc, char** argv){

    /* FIFO adi komut satirindan alinir, verilmezse kullanim mesaji basilir */
    if (argc != 2) {
        fprintf(stderr, "Kullanım: %s <fifo_adi>\n", argv[0]);
        return 1;
    }

    char* pipe_name = argv[1];

    /* FIFO'yu olustur; zaten varsa (EEXIST) var olani kullan */
    if (mkfifo(pipe_name, 0666) != 0 && errno != EEXIST) {
        perror("mkfifo");
        return 1;
    }
    kayit = fopen("kayit.txt", "w");
    if (kayit == NULL) {
        perror("fopen");
        return 1;
    }
    fprintf(kayit, "# Akıllı Sera ölçüm kaydı (FIFO: %s)\n", pipe_name);

    printf("[KONTROL] FIFO: '%s'\n", pipe_name);
    printf("[KONTROL] Sera bekleniyor..\n");
    /* open(), sera FIFO'yu yazmak icin acana kadar bekler */
    fd = open(pipe_name, O_RDONLY);
    
    if (fd == -1) {
        perror("open");
        return 1;
    }
    baslangic = time(NULL);

    printf("[KONTROL] Bağlantı kuruldu.\n");

    pthread_t reporter_thread, reader_thread;

    pthread_create(&reporter_thread, NULL, report, NULL);
    pthread_create(&reader_thread, NULL, read_pipe, NULL);

    pthread_join(reporter_thread, NULL);
    pthread_join(reader_thread, NULL);

    /* Final raporu (thread'ler bittigi icin mutex gerekmez) */
    printf("--------------- FINAL RAPORU ---------------\n");
    printf("%-11s %6s %15s %14s %12s\n", "SENSÖR", "ADET", "EN KÜÇÜK", "EN BÜYÜK", "ORTALAMA");
    print_row("SICAKLIK", temp_data_count, min_temp, max_temp, sum_temp);
    print_row("NEM", humidity_data_count, min_humidity, max_humidity, sum_humidity);
    print_row("ISIK", light_data_count, min_light, max_light, sum_light);
    printf("---------------------------------------------------\n");

    int toplam_alinan = temp_data_count + humidity_data_count + light_data_count;
    printf("Beklenen ölçüm: %d\n", BEKLENEN_DATA);
    printf("Alınan ölçüm: %d\n", toplam_alinan);
    printf("Sıra hatası: %d\n", queue_error_count);
    printf("Alarm sayısı: %d\n", alarm_count);

    /* Basarili: SON geldi, sayi beklenenle ve sera'nin bildirdigiyle esit, sira hatasi yok */
    if (!son_alindi || toplam_alinan != BEKLENEN_DATA || son_deger != toplam_alinan || queue_error_count != 0) {
        printf("Sonuç: BAŞARISIZ (kayıp, sıra hatası ya da bağlantı kopması)\n");
    }else{
        printf("Sonuç: BAŞARILI (kayıp ve sıra hatası yok)\n");
    }

    fprintf(kayit, "# Toplam: %d ölçüm, %d alarm, %d sıra hatası\n",
            toplam_alinan, alarm_count, queue_error_count);
    fclose(kayit);

    close(fd);
    unlink(pipe_name);   /* FIFO'yu sil */
    pthread_mutex_destroy(&lock);
    printf("[KONTROL] kayit.txt yazıldı, FIFO silindi. Çıkılıyor.\n");

    return 0;  
}
