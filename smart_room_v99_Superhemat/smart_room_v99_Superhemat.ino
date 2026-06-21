// ============================================================
//  SMART Room - People Counter + Auto Relay Control
//  Blynk Edgent (ESP32)
//  >>> VERSI SUPER DUPER HEMAT MESSAGE <<<
//
//  PRINSIP HEMAT:
//  - TIDAK ADA timer/interval rutin yang kirim data ke Blynk
//  - LCD hanya update saat ADA PERUBAHAN (jumlah orang/mode berubah)
//  - Status relay (V0/V1) hanya kirim SAAT BERUBAH, bukan tiap
//    kali updateRelay() dipanggil
//  - BLYNK_CONNECTED() tidak lagi paksa kirim ulang semua data,
//    syncAll() menarik dari server (tidak masuk quota kirim)
//
//  Estimasi: dengan pemakaian normal (puluhan kali orang
//  keluar-masuk per hari), message per hari jauh di bawah 100.
// ============================================================
#define BLYNK_TEMPLATE_ID "Code Template"
#define BLYNK_TEMPLATE_NAME "Name Template"
#define BLYNK_FIRMWARE_VERSION "0.1.0"
#define BLYNK_PRINT Serial
#define APP_DEBUG
#define USE_ESP32_DEV_MODULE
#include "BlynkEdgent.h"


// ==================== PIN RELAY ====================
#define RELAY1_PIN 13   // Lampu
#define RELAY2_PIN 12   // AC

// ==================== PIN SENSOR IR ====================
#define IR1_PIN 26   // Sensor MASUK
#define IR2_PIN 27   // Sensor KELUAR

// ==================== VARIABEL ====================
int  jumlahOrang  = 0;
bool autoMode     = true;

// Debounce IR
bool ir1Last      = HIGH;
bool ir2Last      = HIGH;

// Cache nilai terakhir yang SUDAH dikirim/ditampilkan,
// supaya tidak kirim ulang data yang sama berkali-kali
int  lastRelay0Sent    = -1;   // -1 = belum pernah kirim
int  lastRelay1Sent    = -1;
int  lastJumlahShown   = -1;
bool lastAutoModeShown = true;
bool lcdFirstRun       = true;

// WidgetLCD (tanpa BlynkTimer -- tidak ada polling rutin sama sekali)
WidgetLCD lcd(V2);

// ==================================================
//  Kirim status 1 relay ke Blynk HANYA kalau berubah
// ==================================================
void sendRelay0(int state)
{
  if (state != lastRelay0Sent)
  {
    Blynk.virtualWrite(V0, state);
    lastRelay0Sent = state;
  }
}

void sendRelay1(int state)
{
  if (state != lastRelay1Sent)
  {
    Blynk.virtualWrite(V1, state);
    lastRelay1Sent = state;
  }
}

// ==================================================
//  Update relay berdasarkan mode & jumlah orang
//  Kirim ke Blynk HANYA kalau status benar-benar berubah
// ==================================================
void updateRelay()
{
  if (!autoMode) return;  // mode manual: relay dikontrol via BLYNK_WRITE langsung

  int relayState = (jumlahOrang >= 1) ? 1 : 0;

  digitalWrite(RELAY1_PIN, relayState ? LOW : HIGH);
  digitalWrite(RELAY2_PIN, relayState ? LOW : HIGH);

  sendRelay0(relayState);
  sendRelay1(relayState);
}

// ==================================================
//  Update LCD — HANYA kirim kalau ada perubahan data
//  Dipanggil SAAT EVENT terjadi (bukan timer/interval rutin)
// ==================================================
void updateLCD()
{
  if (!Blynk.connected()) return;

  bool adaPerubahan = (jumlahOrang != lastJumlahShown) ||
                       (autoMode != lastAutoModeShown) ||
                       lcdFirstRun;

  if (!adaPerubahan) return;  // data sama persis, skip kirim

  String baris0 = "Orang: " + String(jumlahOrang);
  while (baris0.length() < 16) baris0 += " ";
  lcd.print(0, 0, baris0);
  lcd.print(0, 1, autoMode ? "Mode: OTOMATIS  " : "Mode: MANUAL    ");

  lastJumlahShown   = jumlahOrang;
  lastAutoModeShown = autoMode;
  lcdFirstRun = false;
}

// ==================================================
//  Baca sensor IR
//  IR1 LOW → MASUK (+1)
//  IR2 LOW → KELUAR (-1)
// ==================================================
int irState = 0;
unsigned long stateTimeout = 0;
#define STATE_TIMEOUT_MS 3000  // Reset state jika tidak selesai dalam 3 detik

void peopleCounter()
{
  bool ir1 = digitalRead(IR1_PIN);
  bool ir2 = digitalRead(IR2_PIN);
  unsigned long now = millis();

  if (irState != 0 && (now - stateTimeout > STATE_TIMEOUT_MS))
  {
    Serial.println("State timeout, reset.");
    irState = 0;
  }

  switch (irState)
  {
    case 0:  // IDLE - tunggu sensor pertama
      if (ir1 == LOW && ir1Last == HIGH)
      {
        irState = 1;
        stateTimeout = now;
        Serial.println("IR1 terhalang, menunggu IR2...");
      }
      else if (ir2 == LOW && ir2Last == HIGH)
      {
        irState = 2;
        stateTimeout = now;
        Serial.println("IR2 terhalang, menunggu IR1...");
      }
      break;

    case 1:  // IR1 sudah terhalang, tunggu IR2 → MASUK
      if (ir2 == LOW && ir2Last == HIGH)
      {
        jumlahOrang++;
        Serial.print("MASUK | Jumlah Orang = ");
        Serial.println(jumlahOrang);
        updateRelay();   // hanya kirim Blynk jika status relay berubah
        updateLCD();     // hanya kirim Blynk jika data LCD berubah
        irState = 0;
      }
      break;

    case 2:  // IR2 sudah terhalang, tunggu IR1 → KELUAR
      if (ir1 == LOW && ir1Last == HIGH)
      {
        if (jumlahOrang > 0) jumlahOrang--;
        Serial.print("KELUAR | Jumlah Orang = ");
        Serial.println(jumlahOrang);
        updateRelay();
        updateLCD();
        irState = 0;
      }
      break;
  }

  ir1Last = ir1;
  ir2Last = ir2;
}

// ==================================================
void setup()
{
  Serial.begin(115200);
  delay(100);

  pinMode(RELAY1_PIN, OUTPUT);
  pinMode(RELAY2_PIN, OUTPUT);
  digitalWrite(RELAY1_PIN, HIGH);
  digitalWrite(RELAY2_PIN, HIGH);

  pinMode(IR1_PIN, INPUT_PULLUP);
  pinMode(IR2_PIN, INPUT_PULLUP);

  BlynkEdgent.begin();

  // TIDAK ADA timer.setInterval() di sini -- LCD hanya update
  // saat ada event (orang masuk/keluar), bukan rutin per waktu.
}

// ==================================================
void loop()
{
  BlynkEdgent.run();

  if (!Blynk.connected())
  {
    Blynk.connect();
    delay(2000);
  }

  peopleCounter();
}

// ============================================================
//  V0 = Tombol Manual Lampu (Relay 1) -- aktif saat mode MANUAL
// ============================================================
BLYNK_WRITE(V0)
{
  if (!autoMode)
  {
    int value = param.asInt();
    digitalWrite(RELAY1_PIN, value ? LOW : HIGH);
    lastRelay0Sent = value;  // update cache, jangan dikirim ulang sia-sia
    Serial.print("Manual Lampu: ");
    Serial.println(value ? "ON" : "OFF");
  }
}

// ============================================================
//  V1 = Tombol Manual AC (Relay 2) -- aktif saat mode MANUAL
// ============================================================
BLYNK_WRITE(V1)
{
  if (!autoMode)
  {
    int value = param.asInt();
    digitalWrite(RELAY2_PIN, value ? LOW : HIGH);
    lastRelay1Sent = value;
    Serial.print("Manual AC: ");
    Serial.println(value ? "ON" : "OFF");
  }
}

// ============================================================
//  V3 = Tombol Otomatis ON / OFF
// ============================================================
BLYNK_WRITE(V3)
{
  autoMode = param.asInt();

  if (autoMode)
  {
    Serial.println("MODE: OTOMATIS");
    updateRelay();
  }
  else
  {
    Serial.println("MODE: MANUAL");
    digitalWrite(RELAY1_PIN, HIGH);
    digitalWrite(RELAY2_PIN, HIGH);
    sendRelay0(0);
    sendRelay1(0);
  }
  lcdFirstRun = true;  // paksa LCD update 1x karena mode berubah
  updateLCD();
}

// ============================================================
//  Saat Blynk terhubung: syncAll() MENARIK data dari server
//  (tidak menghabiskan quota kirim device). Status relay & LCD
//  hanya dikirim ULANG 1x kalau memang perlu sync ulang.
// ============================================================
BLYNK_CONNECTED()
{
  Blynk.syncAll();
  lcdFirstRun = true;
  lastRelay0Sent = -1;   // reset cache supaya 1x sync ulang ke server
  lastRelay1Sent = -1;
  updateRelay();
  updateLCD();
}

// ============================================================
//  PEMETAAN VIRTUAL PIN:
//  V0 → Tombol Manual Lampu  (Button, Switch mode)
//  V1 → Tombol Manual AC     (Button, Switch mode)
//  V2 → LCD Jumlah Orang     (LCD Widget, 2 baris)
//  V3 → Tombol Otomatis      (Button, Switch mode, label ON/OFF)
//
//  CATATAN HEMAT MESSAGE:
//  - V4 (jumlah orang numerik) DIHAPUS dari pengiriman Blynk,
//    cukup terlihat di LCD (V2) dan Serial Monitor.
//  - TIDAK ADA timer/interval rutin sama sekali -- semua kirim
//    data hanya terjadi SAAT EVENT (orang masuk/keluar, atau
//    user ubah mode/tombol dari app).
//  - Estimasi message: 2x per event orang lewat (1x relay jika
//    berubah, 1x LCD jika berubah) -- kalau 30-40x orang
//    keluar-masuk per hari, total message per hari masih jauh
//    di bawah 100.
// ============================================================
