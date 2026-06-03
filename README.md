# Solar Panel Cleaner v2.8.1

## Overview
**Solar Panel Cleaner Rahayu** adalah sistem pembersih panel surya otomatis berbasis Internet of Things (IoT) yang dirancang untuk menjaga efisiensi penyerapan energi matahari dengan membersihkan kotoran secara berkala. Sistem ini memadukan perangkat keras berbasis mikrokontroler **ESP32** dengan ekosistem perangkat lunak **Blynk IoT** untuk kontrol dan pemantauan jarak jauh, serta **Google Sheets** sebagai basis data telemetri.

Sistem ini memantau parameter daya panel secara *real-time* menggunakan sensor INA219 (tegangan, arus, dan daya) serta memantau level air tangki pembersih dan tegangan sistem baterai. Selain itu, sistem dilengkapi dengan detektor burung berbasis PIR untuk mengusir hama yang mengotori panel menggunakan alarm buzzer, serta fitur *Sleep Mode* otomatis pada malam hari untuk efisiensi daya.

---

## Arsitektur Sistem (Project Map)

Berikut adalah diagram alir perangkat keras dan integrasi sistem:

```mermaid
graph TD
    subgraph Input / Sensors
        INA[Sensor INA219 - V/I/P Solar Panel] -->|I2C| ESP[ESP32 MCU]
        ADC[Sensor Tegangan ADC - V Baterai] -->|Analog Input| ESP
        PIR[Sensor PIR - Deteksi Burung] -->|Digital Input| ESP
        Float[Pelampung Air - Level Tangki] -->|Digital Input| ESP
        Limit1[Limit Switch 1 - Batas Depan] -->|Digital Input| ESP
        Limit2[Limit Switch 2 - Batas Belakang] -->|Digital Input| ESP
    end

    subgraph Output / Actuators
        ESP -->|Digital Out| RelayA[Relay A - Alarm Buzzer]
        ESP -->|Digital Out| RelayB[Relay B - Pompa Air]
        ESP -->|Digital Out| RelayC[Relay C - Solenoid Valve]
        ESP -->|Pulsa & Arah| Stepper[Driver & Motor Stepper Wiper]
    end

    subgraph Cloud Integrations
        ESP <-->|WiFi | Blynk[Blynk IoT App]
        ESP -->|HTTP GET / FreeRTOS Core 0| Sheets[Google Sheets Database]
    end
```

---

## Panduan Pengaturan Manual (Manual Setup)

### 1. Persiapan Perangkat Lunak (Software Setup)
Ikuti langkah-langkah berikut untuk memprogram board ESP32:

1.  Unduh dan pasang **[Arduino IDE](https://www.arduino.cc/)** di komputer Anda.
2.  Buka Arduino IDE, lalu tambahkan URL board manager ESP32 melalui menu **File > Preferences > Additional Boards Manager URLs**:
    ```text
    https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_dev_index.json
    ```
3.  Buka **Tools > Board > Boards Manager**, cari **esp32** oleh Espressif Systems, lalu klik **Install**.
4.  Pasang pustaka (*libraries*) yang dibutuhkan melalui **Sketch > Include Library > Manage Libraries**:
    *   **Adafruit INA219** (oleh Adafruit)
    *   **Blynk** (oleh Volodymyr Shymanskyy)
    *   *Library standar seperti Wire, WiFi, dan HTTPClient sudah terpasang secara bawaan di core ESP32.*

### 2. Konfigurasi Kode (Code Configurations)
Sesuaikan kredensial Blynk, Wi-Fi, dan Google Sheets Anda pada bagian awal kode utama proyek:

```cpp
#define BLYNK_TEMPLATE_ID   "TMPL62dhjIdbz"
#define BLYNK_TEMPLATE_NAME "test"
#define BLYNK_AUTH_TOKEN    "bMuyoTwgeimOKs4Z9k_fOMXqrYKBxFAL"

// --- Koneksi Wi-Fi ---
const char* ssid     = "tumplear";
const char* password = "payangan";

// --- Google Sheets Webhook App Script ---
const char* GOOGLE_SCRIPT_URL =
  "https://script.google.com/macros/s/"
  "AKfycbyOma_NkRvebj6D7DgdeZZzu5rPMbEvvQ9alKri_4acC8nMgEf_y2I5miYpFcOi1O9y/exec";
```

### 3. Pengaturan Driver & Arus Stepper (Hardware Configuration)
Sebelum menyalakan sistem, lakukan konfigurasi fisik pada driver motor stepper Anda (misalnya TB6600):
*   **Microstepping**: Setel sakelar DIP ke mode **Half Step (1/2 Step / 2/b)**. Ini menghasilkan 400 langkah per putaran penuh.
*   **Pembatas Arus**: Setel batas arus driver ke kisaran **3.0 Ampere** (atau sesuaikan dengan kebutuhan torsi motor stepper Anda) agar motor memiliki torsi yang kuat saat membawa beban wiper pembersih tanpa kehilangan langkah (*lost step*).

---

## Integrasi Telemetri & Kontrol

### Virtual Pin Blynk (V-Pins)
Gunakan konfigurasi pin virtual berikut untuk mendesain dashboard Blynk Anda:

| V-Pin | Tipe Data | Tampilan Widget | Keterangan |
| :--- | :--- | :--- | :--- |
| **V0** | Float | Gauge / Value | Tegangan Baterai Sistem (vSistem) |
| **V1** | Float | Gauge / Value | Tegangan Panel Surya (vSolar) |
| **V2** | Float | Value | Arus Panel Surya (iSolar - mA) |
| **V3** | Float | Value | Daya Panel Surya (pSolar - mW) |
| **V4** | String | Value | Status Volume Tangki Air ("PENUH" / "HABIS") |
| **V5** | String | Value | Mode Operasi Sistem Saat Ini |
| **V6** | String | Value | SSID Wi-Fi yang Terhubung |
| **V7** | Integer | Value | Kekuatan Sinyal Wi-Fi (RSSI) |
| **V8** | Integer | Button (Push) | Tombol Pembersihan Manual |
| **V9** | Integer | Button (Push) | Tombol Pengisian Air Manual |
| **V10**| Integer | Button (Push) | Tombol Berhenti Paksa / Standby |
| **V11**| Integer | Menu / Segment | Mode Jadwal (0: Mati, 1: Jam Tetap, 2: Interval) |
| **V12**| Integer | Slider / Input | Atur Jam Pembersihan Terjadwal (0-23) |
| **V13**| Integer | Slider / Input | Atur Menit Pembersihan Terjadwal (0-59) |
| **V14**| Integer | Slider / Input | Atur Interval Pembersihan (Menit) |
| **V15**| String | Value | Tampilan Status Jadwal Aktif Saat Ini |
| **V16**| String | Terminal | Log Notifikasi & Status Sistem |
| **V17**| Float | Slider / Input | Batas Tegangan Rendah Sistem (5.0 - 15.0 V) |
| **V18**| Float | Slider / Input | Batas Tegangan Rendah Panel Surya (5.0 - 30.0 V) |
| **V19**| String | Value | Tampilan Batas Tegangan Aktif |
| **V20**| Integer | Switch (Toggle)| Sakelar Alarm Buzzer (On/Off) |

---

## Perintah Terminal Serial (CLI Reference)

Gunakan Serial Monitor (Baudrate `115200`) untuk mengirimkan perintah langsung ke ESP32:

*   `bersih` / `pembersihan`: Memulai pembersihan panel surya secara manual.
*   `isi air` / `air`: Memulai pengisian air tangki.
*   `standby`: Menghentikan paksa semua proses (motor, pompa, solenoid mati) dan masuk ke mode standby.
*   `buzzer on` / `buzzer off`: Mengaktifkan/menonaktifkan alarm pengusir burung.
*   `sleep on` / `sleep off`: Mengaktifkan/menonaktifkan fitur otomatisasi mode tidur malam hari.
*   `sleep jam tidur [jam]`: Menentukan jam mulai tidur malam (contoh: `sleep jam tidur 18`).
*   `sleep jam bangun [jam]`: Menentukan jam bangun pagi (contoh: `sleep jam bangun 6`).
*   `ina debug`: Menampilkan pembacaan detail sensor INA219 (tegangan bus, shunt, arus, daya).
*   `ina recal`: Melakukan kalibrasi ulang sensor INA219.
*   `set sistem [voltase]`: Mengatur batas proteksi tegangan baterai rendah (contoh: `set sistem 11.5`).
*   `set solar [voltase]`: Mengatur batas proteksi tegangan panel surya rendah (contoh: `set solar 17.5`).
*   `status` / `wifi` / `waktu`: Menampilkan status sistem, Wi-Fi, dan waktu NTP.

---

## 📱 App Preview

### Antarmuka Aplikasi Blynk IoT
Di bawah ini adalah tampilan antarmuka aplikasi Blynk IoT untuk monitoring dan kontrol:

| Blynk Dashboard 1 | Blynk Dashboard 2 |
| :---: | :---: |
| ![Blynk Dashboard 1](blynk%201.jpeg) | ![Blynk Dashboard 2](blynk%202.jpeg) |

### Logging Data Google Sheets
Di bawah ini adalah tampilan perekaman data telemetri yang tersimpan di Google Sheets secara berkala:

| Google Sheets Log 1 | Google Sheets Log 2 |
| :---: | :---: |
| ![Google Sheets Log 1](sheet1.jpeg) | ![Google Sheets Log 2](sheet2.jpeg) |


