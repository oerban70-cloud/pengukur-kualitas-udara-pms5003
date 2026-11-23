# Pengukur Kualitas Udara PMS5003 — ESP32 + Sensor Debu Laser + LCD I2C

Alat kecil yang mengukur debu halus di udara kamarmu (PM2.5) dan
menampilkannya sebagai angka di LCD, lengkap dengan lampu status dan
alarm kalau udaranya sudah tidak sehat. Sensor PMS5003 menembak laser
ke udara yang dihisap kipas kecilnya, lalu ESP32 membaca hasilnya
lewat UART setiap kira-kira 1 detik.

Video penjelasan (60 detik):
https://youtube.com/shorts/02f8RpCXGZI

## Komponen

| Bagian | Keterangan |
|---|---|
| ESP32 DevKit | Otak alat |
| Modul sensor debu PMS5003 | Sensor laser PM1.0/PM2.5/PM10, UART 9600 baud, catu 5V |
| LCD 16x2 I2C (alamat 0x27) | Menampilkan angka PM2.5 + kategori udara |
| Buzzer aktif | Bunyi saat pin HIGH |
| LED hijau + resistor 220 ohm | Udara Baik (PM2.5 0-50) |
| LED kuning + resistor 220 ohm | Udara Sedang (PM2.5 51-100) |
| LED merah + resistor 220 ohm | Udara Tidak Sehat (PM2.5 di atas 100) |
| Catu USB 5V | Adaptor atau port laptop |

## Wiring

| Dari | Ke |
|---|---|
| PMS5003 TX | ESP32 GPIO16 (RX2) |
| PMS5003 RX | ESP32 GPIO17 (TX2) |
| PMS5003 VCC | 5V |
| PMS5003 GND | GND |
| LCD SDA | ESP32 GPIO21 |
| LCD SCL | ESP32 GPIO22 |
| LCD VCC | 5V |
| LCD GND | GND |
| Buzzer + | ESP32 GPIO26 (aktif HIGH) |
| Buzzer - | GND |
| LED hijau anoda | ESP32 GPIO33, lewat resistor 220 ohm ke GND |
| LED kuning anoda | ESP32 GPIO32, lewat resistor 220 ohm ke GND |
| LED merah anoda | ESP32 GPIO25, lewat resistor 220 ohm ke GND |
| USB 5V | ESP32 VIN (lewat konektor USB board) |
| Semua GND | Digabung (sensor, LCD, ESP32, buzzer, LED, USB -) |

Skema lengkap: [schematic.png](schematic.png)

Perhatian daya: modul PMS5003 dicatu 5V, tapi logika UART-nya 3V3 —
langsung cocok dengan pin GPIO ESP32. Jangan hubungkan pin TX/RX
sensor ke GPIO1/GPIO3 (dipakai Serial monitor USB); sketch ini memakai
Serial2 (GPIO16/17) supaya bebas.

## Cara kerja

PMS5003 mengirim paket 32 byte lewat UART (9600 baud) setiap kira-kira
1 detik. ESP32 menunggu dua byte awal paket (0x42 0x4D), merakit
32 byte, lalu memeriksa ceksumnya (jumlah 30 byte pertama harus sama
dengan 2 byte ceksum di akhir paket). Paket yang gagal ceksum dibuang,
tidak dipakai angkanya. Dari paket yang valid, diambil nilai PM2.5
atmosfer (byte ke-13 dan ke-14) dan PM10.

Kategori mengikuti ISPU (Indeks Standar Pencemar Udara) PM2.5 dari
KLHK: 0-50 Baik (lampu hijau), 51-100 Sedang (lampu kuning), di atas
100 Tidak Sehat (lampu merah + buzzer berbunyi 3 detik). Setelah alarm,
ada jeda tenang 10 detik supaya buzzer tidak berbunyi terus-menerus
selama udara masih buruk. LCD diperbarui tiap 1 detik dan menampilkan
angka PM2.5 beserta kategorinya. Setiap paket yang lolos atau gagal
ceksum dihitung dan bisa dipantau lewat Serial Monitor (115200 baud).

Biarkan sensor menyala sekitar 30 detik pertama supaya kipas dan
lasernya stabil sebelum mempercayai angka yang tampil.

## Konfigurasi (di awal sketch)

- `AMBANG_SEDANG` (51) — PM2.5 51-100 = Sedang (ISPU KLHK).
- `AMBANG_TIDAK_SEHAT` (101) — PM2.5 di atas 100 = Tidak Sehat.
- `DURASI_ALARM_MS` (3000) — lamanya buzzer berbunyi.
- `JEDA_TENANG_MS` (10000) — jeda tenang setelah alarm sebelum
  buzzer boleh bunyi lagi.
- `INTERVAL_LCD_MS` (1000) — seberapa sering LCD diperbarui.

Kalau alarm terlalu mudah berbunyi, naikkan `AMBANG_TIDAK_SEHAT`;
kalau mau tahu angka pastinya setiap saat, buka Serial Monitor —
PM2.5 dan PM10 dicetak setiap paket valid.

## Library yang dibutuhkan

- LiquidCrystal_I2C 1.1.2 (LCD 16x2 via backpack PCF8574).

Tidak perlu library khusus PMS5003 — sketch ini membaca dan memeriksa
paket UART-nya sendiri, supaya tidak bergantung pada library tambahan.

## Compile

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 PengukurKualitasUdaraPMS5003
```

Terverifikasi 23 Nov 2026: sketch 316.489 byte (24% flash),
RAM 24.672 byte (7%), ESP32 core 4.0.0.

## Lisensi

MIT — lihat [LICENSE](LICENSE).
