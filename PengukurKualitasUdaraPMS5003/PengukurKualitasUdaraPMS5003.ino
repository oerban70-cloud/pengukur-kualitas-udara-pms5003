/*
 * Video YouTube (Short): https://youtube.com/shorts/02f8RpCXGZI
 * Channel: Sagalana — https://www.youtube.com/@sagalana8347
 */

// Pengukur Kualitas Udara PMS5003 — ESP32 + sensor debu laser + LCD I2C
//
// Alat kecil yang mengukur debu halus di udara kamarmu (PM2.5) dan
// menampilkannya sebagai angka di LCD, lengkap dengan lampu status dan
// alarm kalau udaranya sudah tidak sehat.
//
// Sensor PMS5003 memakai laser + kipas kecil: udara dihisap masuk,
// partikel debu menghamburkan sinar laser, dan sensor menghitung
// konsentrasinya dari pantulan itu. Hasilnya dikirim lewat UART
// (9600 baud) sebagai paket 32 byte setiap kira-kira 1 detik.
// ESP32 membaca paket itu, memeriksa ceksumnya, lalu mengambil
// nilai PM2.5 atmosfer (byte ke-13 dan ke-14 paket).
//
// Kategori mengikuti ISPU (Indeks Standar Pencemar Udara) PM2.5
// dari KLHK: 0-50 Baik (lampu hijau), 51-100 Sedang (lampu kuning),
// di atas 100 Tidak Sehat (lampu merah + buzzer berbunyi 3 detik).
// Setelah alarm, ada jeda tenang 10 detik supaya buzzer tidak
// berbunyi terus-menerus selama udara masih buruk.
//
// Pin (sama persis dengan schematic.png):
//   PMS5003 TX  -> GPIO16 (RX2 ESP32), RX -> GPIO17 (TX2 ESP32)
//   PMS5003 VCC -> 5V, GND -> GND (sensor dicatu 5V, logika UART 3V3)
//   LCD I2C SDA -> GPIO21, SCL -> GPIO22, VCC -> 5V, GND -> GND
//   Buzzer  +   -> GPIO26 (aktif HIGH), - -> GND
//   LED hijau    -> GPIO33, lewat resistor 220 ohm ke GND
//   LED kuning   -> GPIO32, lewat resistor 220 ohm ke GND
//   LED merah    -> GPIO25, lewat resistor 220 ohm ke GND
//
// Catatan: biarkan sensor menyala sekitar 30 detik pertama supaya
// kipas dan lasernya stabil sebelum mempercayai angka yang tampil.
// Jangan hubungkan pin TX/RX sensor ke GPIO1/GPIO3 (dipakai Serial
// monitor USB); Serial2 (GPIO16/17) sengaja dipilih supaya bebas.

#include <LiquidCrystal_I2C.h>
#include <Wire.h>

// ---------- Pin ----------
const uint8_t PIN_PMS_TX = 17;  // TX2 ESP32 -> RX sensor PMS5003
const uint8_t PIN_PMS_RX = 16;  // RX2 ESP32 <- TX sensor PMS5003
const uint8_t PIN_BUZZER = 26;  // buzzer aktif, HIGH = bunyi
const uint8_t PIN_LED_HIJAU = 33;  // lampu status Baik, resistor 220 ohm
const uint8_t PIN_LED_KUNING = 32;  // lampu status Sedang, resistor 220 ohm
const uint8_t PIN_LED_MERAH = 25;  // lampu status Tidak Sehat, resistor 220 ohm

// ---------- Konstanta ----------
const uint32_t BAUD_PMS = 9600;          // baud UART PMS5003 (tetap)
const uint8_t PANJANG_PAKET = 32;         // paket PMS5003 selalu 32 byte
const uint8_t INDEKS_PM25_ATMOSFER = 12;  // byte 13-14 = PM2.5 atmosfer
const uint16_t AMBANG_SEDANG = 51;        // ISPU: PM2.5 51-100 = Sedang
const uint16_t AMBANG_TIDAK_SEHAT = 101;  // ISPU: PM2.5 >100 = Tidak Sehat
const uint16_t DURASI_ALARM_MS = 3000;    // buzzer bunyi 3 detik
const uint16_t JEDA_TENANG_MS = 10000;    // jeda tenang 10 detik setelah alarm
const uint16_t INTERVAL_LCD_MS = 1000;    // perbarui LCD paling cepat 1 detik

// ---------- Status ----------
LiquidCrystal_I2C lcd(0x27, 16, 2);  // LCD 16x2, alamat I2C 0x27
uint8_t buferPaket[PANJANG_PAKET];    // penampung satu paket sensor
uint8_t jumlahByteDiterima = 0;       // posisi tulis di buferPaket
uint16_t pm25Terakhir = 0;            // PM2.5 terakhir yang valid (ug/m3)
uint16_t pm10Terakhir = 0;            // PM10 terakhir yang valid (ug/m3)
bool alarmMenyala = false;            // true selama durasi alarm
unsigned long waktuAlarmMulai = 0;    // awal alarm yang sedang berjalan
unsigned long waktuTenangSampai = 0;  // akhir jeda tenang
unsigned long waktuLcdTerakhir = 0;   // jadwal perbarui LCD berikutnya
uint32_t jumlahPaketValid = 0;        // total paket lolos ceksum
uint32_t jumlahPaketRusak = 0;        // total paket gagal ceksum

void setup() {
  Serial.begin(115200);
  Serial2.begin(BAUD_PMS, SERIAL_8N1, PIN_PMS_RX, PIN_PMS_TX);

  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_LED_HIJAU, OUTPUT);
  pinMode(PIN_LED_KUNING, OUTPUT);
  pinMode(PIN_LED_MERAH, OUTPUT);
  matikanSemuaLampu();
  digitalWrite(PIN_LED_HIJAU, HIGH);  // siaga: lampu hijau menyala

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("PMS5003 siap...");
  lcd.setCursor(0, 1);
  lcd.print("Pemanasan 30 dtk");

  Serial.println("Pengukur kualitas udara PMS5003 siap.");
  Serial.println("Tunggu ~30 detik sampai kipas + laser stabil.");
}

void loop() {
  unsigned long sekarang = millis();

  // Selama alarm menyala, tunggu sampai durasinya habis.
  if (alarmMenyala) {
    if (sekarang - waktuAlarmMulai >= DURASI_ALARM_MS) {
      matikanAlarm();
      waktuTenangSampai = sekarang + JEDA_TENANG_MS;
      Serial.println("Alarm berhenti. Jeda tenang 10 detik.");
    }
  }

  // Baca semua byte UART yang sudah tiba, rakit jadi paket 32 byte.
  while (Serial2.available()) {
    uint8_t byteMasuk = Serial2.read();
    if (jumlahByteDiterima == 0 && byteMasuk != 0x42) {
      continue;  // buang byte sampai ketemu awal paket (0x42)
    }
    if (jumlahByteDiterima == 1 && byteMasuk != 0x4D) {
      jumlahByteDiterima = 0;  // byte kedua bukan 0x4D, mulai lagi
      continue;
    }
    buferPaket[jumlahByteDiterima] = byteMasuk;
    jumlahByteDiterima++;
    if (jumlahByteDiterima >= PANJANG_PAKET) {
      jumlahByteDiterima = 0;
      prosesPaket();  // paket lengkap: periksa ceksum lalu pakai datanya
    }
  }

  // Perbarui LCD + lampu status paling cepat tiap 1 detik.
  if (sekarang - waktuLcdTerakhir >= INTERVAL_LCD_MS) {
    waktuLcdTerakhir = sekarang;
    perbaruiTampilan();
  }
}

// ---------- Paket PMS5003 ----------

// Periksa ceksum paket (jumlah 30 byte pertama harus sama dengan
// 2 byte ceksum di akhir paket), lalu simpan nilai PM2.5 dan PM10.
void prosesPaket() {
  uint16_t ceksumHitung = 0;
  for (uint8_t i = 0; i < PANJANG_PAKET - 2; i++) {
    ceksumHitung += buferPaket[i];
  }
  uint16_t ceksumPaket =
      (uint16_t(buferPaket[30]) << 8) | buferPaket[31];
  if (ceksumHitung != ceksumPaket) {
    jumlahPaketRusak++;
    return;  // paket rusak: buang, jangan pakai angkanya
  }
  jumlahPaketValid++;
  pm25Terakhir = (uint16_t(buferPaket[INDEKS_PM25_ATMOSFER]) << 8) |
                 buferPaket[INDEKS_PM25_ATMOSFER + 1];
  pm10Terakhir = (uint16_t(buferPaket[INDEKS_PM25_ATMOSFER + 2]) << 8) |
                 buferPaket[INDEKS_PM25_ATMOSFER + 3];

  Serial.print("PM2.5: ");
  Serial.print(pm25Terakhir);
  Serial.print(" ug/m3, PM10: ");
  Serial.print(pm10Terakhir);
  Serial.println(" ug/m3");

  // PM2.5 tembus ambang Tidak Sehat dan tidak sedang jeda tenang:
  // bunyikan alarm 3 detik.
  if (pm25Terakhir >= AMBANG_TIDAK_SEHAT && !alarmMenyala &&
      millis() >= waktuTenangSampai) {
    nyalakanAlarm();
  }
}

// ---------- Tampilan dan status ----------

// Tampilkan angka PM2.5 + kategorinya di LCD, dan nyalakan lampu
// status yang sesuai (hijau = Baik, kuning = Sedang, merah = Tidak Sehat).
void perbaruiTampilan() {
  lcd.setCursor(0, 0);
  lcd.print("PM2.5: ");
  lcd.print(pm25Terakhir);
  lcd.print(" ug/m3 ");
  lcd.setCursor(0, 1);
  lcd.print(kategoriUdara(pm25Terakhir));
  lcd.print("            ");  // hapus sisa karakter baris lama

  // Selama alarm menyala, lampu merah tetap menyala (jangan ditimpa).
  if (alarmMenyala) {
    return;
  }
  matikanSemuaLampu();
  if (pm25Terakhir < AMBANG_SEDANG) {
    digitalWrite(PIN_LED_HIJAU, HIGH);
  } else if (pm25Terakhir < AMBANG_TIDAK_SEHAT) {
    digitalWrite(PIN_LED_KUNING, HIGH);
  } else {
    digitalWrite(PIN_LED_MERAH, HIGH);
  }
}

// Kategori ISPU PM2.5 (KLHK): Baik, Sedang, atau Tidak Sehat.
const char *kategoriUdara(uint16_t pm25) {
  if (pm25 < AMBANG_SEDANG) {
    return "BAIK";
  }
  if (pm25 < AMBANG_TIDAK_SEHAT) {
    return "SEDANG";
  }
  return "TIDAK SEHAT!";
}

// ---------- Alarm dan lampu ----------

// Nyalakan buzzer + lampu merah (lampu hijau/kuning padam).
void nyalakanAlarm() {
  alarmMenyala = true;
  waktuAlarmMulai = millis();
  digitalWrite(PIN_BUZZER, HIGH);
  matikanSemuaLampu();
  digitalWrite(PIN_LED_MERAH, HIGH);
  Serial.println("PM2.5 di atas 100! Alarm bunyi 3 detik.");
}

// Matikan buzzer (lampu status diatur ulang oleh perbaruiTampilan).
void matikanAlarm() {
  alarmMenyala = false;
  digitalWrite(PIN_BUZZER, LOW);
}

void matikanSemuaLampu() {
  digitalWrite(PIN_LED_HIJAU, LOW);
  digitalWrite(PIN_LED_KUNING, LOW);
  digitalWrite(PIN_LED_MERAH, LOW);
}
