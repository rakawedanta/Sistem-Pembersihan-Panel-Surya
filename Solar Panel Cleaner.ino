#define BLYNK_TEMPLATE_ID   "TMPL62dhjIdbz"
#define BLYNK_TEMPLATE_NAME "test"
#define BLYNK_AUTH_TOKEN    "bMuyoTwgeimOKs4Z9k_fOMXqrYKBxFAL"

#include <Wire.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <HTTPClient.h>
#include <BlynkSimpleEsp32.h>
#include <Adafruit_INA219.h>
#include "time.h"
#include "esp_wifi.h"       // esp_wifi_set_max_tx_power, esp_wifi_set_ant
// [HAPUS-WDT] #include "esp_task_wdt.h" --> dihapus

// ─── WiFi ─────────────────────────────────────────────────────────────────────
const char* ssid     = "tumplear";
const char* password = "payangan";

// ─── Google Sheets ────────────────────────────────────────────────────────────
const char* GOOGLE_SCRIPT_URL =
  "https://script.google.com/macros/s/"
  "AKfycbyOma_NkRvebj6D7DgdeZZzu5rPMbEvvQ9alKri_4acC8nMgEf_y2I5miYpFcOi1O9y/exec";

// ─── Pin ──────────────────────────────────────────────────────────────────────
const int relayA        = 19;
const int relayB        = 5;
const int relayC        = 18;
const int pirPin        = 26;
const int waterLevelPin = 25;
const int VOLTAGE_PIN   = 35;
#define stepPin    16
#define dirPin     4
#define enablePin  17
#define limitPin1  27
#define limitPin2  14

// ─── I2C & INA219 ────────────────────────────────────────────────────────────
TwoWire I2C_A = TwoWire(0);
Adafruit_INA219 ina1(0x40);

// ─── Konstanta Kalibrasi INA219 ───────────────────────────────────────────────
#define INA219_R_SHUNT        0.1f
#define INA219_MAX_CURRENT    3.2f
#define INA219_CURRENT_LSB    (INA219_MAX_CURRENT / 32768.0f)
#define INA219_CAL_VALUE      ((uint16_t)(0.04096f / (INA219_CURRENT_LSB * INA219_R_SHUNT)))
#define INA219_CONFIG_MSB     0x3F
#define INA219_CONFIG_LSB     0x37
#define SHUNT_mV_TO_mA        10.0f

// ─── Voltage Sensor (ADC) ────────────────────────────────────────────────────
#define RATIO      5.0
#define VREF       3.3
#define ADC_MAX    4095.0
#define KALIBRASI  ((11.94f / 11.30f) * (13.05f / 13.295f))

// ─── Kalibrasi INA219 vBus ───────────────────────────────────────────────────
#define INA_V_KALIBRASI  (13.08f / 13.06f)

// ─── NTP ─────────────────────────────────────────────────────────────────────
const char* ntpServer      = "pool.ntp.org";
const long  gmtOffset_sec  = 28800;
const int   daylightOffset = 0;

// ─── Threshold ────────────────────────────────────────────────────────────────
float threshVSistemLow     = 11.0f;
float threshVSolarOverride = 17.5f;

// ─── [ADD-SLEEP] Jam Tidur ────────────────────────────────────────────────────
bool sleepModeEnabled = true;
int  jamTidurMalam    = 18;
int  jamBangunPagi    = 6;
bool sedangSleep      = false;

// ─── State ───────────────────────────────────────────────────────────────────
enum Mode { STANDBY, CLEANING, FILL_WATER, PIR_ALERT };
Mode currentMode = STANDBY;

unsigned long lastBatreWarning  = 0;
unsigned long lastSolarWarning  = 0;
unsigned long lastAirWarning    = 0;
unsigned long lastCleaningDone  = 0;
unsigned long lastMonitor       = 0;
unsigned long lastGoogleSheet   = 0;
unsigned long lastWifiReconnect = 0;
unsigned long lastBlynkSync     = 0;

const unsigned long WIFI_RETRY_INTERVAL = 30000UL;

// ─── PIR ─────────────────────────────────────────────────────────────────────
unsigned long lastPIR          = 0;
unsigned long systemStartTime  = 0;
unsigned long pirCooldownUntil = 0;
bool          buzzerEnabled    = true;

#define PIR_COOLDOWN_MS  15000UL

// ─── volatile ────────────────────────────────────────────────────────────────
volatile bool paksaSelesaiBersih = false;

// ─── Sensor global ───────────────────────────────────────────────────────────
float  vSistem = 0, vSolar = 0, iSolar = 0, pSolar = 0;
int    waterStatus = HIGH;
String modeStr = "STANDBY";
bool   triggerManualClean = false;
bool   triggerFillWater   = false;

// ─── Jadwal ──────────────────────────────────────────────────────────────────
enum ModeJadwal { JADWAL_JAM_TETAP, JADWAL_INTERVAL, JADWAL_MATI };
ModeJadwal    modeJadwal         = JADWAL_MATI;
int           jadwalJam          = 8;
int           jadwalMenit        = 0;
int           jadwalIntervalMin  = 60;
unsigned long lastJadwalBersih   = 0;
bool          sudahBersihHariIni = false;
int           lastDayChecked     = -1;

// ─── Antrian Google Sheets ────────────────────────────────────────────────────
struct SheetData {
  float vSys, vSol, iSol, pSol;
  char  air[8];
  char  mode[24];
  char  ssid[36];
  int   rssi;
  volatile bool ready;
};
static SheetData sheetQueue = {0, 0, 0, 0, "PENUH", "STANDBY", "", 0, false};

// ─── Prototipe ────────────────────────────────────────────────────────────────
void isiAirManual();
void jalankanPembersihanPanel();
void printMenu();
void printStatus();
void printWifi();
void printWaktu();
void printJadwal();
void printTegangan();
void cekAutoReconnectWifi();
void cekProteksiTegangan();
void updateSensorBackground();
void updateJadwalDisplay();
void updateThresholdDisplay();
void hentikanSemua();
void cekJamTidur();
void masukSleep();
void bangunDariSleep();
void enqueueSheets(float, float, float, float, const char*, const char*, const char*, int);
void stepMotor(int steps, bool arahCW);
bool limitTertekan(int pin);
void setINA219_26V_3A2();
void runBackgroundTasks();
bool pirValidDetect();

// ─── Helper feed Blynk + Background ─────────────────────────────────────────
// Saat CLEANING: hanya jalankan Blynk.run() minimal agar koneksi tidak putus,
// SKIP updateSensor, Google Sheets, dan semua task berat agar motor tidak delay.
inline void feedSystem() {
  if (currentMode == CLEANING) return;  // saat bersih: skip semua, handled by cleaningFeed
  if (WiFi.status() == WL_CONNECTED) Blynk.run();
  runBackgroundTasks();
}

// Feed ringan khusus saat pembersihan: hanya proses Serial (standby) dan Blynk.run() minimal
inline void cleaningFeed() {
  if (WiFi.status() == WL_CONNECTED) Blynk.run();
  // Serial ditangani langsung di dalam loop pembersihan
}

// ═════════════════════════════════════════════════════════════════════════════
//  BACA INA219
// ═════════════════════════════════════════════════════════════════════════════
inline float safeINA_V() {
  float v = ina1.getBusVoltage_V() * INA_V_KALIBRASI;
  return (isnan(v) || v < 0.0f || v > 32.0f) ? 0.0f : v;
}
inline float safeINA_mA() {
  float mV = ina1.getShuntVoltage_mV();
  float i  = mV * SHUNT_mV_TO_mA;
  return (isnan(i) || i < -3200.0f || i > 3200.0f) ? 0.0f : i;
}
inline float safeINA_mW() {
  float p = safeINA_V() * safeINA_mA();
  return (isnan(p) || p < 0.0f) ? 0.0f : p;
}
inline int16_t getShuntRaw() {
  return (int16_t)roundf(ina1.getShuntVoltage_mV() * 100.0f);
}

// ═════════════════════════════════════════════════════════════════════════════
//  KALIBRASI INA219
// ═════════════════════════════════════════════════════════════════════════════
void setINA219_26V_3A2() {
  uint16_t cal = INA219_CAL_VALUE;
  I2C_A.beginTransmission(0x40);
  I2C_A.write(0x05);
  I2C_A.write((cal >> 8) & 0xFF);
  I2C_A.write(cal & 0xFF);
  uint8_t errCal = I2C_A.endTransmission();
  I2C_A.beginTransmission(0x40);
  I2C_A.write(0x00);
  I2C_A.write(INA219_CONFIG_MSB);
  I2C_A.write(INA219_CONFIG_LSB);
  uint8_t errCfg = I2C_A.endTransmission();
  Serial.println("\n[INA219] ===== KALIBRASI CUSTOM =====");
  Serial.printf("  Fungsi       : Tegangan PANEL SURYA\n");
  Serial.printf("  R_shunt      : %.3f Ohm\n",    INA219_R_SHUNT);
  Serial.printf("  Max Current  : %.1f A\n",       INA219_MAX_CURRENT);
  Serial.printf("  Current_LSB  : %.8f A/bit\n",  INA219_CURRENT_LSB);
  Serial.printf("  Cal Register : %u (0x%04X)\n", cal, cal);
  Serial.printf("  Write Cal    : %s\n",           errCal == 0 ? "OK" : "GAGAL");
  Serial.printf("  Write Config : %s\n",           errCfg == 0 ? "OK" : "GAGAL");
  Serial.println("[INA219] ==================================\n");
}

// ═════════════════════════════════════════════════════════════════════════════
//  FREERTOS TASK — HTTP Google Sheets di Core 0
// ═════════════════════════════════════════════════════════════════════════════
void taskKirimSheets(void* param) {
  for (;;) {
    if (sheetQueue.ready && WiFi.status() == WL_CONNECTED) {
      sheetQueue.ready = false;
      HTTPClient http;
      char url[600];
      snprintf(url, sizeof(url),
        "%s?vSistem=%.2f&vSolar=%.2f&iSolar=%.2f&pSolar=%.2f"
        "&air=%s&mode=%s&namaWifi=%s&sinyalWifi=%d",
        GOOGLE_SCRIPT_URL,
        sheetQueue.vSys, sheetQueue.vSol,
        sheetQueue.iSol, sheetQueue.pSol,
        sheetQueue.air,  sheetQueue.mode,
        sheetQueue.ssid, sheetQueue.rssi);
      http.begin(url);
      http.setTimeout(8000);
      http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
      int code = http.GET();
      http.end();
      if (code > 0) Serial.printf("[SHEETS] Terkirim -> HTTP %d\n", code);
      else          Serial.printf("[SHEETS] Gagal -> error %d\n",   code);
    }
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

// ═════════════════════════════════════════════════════════════════════════════
//  BLYNK HANDLERS
// ═════════════════════════════════════════════════════════════════════════════
BLYNK_WRITE(V8) {
  if (param.asInt() == 1) {
    Blynk.virtualWrite(V8, 0);
    if (sedangSleep)        { Serial.println("[BLYNK] Sistem SLEEP, perintah diabaikan."); return; }
    if (currentMode != STANDBY) { Serial.println("[BLYNK] Sistem sedang sibuk!"); return; }
    triggerManualClean = true;
    Serial.println("[BLYNK] Flag pembersihan manual diset.");
  }
}
BLYNK_WRITE(V9) {
  if (param.asInt() == 1) {
    Blynk.virtualWrite(V9, 0);
    if (sedangSleep)        { Serial.println("[BLYNK] Sistem SLEEP, perintah diabaikan."); return; }
    if (currentMode != STANDBY) { Serial.println("[BLYNK] Sistem sedang sibuk!"); return; }
    triggerFillWater = true;
    Serial.println("[BLYNK] Flag isi air diset.");
  }
}
BLYNK_WRITE(V10) {
  if (param.asInt() == 1) {
    Blynk.virtualWrite(V10, 0);
    Serial.println("[BLYNK] PAKSA STANDBY!");
    hentikanSemua();
  }
}
BLYNK_WRITE(V11) {
  int val = param.asInt();
  if      (val == 0) modeJadwal = JADWAL_MATI;
  else if (val == 1) modeJadwal = JADWAL_JAM_TETAP;
  else if (val == 2) { modeJadwal = JADWAL_INTERVAL; lastJadwalBersih = millis(); }
  updateJadwalDisplay();
  Serial.printf("[JADWAL] Mode: %d\n", val);
}
BLYNK_WRITE(V12) { jadwalJam         = constrain(param.asInt(), 0, 23);   updateJadwalDisplay(); }
BLYNK_WRITE(V13) { jadwalMenit       = constrain(param.asInt(), 0, 59);   updateJadwalDisplay(); }
BLYNK_WRITE(V14) { jadwalIntervalMin = constrain(param.asInt(), 1, 1440); updateJadwalDisplay(); }
BLYNK_WRITE(V17) {
  float val = param.asFloat();
  if (val >= 5.0f && val <= 15.0f) {
    threshVSistemLow = val;
    Serial.printf("[THRESH] Sistem: %.2f V\n", val);
    updateThresholdDisplay();
  } else { Blynk.virtualWrite(V17, threshVSistemLow); }
}
BLYNK_WRITE(V18) {
  float val = param.asFloat();
  if (val >= 5.0f && val <= 30.0f) {
    threshVSolarOverride = val;
    Serial.printf("[THRESH] Solar notif: %.2f V\n", val);
    updateThresholdDisplay();
  } else { Blynk.virtualWrite(V18, threshVSolarOverride); }
}
BLYNK_WRITE(V20) {
  buzzerEnabled = (param.asInt() == 1);
  if (!buzzerEnabled) digitalWrite(relayA, HIGH);
  Serial.printf("[BUZZER] %s via Blynk\n", buzzerEnabled ? "AKTIF" : "NONAKTIF");
  Blynk.virtualWrite(V16, buzzerEnabled ? "Buzzer AKTIF" : "Buzzer NONAKTIF");
}
BLYNK_CONNECTED() {
  Blynk.syncVirtual(V17);
  Blynk.syncVirtual(V18);
  Blynk.syncVirtual(V20);
  Blynk.virtualWrite(V20, buzzerEnabled ? 1 : 0);
  updateThresholdDisplay();
  Serial.println("[BLYNK] Terhubung. Sync selesai.");
}

// ═════════════════════════════════════════════════════════════════════════════
//  HENTIKAN SEMUA
// ═════════════════════════════════════════════════════════════════════════════
void hentikanSemua() {
  paksaSelesaiBersih = true;
  triggerManualClean = false;
  triggerFillWater   = false;
  currentMode        = STANDBY;
  modeStr            = "STANDBY";
  digitalWrite(relayA,    HIGH);
  digitalWrite(relayB,    HIGH);
  digitalWrite(relayC,    HIGH);
  digitalWrite(enablePin, HIGH);
  Serial.println("[SISTEM] Semua dihentikan -> STANDBY.");
  if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
    Blynk.virtualWrite(V5,  "STANDBY");
    Blynk.virtualWrite(V16, "Sistem dihentikan manual -> STANDBY.");
  }
}

// ═════════════════════════════════════════════════════════════════════════════
//  JAM TIDUR
// ═════════════════════════════════════════════════════════════════════════════
bool jamMasukRentangTidur(int jam) {
  return (jam >= jamTidurMalam || jam < jamBangunPagi);
}

void masukSleep() {
  if (sedangSleep) return;
  sedangSleep = true;
  hentikanSemua();
  modeStr = "SLEEP";
  Serial.printf("[SLEEP] Masuk mode tidur pukul %02d:00. Bangun pukul %02d:00.\n",
    jamTidurMalam, jamBangunPagi);
  if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
    Blynk.virtualWrite(V5,  "SLEEP (malam)");
    Blynk.virtualWrite(V16, "Sistem sleep. Aktif kembali pukul 06:00.");
  }
}

void bangunDariSleep() {
  if (!sedangSleep) return;
  sedangSleep        = false;
  currentMode        = STANDBY;
  modeStr            = "STANDBY";
  sudahBersihHariIni = false;
  Serial.printf("[SLEEP] Bangun! Sistem aktif kembali pukul %02d:00.\n", jamBangunPagi);
  if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
    Blynk.virtualWrite(V5,  "STANDBY");
    Blynk.virtualWrite(V16, "Sistem aktif kembali.");
  }
}

void cekJamTidur() {
  if (!sleepModeEnabled) return;
  if (WiFi.status() != WL_CONNECTED) return;
  struct tm ti;
  if (!getLocalTime(&ti)) return;
  bool harusSleep = jamMasukRentangTidur(ti.tm_hour);
  if (harusSleep && !sedangSleep)  masukSleep();
  if (!harusSleep && sedangSleep)  bangunDariSleep();
}

// ═════════════════════════════════════════════════════════════════════════════
//  SETUP
// ═════════════════════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  delay(1000);
  // [HAPUS-WDT] initWatchdog() --> dihapus

  Serial.println("========================================");
  Serial.println("  Solar Panel Cleaner Rahayu  v2.8.1");
  Serial.println("  Made with love by Pemuda Inguh TAPI Hayu");
  Serial.println("========================================\n");

  WiFi.setAutoReconnect(true);
  WiFi.persistent(false);
  // ── ESP32-U: aktifkan antena eksternal (U.FL) ────────────────────────────
  WiFi.mode(WIFI_STA);
  wifi_ant_config_t antConfig;
  antConfig.rx_ant_mode  = WIFI_ANT_MODE_ANT1;   // RX pakai antena eksternal
  antConfig.rx_ant_default = WIFI_ANT_ANT1;
  antConfig.tx_ant_mode  = WIFI_ANT_MODE_ANT1;   // TX pakai antena eksternal
  antConfig.enabled_ant0 = 1;
  antConfig.enabled_ant1 = 1;
  esp_wifi_set_ant(&antConfig);
  esp_wifi_set_max_tx_power(84);              // TX Power MAX: 84 × 0.25 = 21 dBm
  Serial.println("[WiFi] Antena eksternal U.FL aktif | TX Power: 21 dBm");
  Serial.printf("[WiFi] Menghubungkan ke '%s'", ssid);
  WiFi.begin(ssid, password);

  unsigned long wifiTimeout = millis();
  while (WiFi.status() != WL_CONNECTED) {
    // [HAPUS-WDT] esp_task_wdt_reset() --> dihapus
    delay(500);
    Serial.print(".");
    if (millis() - wifiTimeout > 15000) {
      Serial.println("\n[WARN] WiFi Timeout! Mode offline.");
      break;
    }
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\n[OK] WiFi: %s | IP: %s | RSSI: %d dBm\n",
      WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
    configTime(gmtOffset_sec, daylightOffset, ntpServer);
    struct tm timeinfo;
    if (getLocalTime(&timeinfo)) {
      const char* hari[] = {"Minggu","Senin","Selasa","Rabu","Kamis","Jumat","Sabtu"};
      Serial.printf("[NTP] %s, %02d/%02d/%04d %02d:%02d:%02d WITA\n",
        hari[timeinfo.tm_wday],
        timeinfo.tm_mday, timeinfo.tm_mon+1, timeinfo.tm_year+1900,
        timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
    }
    Blynk.config(BLYNK_AUTH_TOKEN);
    Blynk.connect(5000);
  }

  xTaskCreatePinnedToCore(taskKirimSheets, "SheetsTask", 8192, NULL, 1, NULL, 0);
  Serial.println("[RTOS] Task SheetsTask dibuat di Core 0.");

  I2C_A.begin(32, 33, 100000);
  delay(300);
  Serial.println("[SCAN] I2C Bus...");
  for (byte addr = 1; addr < 127; addr++) {
    I2C_A.beginTransmission(addr);
    if (I2C_A.endTransmission() == 0)
      Serial.printf("  FOUND: 0x%02X%s\n", addr, addr == 0x40 ? " <-- INA219" : "");
  }

  if (!ina1.begin(&I2C_A)) {
    Serial.println("[WARN] INA219 tidak ditemukan! Cek wiring SDA/SCL/VCC/GND.");
  } else {
    Serial.println("[OK] INA219 terdeteksi (fungsi: tegangan PANEL SURYA). Kalibrasi...");
    setINA219_26V_3A2();
    delay(100);
    float shuntMV = ina1.getShuntVoltage_mV();
    Serial.println("[DEBUG INA219] ===== Bacaan Awal =====");
    Serial.printf("  Bus Voltage raw  : %.4f V\n",       ina1.getBusVoltage_V());
    Serial.printf("  vPanel (kalib)   : %.4f V (× %.5f)\n",
                  ina1.getBusVoltage_V() * INA_V_KALIBRASI, (float)INA_V_KALIBRASI);
    Serial.printf("  Shunt (mV)       : %.4f mV\n", shuntMV);
    Serial.printf("  Arus             : %.4f mA\n",  shuntMV * SHUNT_mV_TO_mA);
    Serial.println("[DEBUG INA219] Hapus blok ini setelah nilai terkonfirmasi.\n");
  }

  pinMode(relayA,        OUTPUT); digitalWrite(relayA,    HIGH);
  pinMode(relayB,        OUTPUT); digitalWrite(relayB,    HIGH);
  pinMode(relayC,        OUTPUT); digitalWrite(relayC,    HIGH);
  pinMode(pirPin,         INPUT);
  pinMode(waterLevelPin,  INPUT_PULLUP);
  pinMode(stepPin,       OUTPUT);
  pinMode(dirPin,        OUTPUT);
  pinMode(enablePin,     OUTPUT); digitalWrite(enablePin, HIGH);
  pinMode(limitPin1,     INPUT_PULLUP);
  pinMode(limitPin2,     INPUT_PULLUP);

  lastJadwalBersih  = millis();
  systemStartTime   = millis();
  lastCleaningDone  = millis() - 300001UL;

  Serial.println("[PIR] Kalibrasi 5 detik...");
  Serial.printf("[THRESH] Sistem  : <= %.2f V\n", threshVSistemLow);
  Serial.printf("[THRESH] Solar   : <= %.2f V (notifikasi saja)\n", threshVSolarOverride);
  Serial.printf("[BUZZER] Status  : %s\n", buzzerEnabled ? "AKTIF" : "NONAKTIF");
  Serial.printf("[SLEEP]  Fitur   : %s | Tidur %02d:00 - %02d:00\n",
    sleepModeEnabled ? "AKTIF" : "NONAKTIF", jamTidurMalam, jamBangunPagi);
  Serial.printf("[HEAP]   Awal    : %u bytes\n\n", ESP.getFreeHeap());

  printMenu();
}

// ═════════════════════════════════════════════════════════════════════════════
//  LOOP
// ═════════════════════════════════════════════════════════════════════════════
void loop() {
  // [HAPUS-WDT] esp_task_wdt_reset() --> dihapus

  // ── E. PIR → Buzzer (PRIORITAS TERTINGGI - dicek pertama kali) ───────────
  {
    bool pirWarmup = (millis() - systemStartTime > 5000);
    bool pirReady  = (millis() >= pirCooldownUntil);
    if (!sedangSleep && pirWarmup && pirReady && currentMode == STANDBY
        && millis() - lastPIR > 3000) {
      if (pirValidDetect()) {
        lastPIR = millis();
        if (!buzzerEnabled) {
          Serial.println("[PIR] Objek terdeteksi - buzzer NONAKTIF.");
        } else {
          Serial.println("[PIR] Ada burung -> Buzzer HIDUP!");
          currentMode = PIR_ALERT;
          modeStr     = "ADA BURUNG";
          digitalWrite(relayA, LOW);   // buzzer ON LANGSUNG
          // Blynk & Sheets dikerjakan SETELAH buzzer ON agar tidak delay
          if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
            Blynk.virtualWrite(V5,  modeStr);
            Blynk.virtualWrite(V16, "Ada burung terdeteksi di panel solar!");
            Blynk.logEvent("burung_terdeteksi", "Ada burung terdeteksi di panel solar!");
          }
          if (WiFi.status() == WL_CONNECTED)
            enqueueSheets(vSistem, vSolar, iSolar, pSolar,
                          waterStatus == HIGH ? "PENUH" : "HABIS",
                          "ADA BURUNG", WiFi.SSID().c_str(), WiFi.RSSI());
          unsigned long buzzerStart = millis();
          while (millis() - buzzerStart < 900) {
            // [NO-DELAY] busy wait agar buzzer tepat 900ms
          }
          digitalWrite(relayA, HIGH);
          Serial.println("[PIR] Buzzer MATI.");
          currentMode = STANDBY;
          modeStr     = "STANDBY";
          pirCooldownUntil = millis() + PIR_COOLDOWN_MS;
          if (WiFi.status() == WL_CONNECTED && Blynk.connected())
            Blynk.virtualWrite(V5, modeStr);
        }
      }
    }
  }

  cekAutoReconnectWifi();
  if (WiFi.status() == WL_CONNECTED) Blynk.run();

  cekJamTidur();

  // ── Handler Flag Blynk ────────────────────────────────────────────────────
  if (!sedangSleep) {
    if (triggerManualClean && currentMode == STANDBY) {
      triggerManualClean = false;
      paksaSelesaiBersih = false;
      Serial.println("[BLYNK] Pembersihan manual dimulai...");
      currentMode = CLEANING;
      jalankanPembersihanPanel();
      if (!paksaSelesaiBersih) lastCleaningDone = millis();
      paksaSelesaiBersih = false;
      currentMode = STANDBY;
    }
    if (triggerFillWater && currentMode == STANDBY) {
      triggerFillWater = false;
      Serial.println("[BLYNK] Isi air manual dimulai...");
      currentMode = FILL_WATER;
      isiAirManual();
      currentMode = STANDBY;
    }
  }

  // ── A. Monitor Sensor (setiap 2 detik) ───────────────────────────────────
  if (millis() - lastMonitor >= 2000) {
    lastMonitor = millis();
    updateSensorBackground();

    if (!sedangSleep) {
      cekProteksiTegangan();
      if (vSistem <= 12.0 && currentMode == STANDBY) {
        if (millis() - lastCleaningDone > 3600000UL) {
          Serial.println("[AUTO] Tegangan sistem <= 12V -> Pembersihan otomatis.");
          currentMode = CLEANING;
          jalankanPembersihanPanel();
          currentMode      = STANDBY;
          lastCleaningDone = millis();
        }
      }
    }
  }

  runBackgroundTasks();

  // ── D. Command Serial ─────────────────────────────────────────────────────
  if (Serial.available() > 0) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    String cmdLow = cmd;
    cmdLow.toLowerCase();

    if (cmdLow == "sleep on") {
      sleepModeEnabled = true;
      Serial.printf("[SLEEP] Fitur jam tidur AKTIF. Tidur %02d:00 - %02d:00.\n",
        jamTidurMalam, jamBangunPagi);
    }
    else if (cmdLow == "sleep off") {
      sleepModeEnabled = false;
      if (sedangSleep) bangunDariSleep();
      Serial.println("[SLEEP] Fitur jam tidur NONAKTIF. Sistem jalan 24 jam.");
    }
    else if (cmdLow.startsWith("sleep jam tidur ")) {
      int jam = constrain(cmdLow.substring(16).toInt(), 0, 23);
      jamTidurMalam = jam;
      Serial.printf("[SLEEP] Jam tidur diset: %02d:00.\n", jam);
    }
    else if (cmdLow.startsWith("sleep jam bangun ")) {
      int jam = constrain(cmdLow.substring(17).toInt(), 0, 23);
      jamBangunPagi = jam;
      Serial.printf("[SLEEP] Jam bangun diset: %02d:00.\n", jam);
    }
    else if (sedangSleep && cmdLow != "status" && cmdLow != "waktu"
             && cmdLow != "wifi" && cmdLow != "rssi"
             && cmdLow != "help" && cmdLow != "menu"
             && cmdLow != "jadwal" && cmdLow != "tegangan"
             && cmdLow != "standby") {
      Serial.println("[SLEEP] Sistem sedang sleep. Ketik 'sleep off' untuk memaksa aktif.");
    }
    else {
      if (cmdLow == "bersih" || cmdLow == "pembersihan") {
        if (currentMode != STANDBY) Serial.println("[WARN] Sistem sedang sibuk!");
        else {
          currentMode = CLEANING;
          jalankanPembersihanPanel();
          currentMode      = STANDBY;
          lastCleaningDone = millis();
        }
      }
      else if (cmdLow == "isi air" || cmdLow == "air") {
        if (currentMode != STANDBY) Serial.println("[WARN] Sistem sedang sibuk!");
        else { currentMode = FILL_WATER; isiAirManual(); currentMode = STANDBY; }
      }
      else if (cmdLow == "standby") { hentikanSemua(); }
      else if (cmdLow == "buzzer on") {
        buzzerEnabled = true;
        Serial.println("[BUZZER] AKTIF.");
        if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
          Blynk.virtualWrite(V20, 1);
          Blynk.virtualWrite(V16, "Buzzer AKTIF");
        }
      }
      else if (cmdLow == "buzzer off") {
        buzzerEnabled = false;
        digitalWrite(relayA, HIGH);
        Serial.println("[BUZZER] NONAKTIF.");
        if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
          Blynk.virtualWrite(V20, 0);
          Blynk.virtualWrite(V16, "Buzzer NONAKTIF");
        }
      }
      else if (cmdLow == "ina debug") {
        float shuntMV = ina1.getShuntVoltage_mV();
        float vRaw    = ina1.getBusVoltage_V();
        Serial.println("\n[INA219 DEBUG] Bacaan saat ini:");
        Serial.printf("  Bus Voltage raw   : %.4f V\n",     vRaw);
        Serial.printf("  vPanel (kalib)    : %.4f V  (faktor %.5f)\n",
                      vRaw * INA_V_KALIBRASI, (float)INA_V_KALIBRASI);
        Serial.printf("  Shunt (mV)        : %.4f mV\n", shuntMV);
        Serial.printf("  Shunt Raw         : %d\n",       getShuntRaw());
        Serial.printf("  Arus (calc)       : %.4f mA\n", safeINA_mA());
        Serial.printf("  Daya (calc)       : %.4f mW\n", safeINA_mW());
        Serial.println();
      }
      else if (cmdLow == "ina recal") {
        Serial.println("[INA219] Kalibrasi ulang...");
        setINA219_26V_3A2();
      }
      else if (cmdLow.startsWith("set sistem ")) {
        float val = cmd.substring(11).toFloat();
        if (val >= 5.0f && val <= 15.0f) {
          threshVSistemLow = val;
          Serial.printf("[THRESH] Sistem: %.2f V\n", val);
          updateThresholdDisplay();
          if (WiFi.status() == WL_CONNECTED && Blynk.connected())
            Blynk.virtualWrite(V17, threshVSistemLow);
        } else Serial.println("[WARN] Rentang valid: 5.0 - 15.0 V");
      }
      else if (cmdLow.startsWith("set solar ")) {
        float val = cmd.substring(10).toFloat();
        if (val >= 5.0f && val <= 30.0f) {
          threshVSolarOverride = val;
          Serial.printf("[THRESH] Solar notif: %.2f V\n", val);
          updateThresholdDisplay();
          if (WiFi.status() == WL_CONNECTED && Blynk.connected())
            Blynk.virtualWrite(V18, threshVSolarOverride);
        } else Serial.println("[WARN] Rentang valid: 5.0 - 30.0 V");
      }
      else if (cmdLow.startsWith("jadwal jam ")) {
        String waktu = cmdLow.substring(11);
        int c = waktu.indexOf(':');
        if (c > 0) {
          jadwalJam   = constrain(waktu.substring(0, c).toInt(), 0, 23);
          jadwalMenit = constrain(waktu.substring(c+1).toInt(), 0, 59);
          modeJadwal  = JADWAL_JAM_TETAP;
          sudahBersihHariIni = false;
          Serial.printf("[JADWAL] Jam Tetap: %02d:%02d\n", jadwalJam, jadwalMenit);
          updateJadwalDisplay();
        } else Serial.println("[WARN] Format: jadwal jam 08:30");
      }
      else if (cmdLow.startsWith("jadwal interval ")) {
        jadwalIntervalMin = constrain(cmdLow.substring(16).toInt(), 1, 1440);
        modeJadwal        = JADWAL_INTERVAL;
        lastJadwalBersih  = millis();
        Serial.printf("[JADWAL] Interval: %d jam %d menit\n",
          jadwalIntervalMin/60, jadwalIntervalMin%60);
        updateJadwalDisplay();
      }
      else if (cmdLow == "jadwal mati") {
        modeJadwal = JADWAL_MATI;
        Serial.println("[JADWAL] Dimatikan.");
        updateJadwalDisplay();
      }
      else if (cmdLow == "jadwal")                       { printJadwal(); }
      else if (cmdLow == "status")                       { printStatus(); }
      else if (cmdLow == "rssi" || cmdLow == "wifi")     { printWifi(); }
      else if (cmdLow == "waktu")                        { printWaktu(); }
      else if (cmdLow == "tegangan" || cmdLow == "volt") { printTegangan(); }
      else if (cmdLow == "help" || cmdLow == "menu")     { printMenu(); }
      else Serial.println("[WARN] Perintah tidak dikenal. Ketik 'help'.");
    }
  }

  // ── F. Water Level → Solenoid ─────────────────────────────────────────────
  if (currentMode == STANDBY)
    digitalWrite(relayC, digitalRead(waterLevelPin) == LOW ? LOW : HIGH);

  // ── G. Penjadwalan ────────────────────────────────────────────────────────
  if (!sedangSleep && currentMode == STANDBY) {
    if (modeJadwal == JADWAL_JAM_TETAP && WiFi.status() == WL_CONNECTED) {
      struct tm timeinfo;
      if (getLocalTime(&timeinfo)) {
        if (timeinfo.tm_mday != lastDayChecked) {
          lastDayChecked     = timeinfo.tm_mday;
          sudahBersihHariIni = false;
        }
        if (!sudahBersihHariIni &&
            timeinfo.tm_hour == jadwalJam &&
            timeinfo.tm_min  == jadwalMenit) {
          Serial.printf("[SCHED] Jadwal %02d:%02d -> Pembersihan.\n", jadwalJam, jadwalMenit);
          sudahBersihHariIni = true;
          currentMode = CLEANING;
          jalankanPembersihanPanel();
          currentMode      = STANDBY;
          lastCleaningDone = millis();
          lastJadwalBersih = millis();
        }
      }
    }
    else if (modeJadwal == JADWAL_INTERVAL) {
      unsigned long intervalMs = (unsigned long)jadwalIntervalMin * 60000UL;
      if (millis() - lastJadwalBersih >= intervalMs) {
        Serial.printf("[SCHED] Interval %d jam %d menit -> Pembersihan.\n",
          jadwalIntervalMin/60, jadwalIntervalMin%60);
        currentMode = CLEANING;
        jalankanPembersihanPanel();
        currentMode      = STANDBY;
        lastCleaningDone = millis();
        lastJadwalBersih = millis();
      }
    }
  }

  // [NO-DELAY] delay(10) dihapus agar loop secepat mungkin untuk respon PIR
}

// ═════════════════════════════════════════════════════════════════════════════
//  AUTO-RECONNECT WIFI
// ═════════════════════════════════════════════════════════════════════════════
void cekAutoReconnectWifi() {
  static bool wasConnected = false;
  bool nowConnected = (WiFi.status() == WL_CONNECTED);
  if (nowConnected && !wasConnected) {
    wasConnected = true;
    Serial.printf("[WiFi] Kembali terhubung! IP: %s | RSSI: %d dBm\n",
      WiFi.localIP().toString().c_str(), WiFi.RSSI());
    configTime(gmtOffset_sec, daylightOffset, ntpServer);
    Blynk.config(BLYNK_AUTH_TOKEN);
    Blynk.connect(0);   // [NON-BLOCKING] timeout=0, Blynk.run() akan lanjutkan koneksi
    return;
  }
  if (!nowConnected) {
    wasConnected = false;
    if (millis() - lastWifiReconnect >= WIFI_RETRY_INTERVAL) {
      lastWifiReconnect = millis();
      Serial.println("[WiFi] Masih terputus - reconnect paksa...");
      WiFi.disconnect(true);
      // [NO-DELAY] hapus delay(100) agar tidak blocking
      WiFi.begin(ssid, password);
    }
  }
}

// ═════════════════════════════════════════════════════════════════════════════
//  CEK PROTEKSI TEGANGAN
// ═════════════════════════════════════════════════════════════════════════════
void cekProteksiTegangan() {
  char msg[128];
  if (vSistem <= threshVSistemLow && millis() - lastBatreWarning > 300000UL) {
    lastBatreWarning = millis();
    snprintf(msg, sizeof(msg), "Voltase sistem rendah! (%.2fV | batas: %.2fV)",
             vSistem, threshVSistemLow);
    Serial.printf("[PROTEKSI] %s\n", msg);
    if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
      Blynk.virtualWrite(V16, msg);
      Blynk.logEvent("voltase_rendah", msg);
    }
    if (WiFi.status() == WL_CONNECTED)
      enqueueSheets(vSistem, vSolar, iSolar, pSolar,
                    waterStatus == HIGH ? "PENUH" : "HABIS",
                    "VSISTEM_RENDAH", WiFi.SSID().c_str(), WiFi.RSSI());
  }
  if (waterStatus == LOW && millis() - lastAirWarning > 300000UL) {
    lastAirWarning = millis();
    Serial.println("[AIR] Tangki HABIS!");
    if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
      Blynk.virtualWrite(V16, "Tangki air HABIS! Mohon isi segera.");
      Blynk.logEvent("air_habis", "Tangki air HABIS!");
    }
  }
  if (vSolar > 0.0f && vSolar <= threshVSolarOverride
      && millis() - lastSolarWarning > 300000UL) {
    lastSolarWarning = millis();
    snprintf(msg, sizeof(msg), "Solar rendah! (%.2fV | batas: %.2fV)",
             vSolar, threshVSolarOverride);
    Serial.printf("[SOLAR] %s\n", msg);
    if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
      Blynk.virtualWrite(V16, msg);
      Blynk.logEvent("solar_rendah", msg);
    }
    if (WiFi.status() == WL_CONNECTED)
      enqueueSheets(vSistem, vSolar, iSolar, pSolar,
                    waterStatus == HIGH ? "PENUH" : "HABIS",
                    "SOLAR_RENDAH", WiFi.SSID().c_str(), WiFi.RSSI());
  }
}

// ═════════════════════════════════════════════════════════════════════════════
//  UPDATE SENSOR BACKGROUND
// ═════════════════════════════════════════════════════════════════════════════
void updateSensorBackground() {
  int sum = 0;
  for (int i = 0; i < 5; i++) { sum += analogRead(VOLTAGE_PIN); delay(2); }
  vSolar = ((sum / 5.0f / ADC_MAX) * VREF * RATIO) * KALIBRASI;

  vSistem = safeINA_V();
  iSolar  = safeINA_mA();
  pSolar  = safeINA_mW();

  waterStatus = digitalRead(waterLevelPin);

  if      (currentMode == STANDBY)    modeStr = "STANDBY";
  else if (currentMode == CLEANING)   modeStr = "CLEANING";
  else if (currentMode == FILL_WATER) modeStr = "FILL_WATER";
  else if (currentMode == PIR_ALERT)  modeStr = "ADA BURUNG";
  if (sedangSleep) modeStr = "SLEEP";

  const char* airStr = (waterStatus == HIGH) ? "PENUH" : "HABIS";
  Serial.printf("[MON] Pan:%.2fV(INA) Bat:%.2fV(ADC) %.2fmA %.2fmW | Air:%s | Mode:%s | Heap:%u\n",
    vSistem, vSolar, iSolar, pSolar, airStr, modeStr.c_str(), ESP.getFreeHeap());

  if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
    static unsigned long lastSlowBlynk = 0;
    if (millis() - lastSlowBlynk >= 30000UL) {
      lastSlowBlynk = millis();
      Blynk.virtualWrite(V6, WiFi.SSID());
      Blynk.virtualWrite(V7, WiFi.RSSI());
      updateJadwalDisplay();
    }
  }
}

// ═════════════════════════════════════════════════════════════════════════════
//  ENQUEUE SHEETS
// ═════════════════════════════════════════════════════════════════════════════
void enqueueSheets(float vSys, float vSol, float iSol, float pSol,
                   const char* air, const char* modeS,
                   const char* sSsid, int sRssi) {
  sheetQueue.vSys = vSys;
  sheetQueue.vSol = vSol;
  sheetQueue.iSol = iSol;
  sheetQueue.pSol = pSol;
  sheetQueue.rssi = sRssi;
  strncpy(sheetQueue.air,  air,   sizeof(sheetQueue.air)  - 1);
  strncpy(sheetQueue.mode, modeS, sizeof(sheetQueue.mode) - 1);
  strncpy(sheetQueue.ssid, sSsid, sizeof(sheetQueue.ssid) - 1);
  sheetQueue.air[sizeof(sheetQueue.air)-1]   = '\0';
  sheetQueue.mode[sizeof(sheetQueue.mode)-1] = '\0';
  sheetQueue.ssid[sizeof(sheetQueue.ssid)-1] = '\0';
  for (int i = 0; sheetQueue.mode[i]; i++) if (sheetQueue.mode[i]==' ') sheetQueue.mode[i]='_';
  for (int i = 0; sheetQueue.ssid[i]; i++) if (sheetQueue.ssid[i]==' ') sheetQueue.ssid[i]='_';
  sheetQueue.ready = true;
}

// ═════════════════════════════════════════════════════════════════════════════
//  UPDATE THRESHOLD DISPLAY
// ═════════════════════════════════════════════════════════════════════════════
void updateThresholdDisplay() {
  char buf[80];
  snprintf(buf, sizeof(buf), "Sistem:<=%.2fV | Solar notif:<=%.2fV",
           threshVSistemLow, threshVSolarOverride);
  Serial.printf("[THRESH] Aktif: %s\n", buf);
  if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
    Blynk.virtualWrite(V17, threshVSistemLow);
    Blynk.virtualWrite(V18, threshVSolarOverride);
    Blynk.virtualWrite(V19, buf);
  }
}

// ═════════════════════════════════════════════════════════════════════════════
//  UPDATE JADWAL DISPLAY
// ═════════════════════════════════════════════════════════════════════════════
void updateJadwalDisplay() {
  char buf[60];
  if (modeJadwal == JADWAL_MATI)
    snprintf(buf, sizeof(buf), "Jadwal: MATI");
  else if (modeJadwal == JADWAL_JAM_TETAP)
    snprintf(buf, sizeof(buf), "Jam Tetap: %02d:%02d tiap hari", jadwalJam, jadwalMenit);
  else {
    if (jadwalIntervalMin >= 60)
      snprintf(buf, sizeof(buf), "Interval: %d jam %d menit",
               jadwalIntervalMin/60, jadwalIntervalMin%60);
    else
      snprintf(buf, sizeof(buf), "Interval: %d menit", jadwalIntervalMin);
  }
  Serial.printf("[JADWAL] %s\n", buf);
  if (WiFi.status() == WL_CONNECTED && Blynk.connected())
    Blynk.virtualWrite(V15, buf);
}

// ═════════════════════════════════════════════════════════════════════════════
//  runBackgroundTasks
// ═════════════════════════════════════════════════════════════════════════════
void runBackgroundTasks() {
  static bool inProgress = false;
  if (inProgress) return;
  inProgress = true;

  static unsigned long lastSensorBg = 0;
  if (millis() - lastSensorBg >= 2000UL) {
    lastSensorBg = millis();
    int sum = 0;
    for (int i = 0; i < 5; i++) { sum += analogRead(VOLTAGE_PIN); delay(2); }
    vSolar = ((sum / 5.0f / ADC_MAX) * VREF * RATIO) * KALIBRASI;
    vSistem = safeINA_V();
    iSolar  = safeINA_mA();
    pSolar  = safeINA_mW();
    waterStatus = digitalRead(waterLevelPin);
    if      (sedangSleep)                 modeStr = "SLEEP";
    else if (currentMode == STANDBY)      modeStr = "STANDBY";
    else if (currentMode == CLEANING)     modeStr = "CLEANING";
    else if (currentMode == FILL_WATER)   modeStr = "FILL_WATER";
    else if (currentMode == PIR_ALERT)    modeStr = "ADA BURUNG";
  }

  if (millis() - lastBlynkSync >= 10000UL) {
    lastBlynkSync = millis();
    if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
      const char* airStr = (waterStatus == HIGH) ? "PENUH" : "HABIS";
      Blynk.virtualWrite(V0, vSistem);
      Blynk.virtualWrite(V1, vSolar);
      Blynk.virtualWrite(V2, iSolar);
      Blynk.virtualWrite(V3, pSolar);
      Blynk.virtualWrite(V4, airStr);
      Blynk.virtualWrite(V5, sedangSleep ? "SLEEP (malam)" : modeStr);
    }
  }

  static unsigned long lastSlowBlynkBg = 0;
  if (millis() - lastSlowBlynkBg >= 30000UL) {
    lastSlowBlynkBg = millis();
    if (WiFi.status() == WL_CONNECTED && Blynk.connected()) {
      Blynk.virtualWrite(V6, WiFi.SSID());
      Blynk.virtualWrite(V7, WiFi.RSSI());
    }
  }

  if (!sedangSleep && millis() - lastGoogleSheet >= 60000UL) {
    lastGoogleSheet = millis();
    if (WiFi.status() == WL_CONNECTED) {
      enqueueSheets(vSistem, vSolar, iSolar, pSolar,
                    waterStatus == HIGH ? "PENUH" : "HABIS",
                    modeStr.c_str(), WiFi.SSID().c_str(), WiFi.RSSI());
    }
  }

  inProgress = false;
}

// ═════════════════════════════════════════════════════════════════════════════
//  pirValidDetect — debounce PIR tanpa delay (non-blocking)
// ═════════════════════════════════════════════════════════════════════════════
bool pirValidDetect() {
  if (digitalRead(pirPin) != HIGH) return false;
  // debounce non-blocking: baca ulang 2x dengan jeda singkat pakai millis
  unsigned long t = millis();
  while (millis() - t < 10) {}  // busy-wait 10ms max (jauh lebih cepat dari delay(30)×2)
  if (digitalRead(pirPin) != HIGH) return false;
  while (millis() - t < 20) {}
  if (digitalRead(pirPin) != HIGH) return false;
  return true;
}

// ═════════════════════════════════════════════════════════════════════════════
//  HELPER
// ═════════════════════════════════════════════════════════════════════════════
bool limitTertekan(int pin) { return digitalRead(pin) == HIGH; }

void stepMotor(int steps, bool arahCW) {
  digitalWrite(dirPin, arahCW ? LOW : HIGH);
  for (int i = 0; i < steps; i++) {
    digitalWrite(stepPin, HIGH); delayMicroseconds(500);
    digitalWrite(stepPin, LOW);  delayMicroseconds(500);
    if (i % 200 == 0) cleaningFeed();  // [NO-SENSOR] skip Blynk data & sensor saat cleaning
  }
}

// ═════════════════════════════════════════════════════════════════════════════
//  PEMBERSIHAN PANEL
// ═════════════════════════════════════════════════════════════════════════════
void jalankanPembersihanPanel() {
  Serial.println("\n[BERSIH] ===== MULAI PEMBERSIHAN =====");
  paksaSelesaiBersih = false;
  modeStr = "CLEANING";
  if (WiFi.status() == WL_CONNECTED && Blynk.connected())
    Blynk.virtualWrite(V5, "CLEANING");

  if (digitalRead(waterLevelPin) == LOW) {
    Serial.println("[BERSIH] Air kurang -> isi dulu...");
    isiAirManual();
    if (paksaSelesaiBersih) {
      Serial.println("[BERSIH] Dibatalkan saat isi air.");
      modeStr = "STANDBY"; return;
    }
  }

  Serial.println("[BERSIH] Pompa HIDUP...");
  digitalWrite(relayB, LOW);
  unsigned long pumpDelay = millis();
  while (millis() - pumpDelay < 3000) {
    cleaningFeed();
    if (paksaSelesaiBersih) break;
    // [NO-DELAY] tidak ada delay agar motor responsif
  }
  if (paksaSelesaiBersih) {
    digitalWrite(relayB, HIGH);
    Serial.println("[BERSIH] Dibatalkan setelah delay pompa.");
    modeStr = "STANDBY"; return;
  }

  digitalWrite(enablePin, LOW);
  Serial.println("[BERSIH] Motor aktif.\n");

  int  hitLimit1 = 0, hitLimit2 = 0, totalHit = 0;
  bool pumpOn    = true;
  const int  LIMIT_SELESAI  = 10;
  const int  LIMIT_POMPA    = 5;
  const unsigned long DEBOUNCE      = 200;
  const unsigned long MOTOR_TIMEOUT = 300000UL;
  unsigned long motorStart    = millis();
  unsigned long lastMonLog    = millis() + 6000;
  unsigned long lastLimit1Hit = 0, lastLimit2Hit = 0;

  while (!paksaSelesaiBersih) {
    cleaningFeed();
    if (millis() - motorStart > MOTOR_TIMEOUT) {
      Serial.println("[BERSIH] Timeout 5 menit -> selesai."); break;
    }
    if (paksaSelesaiBersih) break;

    if (millis() - lastMonLog >= 5000) {
      lastMonLog = millis();
      float vSis = safeINA_V();
      float vSol = ((analogRead(VOLTAGE_PIN) / ADC_MAX) * VREF * RATIO) * KALIBRASI;
      float iSol = safeINA_mA();
      Serial.printf("[MON] Pan:%.2fV Sol:%.2fV %.2fmA | L1:%d/%d L2:%d/%d Pompa:%s | Heap:%u\n",
        vSis, vSol, iSol, hitLimit1, LIMIT_SELESAI, hitLimit2, LIMIT_SELESAI,
        pumpOn ? "ON" : "OFF", ESP.getFreeHeap());
      // [NO-BLYNK-SENSOR] skip virtualWrite sensor saat cleaning agar tidak delay
    }

    if (Serial.available() > 0) {
      String c = Serial.readStringUntil('\n');
      c.trim(); c.toLowerCase();
      if (c == "standby") { hentikanSemua(); break; }
    }

    // ── Gerak CW ──────────────────────────────────────────────────────────
    Serial.printf("[BERSIH] >> CW  L1:%d/%d L2:%d/%d Pompa:%s\n",
      hitLimit1, LIMIT_SELESAI, hitLimit2, LIMIT_SELESAI, pumpOn ? "ON" : "OFF");
    digitalWrite(dirPin, LOW);
    while (!paksaSelesaiBersih) {
      cleaningFeed();
      if (millis() - motorStart > MOTOR_TIMEOUT) { paksaSelesaiBersih = true; break; }
      if (Serial.available() > 0) {
        String c = Serial.readStringUntil('\n');
        c.trim(); c.toLowerCase();
        if (c == "standby") { hentikanSemua(); break; }
      }
      if (paksaSelesaiBersih) break;
      digitalWrite(stepPin, HIGH); delayMicroseconds(500);
      digitalWrite(stepPin, LOW);  delayMicroseconds(500);
      if (limitTertekan(limitPin1) && millis() - lastLimit1Hit > DEBOUNCE) {
        lastLimit1Hit = millis(); hitLimit1++; totalHit++;
        Serial.printf("[LIMIT1] Hit %d (total:%d)\n", hitLimit1, totalHit);
        if (pumpOn && totalHit >= LIMIT_POMPA) {
          digitalWrite(relayB, HIGH); pumpOn = false;
          Serial.println("[BERSIH] Pompa MATI.");
        }
        if (hitLimit1 >= LIMIT_SELESAI) { paksaSelesaiBersih = true; break; }
        stepMotor(300, false); break;
      }
      if (limitTertekan(limitPin2) && millis() - lastLimit2Hit > DEBOUNCE) {
        lastLimit2Hit = millis(); hitLimit2++; totalHit++;
        Serial.printf("[LIMIT2] Hit CW antisipasi %d (total:%d)\n", hitLimit2, totalHit);
        if (pumpOn && totalHit >= LIMIT_POMPA) {
          digitalWrite(relayB, HIGH); pumpOn = false;
          Serial.println("[BERSIH] Pompa MATI.");
        }
        if (hitLimit2 >= LIMIT_SELESAI) { paksaSelesaiBersih = true; break; }
        stepMotor(300, true); break;
      }
    }
    if (paksaSelesaiBersih) break;

    // ── Gerak CCW ─────────────────────────────────────────────────────────
    Serial.printf("[BERSIH] << CCW L1:%d/%d L2:%d/%d Pompa:%s\n",
      hitLimit1, LIMIT_SELESAI, hitLimit2, LIMIT_SELESAI, pumpOn ? "ON" : "OFF");
    digitalWrite(dirPin, HIGH);
    while (!paksaSelesaiBersih) {
      cleaningFeed();
      if (millis() - motorStart > MOTOR_TIMEOUT) { paksaSelesaiBersih = true; break; }
      if (Serial.available() > 0) {
        String c = Serial.readStringUntil('\n');
        c.trim(); c.toLowerCase();
        if (c == "standby") { hentikanSemua(); break; }
      }
      if (paksaSelesaiBersih) break;
      digitalWrite(stepPin, HIGH); delayMicroseconds(500);
      digitalWrite(stepPin, LOW);  delayMicroseconds(500);
      if (limitTertekan(limitPin2) && millis() - lastLimit2Hit > DEBOUNCE) {
        lastLimit2Hit = millis(); hitLimit2++; totalHit++;
        Serial.printf("[LIMIT2] Hit %d (total:%d)\n", hitLimit2, totalHit);
        if (pumpOn && totalHit >= LIMIT_POMPA) {
          digitalWrite(relayB, HIGH); pumpOn = false;
          Serial.println("[BERSIH] Pompa MATI.");
        }
        if (hitLimit2 >= LIMIT_SELESAI) { paksaSelesaiBersih = true; break; }
        stepMotor(300, true); break;
      }
      if (limitTertekan(limitPin1) && millis() - lastLimit1Hit > DEBOUNCE) {
        lastLimit1Hit = millis(); hitLimit1++; totalHit++;
        Serial.printf("[LIMIT1] Hit CCW antisipasi %d (total:%d)\n", hitLimit1, totalHit);
        if (pumpOn && totalHit >= LIMIT_POMPA) {
          digitalWrite(relayB, HIGH); pumpOn = false;
          Serial.println("[BERSIH] Pompa MATI.");
        }
        if (hitLimit1 >= LIMIT_SELESAI) { paksaSelesaiBersih = true; break; }
        stepMotor(300, false); break;
      }
    }
    if (paksaSelesaiBersih) break;
  }

  digitalWrite(relayB,    HIGH);
  digitalWrite(enablePin, HIGH);
  Serial.println("[BERSIH] ===== SELESAI / DIHENTIKAN =====\n");
  modeStr = "STANDBY";
  pirCooldownUntil = millis() + PIR_COOLDOWN_MS;
  lastPIR          = millis();
  updateSensorBackground();
  if (WiFi.status() == WL_CONNECTED)
    enqueueSheets(vSistem, vSolar, iSolar, pSolar,
                  waterStatus == HIGH ? "PENUH" : "HABIS",
                  "CLEANING_DONE", WiFi.SSID().c_str(), WiFi.RSSI());
  if (WiFi.status() == WL_CONNECTED && Blynk.connected())
    Blynk.virtualWrite(V5, modeStr);
}

// ═════════════════════════════════════════════════════════════════════════════
//  ISI AIR MANUAL
// ═════════════════════════════════════════════════════════════════════════════
void isiAirManual() {
  Serial.println("[AIR] Mengisi air...");
  unsigned long timeout    = millis();
  unsigned long lastAirLog = millis();
  while (digitalRead(waterLevelPin) == LOW) {
    cleaningFeed();
    if (paksaSelesaiBersih) { Serial.println("[AIR] Dihentikan paksa."); break; }
    digitalWrite(relayC, LOW);
    if (millis() - lastAirLog >= 1000) {
      lastAirLog = millis();
      Serial.printf("[AIR] Mengisi... (%lus)\n", (millis() - timeout) / 1000);
    }
    if (Serial.available() > 0) {
      String c = Serial.readStringUntil('\n'); c.trim();
      if (c == "standby") { hentikanSemua(); break; }
    }
    // [NO-DELAY] tidak ada delay(1000) agar tidak blocking
    if (millis() - timeout > 600000UL) { Serial.println("[WARN] Timeout pengisian air!"); break; }
  }
  digitalWrite(relayC, HIGH);
  Serial.println("[AIR] Selesai.");
  pirCooldownUntil = millis() + 5000UL;
  lastPIR          = millis();
}

// ═════════════════════════════════════════════════════════════════════════════
//  PRINT FUNCTIONS
// ═════════════════════════════════════════════════════════════════════════════
void printMenu() {
  Serial.println("\n+===========================================================+");
  Serial.println("|         DAFTAR PERINTAH  v2.8.1 (no-WDT)                 |");
  Serial.println("+===========================================================+");
  Serial.println("| bersih               -> Pembersihan manual               |");
  Serial.println("| air                  -> Isi air manual                   |");
  Serial.println("| standby              -> Paksa standby (hentikan semua)   |");
  Serial.println("| status               -> Status sistem lengkap            |");
  Serial.println("| tegangan             -> Info tegangan & sensor           |");
  Serial.println("| jadwal               -> Info jadwal                      |");
  Serial.println("| jadwal jam 08:00     -> Set jam tetap harian             |");
  Serial.println("| jadwal interval 90   -> Set tiap N menit                 |");
  Serial.println("| jadwal mati          -> Matikan jadwal                   |");
  Serial.println("| rssi / wifi          -> Info WiFi & kualitas sinyal      |");
  Serial.println("| waktu                -> Waktu WITA saat ini              |");
  Serial.println("+===========================================================+");
  Serial.println("| set sistem 11.5      -> Batas warning tegangan sistem    |");
  Serial.println("| set solar 17.0       -> Batas notifikasi solar rendah    |");
  Serial.println("| buzzer on / off      -> Aktifkan / nonaktifkan buzzer    |");
  Serial.println("+===========================================================+");
  Serial.println("| sleep on             -> Aktifkan fitur jam tidur         |");
  Serial.println("| sleep off            -> Nonaktifkan (sistem 24 jam)      |");
  Serial.println("| sleep jam tidur 18   -> Ubah jam mulai tidur             |");
  Serial.println("| sleep jam bangun 6   -> Ubah jam bangun                  |");
  Serial.println("+===========================================================+");
  Serial.println("| ina debug            -> Bacaan INA219 (= vSistem)        |");
  Serial.println("| ina recal            -> Kalibrasi ulang INA219           |");
  Serial.println("+===========================================================+");
  Serial.printf( "|  Sensor  : INA219=Panel Surya | ADC35=Baterai             |\n");
  Serial.printf( "|  Sleep   : %-6s | %02d:00 - %02d:00                      |\n",
    sleepModeEnabled ? "AKTIF" : "MATI", jamTidurMalam, jamBangunPagi);
  Serial.printf( "|  Buzzer  : %-8s                                    |\n",
    buzzerEnabled ? "AKTIF" : "NONAKTIF");
  Serial.printf( "|  Heap    : %u bytes                               |\n",
    ESP.getFreeHeap());
  Serial.println("+===========================================================+\n");
}

void printTegangan() {
  float shuntMV = ina1.getShuntVoltage_mV();
  Serial.println("\n------------ INFO TEGANGAN ----------------------------------");
  Serial.println("  [INA219 = Tegangan PANEL SURYA | ADC35 = Tegangan BATERAI]");
  Serial.printf("  Tegangan Panel  (INA219) : %.4f V%s\n", vSistem,
    vSistem <= threshVSistemLow ? "  RENDAH!" : "");
  Serial.printf("  Tegangan Baterai(ADC35)  : %.4f V%s\n", vSolar,
    (vSolar > 0.0f && vSolar <= threshVSolarOverride) ? "  RENDAH (notif)!" : "");
  Serial.printf("  Arus (INA219 shunt)      : %.2f mA\n", iSolar);
  Serial.printf("  Daya                     : %.2f mW\n", pSolar);
  Serial.printf("  Batas Panel              : <= %.2f V\n", threshVSistemLow);
  Serial.printf("  Batas Baterai notif      : <= %.2f V\n", threshVSolarOverride);
  Serial.println("------------ INA219 RAW -------------------------------------");
  Serial.printf("  Bus Voltage raw : %.4f V (faktor kalib ×%.5f)\n",
                ina1.getBusVoltage_V(), (float)INA_V_KALIBRASI);
  Serial.printf("  Shunt Voltage   : %.4f mV\n", shuntMV);
  Serial.printf("  Shunt Raw (est) : %d\n",       getShuntRaw());
  Serial.printf("  Cal register    : %u\n",        INA219_CAL_VALUE);
  Serial.println("--------------------------------------------------------------\n");
}

void printJadwal() {
  Serial.println("\n------------ INFO JADWAL ------------------------------------");
  const char* mn = modeJadwal == JADWAL_MATI ? "MATI" :
                   modeJadwal == JADWAL_JAM_TETAP ? "JAM TETAP" : "INTERVAL";
  Serial.printf("  Mode     : %s\n", mn);
  if (modeJadwal == JADWAL_JAM_TETAP) {
    Serial.printf("  Jam      : %02d:%02d setiap hari\n", jadwalJam, jadwalMenit);
    Serial.printf("  Hari ini : %s\n", sudahBersihHariIni ? "SUDAH" : "BELUM");
  } else if (modeJadwal == JADWAL_INTERVAL) {
    unsigned long intervalMs = (unsigned long)jadwalIntervalMin * 60000UL;
    unsigned long sudahMs    = millis() - lastJadwalBersih;
    unsigned long sisaMs     = intervalMs > sudahMs ? intervalMs - sudahMs : 0;
    Serial.printf("  Interval   : %d jam %d menit\n", jadwalIntervalMin/60, jadwalIntervalMin%60);
    Serial.printf("  Berikutnya : %luh %lum %lus lagi\n",
      sisaMs/3600000UL, (sisaMs%3600000UL)/60000UL, (sisaMs%60000UL)/1000UL);
  }
  Serial.println("--------------------------------------------------------------\n");
}

void printStatus() {
  const char* md = sedangSleep ? "SLEEP (malam)" :
                   currentMode == STANDBY    ? "STANDBY"    :
                   currentMode == CLEANING   ? "CLEANING"   :
                   currentMode == FILL_WATER ? "FILL_WATER" : "PIR_ALERT";
  struct tm ti;
  char wStr[64] = "-";
  if (getLocalTime(&ti)) {
    const char* hari[] = {"Minggu","Senin","Selasa","Rabu","Kamis","Jumat","Sabtu"};
    snprintf(wStr, sizeof(wStr), "%s %02d/%02d/%04d %02d:%02d:%02d",
      hari[ti.tm_wday], ti.tm_mday, ti.tm_mon+1, ti.tm_year+1900,
      ti.tm_hour, ti.tm_min, ti.tm_sec);
  }
  const char* mj = modeJadwal == JADWAL_MATI ? "MATI" :
                   modeJadwal == JADWAL_JAM_TETAP ? "JAM TETAP" : "INTERVAL";
  Serial.println("\n------------ STATUS -----------------------------------------");
  Serial.printf("  Mode          : %s\n",      md);
  Serial.printf("  Waktu         : %s WITA\n", wStr);
  Serial.printf("  Tegangan Pan  : %.4fV (INA219)%s\n", vSistem,
    vSistem <= threshVSistemLow ? " RENDAH!" : "");
  Serial.printf("  Tegangan Bat  : %.4fV (ADC35)%s\n",  vSolar,
    (vSolar>0&&vSolar<=threshVSolarOverride) ? " RENDAH!" : "");
  Serial.printf("  Arus Panel    : %.2f mA\n", iSolar);
  Serial.printf("  Daya Panel    : %.2f mW\n", pSolar);
  Serial.printf("  Air           : %s\n",      waterStatus == HIGH ? "PENUH" : "HABIS");
  Serial.printf("  PIR           : %s\n",
    millis()-systemStartTime<=5000 ? "KALIBRASI..." : "AKTIF");
  Serial.printf("  Buzzer        : %s\n",      buzzerEnabled ? "AKTIF" : "NONAKTIF");
  Serial.printf("  Sleep Fitur   : %s | %02d:00 - %02d:00\n",
    sleepModeEnabled ? "AKTIF" : "NONAKTIF", jamTidurMalam, jamBangunPagi);
  Serial.printf("  Sleep Status  : %s\n",      sedangSleep ? "SEDANG SLEEP" : "AKTIF");
  Serial.printf("  Jadwal        : %s\n",      mj);
  if (modeJadwal == JADWAL_JAM_TETAP)
    Serial.printf("  Jam Bersih    : %02d:%02d\n", jadwalJam, jadwalMenit);
  else if (modeJadwal == JADWAL_INTERVAL)
    Serial.printf("  Interval      : %d jam %d menit\n",
      jadwalIntervalMin/60, jadwalIntervalMin%60);
  Serial.printf("  WiFi          : %s\n",
    WiFi.status()==WL_CONNECTED ? "Terhubung" : "Terputus");
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("  SSID          : %s\n",    WiFi.SSID().c_str());
    Serial.printf("  RSSI          : %d dBm\n", WiFi.RSSI());
  }
  Serial.printf("  Free Heap     : %u bytes\n", ESP.getFreeHeap());
  Serial.printf("  Uptime        : %lu menit\n", millis() / 60000UL);
  Serial.println("--------------------------------------------------------------\n");
}

void printWifi() {
  Serial.println("\n------------ WiFi INFO --------------------------------------");
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("  Status  : TERPUTUS");
  } else {
    int rssi = WiFi.RSSI();
    Serial.printf("  Status  : Terhubung\n");
    Serial.printf("  SSID    : %s\n",  WiFi.SSID().c_str());
    Serial.printf("  IP      : %s\n",  WiFi.localIP().toString().c_str());
    Serial.printf("  RSSI    : %d dBm -- %s\n", rssi,
      rssi>=-50?"Sangat Bagus":rssi>=-60?"Bagus":rssi>=-70?"Cukup":
      rssi>=-80?"Lemah":"Sangat Lemah");
    Serial.printf("  Channel : %d\n",  WiFi.channel());
  }
  Serial.println("--------------------------------------------------------------\n");
}

void printWaktu() {
  struct tm ti;
  if (!getLocalTime(&ti)) { Serial.println("[WARN] Gagal ambil NTP.\n"); return; }
  const char* hari[] = {"Minggu","Senin","Selasa","Rabu","Kamis","Jumat","Sabtu"};
  Serial.printf("\n[WAKTU] %s, %02d/%02d/%04d %02d:%02d:%02d WITA\n\n",
    hari[ti.tm_wday], ti.tm_mday, ti.tm_mon+1, ti.tm_year+1900,
    ti.tm_hour, ti.tm_min, ti.tm_sec);
}
