/* sera.c - Akilli Sera: sensor programi
 * Uc sensor (SICAKLIK, NEM, ISIK) ayri birer thread'dir. Olcumleri mutex
 * korumasinda isimli pipe'a (FIFO) yazar. Kullanim: ./sera <fifo_adi> */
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

time_t baslangic;   // programin baglanti kurdugu an (t=0) 
int sayac = 0;      // ortak mesaj sayaci (mutex ile korunur) 

int fd; // FIFO'nun yazma ucu 

Mesaj mesaj;    // ortak mesaj
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;


/* SICAKLIK thread'i: 1 sn periyot, 12 olcum, 15.0 - 35.0 C */
void* detect_temp(void *arg) {
    (void)arg; 
    int period = 1;
    for (int i = 0; i < 12; i++) {
        sleep(period);
        double rand_temp = 15.0 + (rand() % 201) / 10.0; // 15.0 - 35.0 arasi, bir ondalik

        /* Kritik bolge: sayac artir -> write -> ekrana yaz */
        pthread_mutex_lock(&lock);

        mesaj.no = ++sayac;
        strcpy(mesaj.sensor, "SICAKLIK");
        mesaj.deger = rand_temp;
        if (write(fd, &mesaj, sizeof(Mesaj)) != (ssize_t)sizeof(Mesaj))
            perror("write");
        printf("[t = %2ld sn] #%d  %s  %.1f °C -> FIFO\n", (long)((time(NULL) - baslangic)), mesaj.no, mesaj.sensor, rand_temp);

        pthread_mutex_unlock(&lock);

    }
    return NULL;
}

/* NEM thread'i: 2 sn periyot, 6 olcum, 20.0 - 90.0 % */
void* detect_humidity(void *arg) {
    (void)arg;
    int period = 2;
    for (int i = 0; i < 6; i++) {
        sleep(period);
        double rand_humidity = 20.0 + (rand() % 701) / 10.0; // 20.0 - 90.0 arasi, bir ondalik

        /* Kritik bolge */
        pthread_mutex_lock(&lock);

        mesaj.no = ++sayac;
        strcpy(mesaj.sensor, "NEM");
        mesaj.deger = rand_humidity;
        if (write(fd, &mesaj, sizeof(Mesaj)) != (ssize_t)sizeof(Mesaj))
            perror("write");
        printf("[t = %2ld sn] #%d  %s  %.1f %% -> FIFO\n", (long)((time(NULL) - baslangic)), mesaj.no, mesaj.sensor, mesaj.deger);

        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

/* ISIK thread'i: 3 sn periyot, 4 olcum, 0.0 - 1000.0 lux */
void* detect_light(void *arg) {
    (void)arg;
    int period = 3;
    for (int i = 0; i < 4; i++) {
        sleep(period);
        double rand_light = (rand() % 10001) / 10.0; // 0.0 - 1000.0 arasi, bir ondalik

        /* Kritik bolge */
        pthread_mutex_lock(&lock);

        mesaj.no = ++sayac;
        strcpy(mesaj.sensor, "ISIK");
        mesaj.deger = rand_light;
        if (write(fd, &mesaj, sizeof(Mesaj)) != (ssize_t)sizeof(Mesaj))
            perror("write");
        printf("[t = %2ld sn] #%d  %s  %.1f lux -> FIFO\n", (long)((time(NULL) - baslangic)), mesaj.no, mesaj.sensor, mesaj.deger);

        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

int main(int argc, char** argv){
    srand(time(NULL));
    /* FIFO adi komut satirindan alinir, verilmezse kullanim mesaji basilir */
    if (argc != 2) {
        fprintf(stderr, "Kullanım: %s <fifo_adi>\n", argv[0]);
        return 1;
    }

    char* pipe_name = argv[1];

    /* FIFO'yu olustur; zaten varsa (EEXIST) var olani kullan */
    if (mkfifo(pipe_name, 0666) != 0 && errno != EEXIST) {
        perror("mkfifo");
        return -1;
    }

    printf("[SERA] FIFO: '%s'\n", pipe_name);
    printf("[SERA] Kontrol merkezi bekleniyor...\n");
    /* open(), kontrol programi FIFO'yu okumak icin acana kadar bekler */
    fd = open(pipe_name, O_WRONLY);
    
    if (fd == -1) {
        perror("open");
        return -1;
    }

    baslangic = time(NULL);
    
    printf("[SERA] Bağlantı kuruldu. Sensörler çalışıyor.\n");

    /* Her sensor ayri bir thread */
    pthread_t temp_thread, humidity_thread, light_thread;

    pthread_create(&temp_thread, NULL, detect_temp, NULL);
    pthread_create(&humidity_thread, NULL, detect_humidity, NULL);
    pthread_create(&light_thread, NULL, detect_light, NULL);
    
    /* Tum sensorler bitene kadar bekle */
    pthread_join(temp_thread, NULL);
    pthread_join(humidity_thread, NULL);
    pthread_join(light_thread, NULL);
    

    /* SON mesaji: deger alani gonderilen toplam olcum sayisidir */
    Mesaj son;
    memset(&son, 0, sizeof(Mesaj));   /* doldurma baytlari / kalan karakterler temiz olsun */
    son.no = ++sayac;                             
    strcpy(son.sensor, "SON");
    son.deger = son.no - 1;           

    if (write(fd, &son, sizeof(Mesaj)) != (ssize_t)sizeof(Mesaj))
        perror("write");
        
    printf("[SERA] %d ölçüm gönderildi, SON mesajı (#%d) iletildi.\n", son.no - 1, son.no);

    close(fd);
    pthread_mutex_destroy(&lock);
    printf("[SERA] Çıkılıyor.\n");

    return 0;
}
