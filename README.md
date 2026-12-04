# SolarNet Access - IoT Starter

Starter project ini mengikuti komponen dan ruang lingkup BAB II/BAB III:
- ESP32
- 2x INA219
- 2x LDR dengan voltage divider
- Motor DC gear JGY-370
- Relay 2 channel
- 2x limit switch
- Wi-Fi melalui router/hotspot (modem 4G dapat menyediakan hotspot)
- Dashboard web mobile

## Arsitektur
ESP32 -> HTTP POST /api/telemetry -> Node.js Express -> HTML mobile dashboard.

## 1. Persiapan firmware
Arduino IDE:
1. Install board package ESP32.
2. Install library `Adafruit INA219`.
3. Install library `ArduinoJson` (versi 6 atau 7).
4. Buka `firmware/solarnet_esp32.ino`.
5. Isi SSID, password, dan URL server.
6. Cocokkan semua GPIO dan polaritas relay dengan rangkaian aktual.

## 2. Menjalankan server
Pastikan Node.js sudah terpasang. Dari folder `server`:
```bash
npm install
npm start
```
Dashboard tersedia di:
`http://localhost:3000`

Untuk ESP32 mengakses server di laptop, gunakan IP LAN laptop, misalnya:
`http://192.168.1.10:3000/api/telemetry`
Laptop dan ESP32 harus berada di jaringan yang saling terhubung. Izinkan port TCP 3000 di firewall.

## 3. Alamat INA219
Firmware mengasumsikan:
- INA219 pertama: 0x40
- INA219 kedua: 0x41

Kedua modul harus memiliki alamat berbeda. Atur jumper A0/A1 sesuai dokumentasi modul. Jalankan I2C scanner untuk memastikan alamat aktual.

## 4. Contoh pin awal
| Fungsi | GPIO |
|---|---:|
| LDR kiri | 34 |
| LDR kanan | 35 |
| Relay A | 25 |
| Relay B | 26 |
| Limit kiri | 32 |
| Limit kanan | 33 |
| I2C SDA | 21 |
| I2C SCL | 22 |

Pin ini hanya contoh awal dan harus dicocokkan dengan board serta wiring Anda. LDR memakai ADC1.

## 5. Hal yang WAJIB diverifikasi sebelum motor diberi daya
- Pastikan relay memang dirangkai sebagai pembalik polaritas motor DC. Dua relay SPDT perlu skema kontak silang yang benar.
- Fungsi `driveLeft()`, `driveRight()`, dan `stopMotor()` mengasumsikan dua relay SPDT dirangkai silang: LEFT = kedua relay ON, RIGHT = kedua relay OFF, STOP = relay A OFF dan relay B ON. Ini hanya salah satu pola wiring; verifikasi kontinuitas kontak dengan multimeter dan sesuaikan kode dengan wiring aktual.
- Uji motor tanpa beban mekanis/panel terlebih dahulu. Pastikan arah kiri/kanan dan kondisi STOP benar.
- Verifikasi limit switch kiri menghentikan gerakan kiri dan limit kanan menghentikan gerakan kanan.
- Gunakan catu daya motor terpisah sesuai spesifikasi motor, common ground/koneksi kontrol sesuai kebutuhan rangkaian, sekring, dan proteksi yang sesuai.
- Jangan memasok motor dari pin 3.3V/5V ESP32.
- Pastikan tegangan output pembagi LDR tidak melebihi batas ADC ESP32.

## 6. Catatan pengukuran
BAB III menyebut dua INA219 untuk dua titik pengukuran, tetapi belum menetapkan secara eksplisit titik ukur masing-masing. Firmware dan dashboard menggunakan nama sementara `point1` dan `point2`. Setelah posisi pemasangan ditentukan, ubah label dashboard menjadi nama titik sebenarnya, misalnya sisi keluaran panel atau sisi beban.

Energi dihitung dengan integrasi daya terhadap waktu (Wh). Nilai energi pada firmware bersifat akumulatif sejak ESP32 dinyalakan; belum tersimpan permanen setelah restart.

Dashboard tidak menjumlahkan daya dua titik karena kedua titik bisa mewakili aliran yang berbeda dan penjumlahan dapat menghitung energi yang sama dua kali.

## 7. Batasan versi starter
- Server menyimpan riwayat di RAM; restart server akan menghapus riwayat.
- HTTP belum dienkripsi dan belum memakai autentikasi. Gunakan hanya pada jaringan uji tepercaya. Untuk deployment internet, tambahkan HTTPS, token perangkat, autentikasi dashboard, dan database.
- Jika internet putus, loop pembacaan dan tracker tetap berjalan, tetapi pengiriman data tidak tersimpan lokal dalam antrean.
- Modem USB 4G tidak otomatis dapat dikendalikan ESP32 melalui Wi-Fi; konfigurasi paling sederhana adalah modem/router 4G menyediakan hotspot Wi-Fi untuk ESP32.

## 8. Pengujian bertahap
1. I2C scan dan pastikan dua INA219 terdeteksi.
2. Uji pembacaan kedua INA219 dengan beban dan alat ukur pembanding.
3. Uji LDR melalui Serial Monitor, catat nilai saat cahaya kiri/kanan.
4. Uji relay dan motor dengan mekanisme tanpa beban.
5. Uji masing-masing limit switch.
6. Jalankan server dan pastikan ESP32 berhasil POST.
7. Buka dashboard dari HP pada jaringan yang sama.
8. Uji internet terputus: kontrol lokal harus tetap berjalan.
