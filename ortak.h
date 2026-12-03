/* ortak.h */
#define SENSOR_ADI_UZ 16

typedef struct {

 int no; /* sıra no: 1, 2, 3, ... */
 char sensor[SENSOR_ADI_UZ]; /* SICAKLIK, NEM, ISIK ya da SON */
 double deger; /* ölçüm; SON'da toplam ölçüm */
 
} Mesaj;