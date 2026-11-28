
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include <time.h>

// ==========================================
// 1. KONFIGURASI WI-FI
// ==========================================
const char* WIFI_SSID = "NAMA_WIFI";
const char* WIFI_PASS = "PASSWORD_WIFI";

// ==========================================
// 2. KONFIGURASI TELEGRAM
// ==========================================
#define BOT_TOKEN "TOKEN_BOT_BARU"

const char* CHAT_IDS[] = {
  "ID_TELEGRAM_1",
  "ID_TELEGRAM_2",
  "ID_TELEGRAM_3"
};

const int JUMLAH_CHAT =
  sizeof(CHAT_IDS) / sizeof(CHAT_IDS[0]);

WiFiClientSecure telegramClient;
UniversalTelegramBot bot(BOT_TOKEN, telegramClient);

// ==========================================
// 3. KONFIGURASI PIN
// ==========================================
#define MERAH 25
#define KUNING 26
#define HIJAU 27
#define BUZZER 13

#define TRIG 32
#define ECHO 33

// ==========================================
// 4. KONFIGURASI TABUNG
// ==========================================
const float TINGGI_TABUNG = 5.0;

// Batas tinggi limbah dalam meter
const float BATAS_AMAN = 1.0;
const float BATAS_PANTAU = 4.0;

// ==========================================
// 5. PENGATURAN WAKTU
// ==========================================
const unsigned long INTERVAL_SENSOR = 1000;
const unsigned long INTERVAL_TELEGRAM = 1500;
const unsigned long INTERVAL_PENCATATAN = 60000;

unsigned long waktuSensor = 0;
unsigned long waktuTelegram = 0;
unsigned long waktuPencatatan = 0;

int hariTerakhirRekap = -1;
int tahunTerakhirRekap = -1;

float jarakSekarang = -1;
float tinggiLimbahSekarang = -1;

bool notifPenuhTerkirim = false;

// ==========================================
// 6. DATA REKAP HARIAN
// ==========================================
float totalJarakPerJam[24] = {0};
int jumlahSampelPerJam[24] = {0};

int totalAman = 0;
int totalPantau = 0;
int totalPenuh = 0;
int totalSensorError = 0;

int kejadianPenuh = 0;

float jarakMinimum = 9999;
float jarakMaksimum = 0;

// ==========================================
// 7. MEMERIKSA CHAT ID
// ==========================================
bool chatDiizinkan(String chat_id) {

  for (int i = 0; i < JUMLAH_CHAT; i++) {

    if (chat_id == String(CHAT_IDS[i])) {
      return true;
    }
  }

  return false;
}

// ==========================================
// 8. MENGIRIM PESAN KE SEMUA CHAT
// ==========================================
void kirimKeSemua(String pesan) {

  for (int i = 0; i < JUMLAH_CHAT; i++) {

    bot.sendMessage(
      String(CHAT_IDS[i]),
      pesan,
      ""
    );
  }
}

// ==========================================
// 9. MEMBACA SENSOR DAN KONVERSI KE METER
// ==========================================
float ukurJarak() {

  digitalWrite(TRIG, LOW);
  delayMicroseconds(2);

  digitalWrite(TRIG, HIGH);
  delayMicroseconds(10);

  digitalWrite(TRIG, LOW);

  long durasi = pulseIn(ECHO, HIGH, 40000);

  if (durasi == 0) {
    return -1;
  }

  // Hasil konversi langsung dalam meter
  float jarak = durasi * 0.000343 / 2.0;

  return jarak;
}

// ==========================================
// 10. MENGHITUNG TINGGI LIMBAH
// ==========================================
float hitungTinggiLimbah(float jarak) {

  if (jarak < 0 || jarak > TINGGI_TABUNG) {
    return -1;
  }

  float tinggi = TINGGI_TABUNG - jarak;

  return tinggi;
}

// ==========================================
// 11. MENENTUKAN STATUS LIMBAH
// ==========================================
String tentukanStatus(float tinggi) {

  if (tinggi < 0 || tinggi > TINGGI_TABUNG) {
    return "SENSOR TIDAK TERBACA";
  }

  if (tinggi < BATAS_AMAN) {
    return "AMAN";
  }

  else if (tinggi < BATAS_PANTAU) {
    return "PERLU DIPANTAU";
  }

  else {
    return "WADAH PENAMPUNGAN LIMBAH PENUH";
  }
}

// ==========================================
// 12. NOTIFIKASI LIMBAH PENUH
// ==========================================
void kirimPeringatanPenuh(
  float jarak,
  float tinggi
) {

  const char* variasiPesan[] = {

    "🚨 PERINGATAN SISTEM!\n\n"
    "🔴 WADAH PENAMPUNGAN LIMBAH PENUH!\n"
    "Kapasitas penampungan telah mencapai batas.\n"
    "⚠️ Segera lakukan pemeriksaan.",

    "📢 NOTIFIKASI SISTEM\n\n"
    "🔴 WADAH PENAMPUNGAN LIMBAH PENUH!\n"
    "Sistem mendeteksi bahwa wadah sudah penuh.\n"
    "⚠️ Mohon segera lakukan pengosongan.",

    "⚠️ ALERT KAPASITAS LIMBAH\n\n"
    "🔴 WADAH PENAMPUNGAN LIMBAH PENUH!\n"
    "Diperlukan tindakan segera dari petugas.\n"
    "📌 Mohon lakukan pemeriksaan.",

    "🚨 SMART INDUSTRIAL WASTE ALERT\n\n"
    "🔴 WADAH PENAMPUNGAN LIMBAH PENUH!\n"
    "Kondisi penampungan membutuhkan penanganan.\n"
    "♻️ Silakan koordinasikan pengosongan wadah."
  };

  int pilihan = random(0, 4);

  String pesan = String(variasiPesan[pilihan]);

  pesan += "\n\n📏 Jarak sensor: ";
  pesan += String(jarak, 2);
  pesan += " m";

  pesan += "\n📦 Tinggi limbah: ";
  pesan += String(tinggi, 2);
  pesan += " m";

  kirimKeSemua(pesan);
}

// ==========================================
// 13. MENGATUR LED DAN BUZZER
// ==========================================
void aturIndikator(float jarak) {

  digitalWrite(MERAH, LOW);
  digitalWrite(KUNING, LOW);
  digitalWrite(HIJAU, LOW);
  digitalWrite(BUZZER, LOW);

  tinggiLimbahSekarang = hitungTinggiLimbah(jarak);

  if (tinggiLimbahSekarang < 0) {

    Serial.println("⚠️ SENSOR TIDAK TERBACA");
    return;
  }

  float h = tinggiLimbahSekarang;

  // KONDISI HIJAU
  if (h < BATAS_AMAN) {

    digitalWrite(HIJAU, HIGH);

    Serial.println("🟢 STATUS: AMAN");

    notifPenuhTerkirim = false;
  }

  // KONDISI KUNING
  else if (h < BATAS_PANTAU) {

    digitalWrite(KUNING, HIGH);

    Serial.println("🟡 STATUS: PERLU DIPANTAU");

    notifPenuhTerkirim = false;
  }

  // KONDISI MERAH
  else {

    digitalWrite(MERAH, HIGH);
    digitalWrite(BUZZER, HIGH);

    Serial.println(
      "🔴 WADAH PENAMPUNGAN LIMBAH PENUH"
    );

    if (!notifPenuhTerkirim) {

      kirimPeringatanPenuh(jarak, h);

      kejadianPenuh++;

      notifPenuhTerkirim = true;
    }
  }
}

// ==========================================
// 14. MENYIMPAN DATA SETIAP MENIT
// ==========================================
void simpanDataHarian(float jarak) {

  struct tm waktu;

  if (!getLocalTime(&waktu)) {
    return;
  }

  int jam = waktu.tm_hour;

  float tinggi = hitungTinggiLimbah(jarak);

  if (tinggi < 0) {

    totalSensorError++;
    return;
  }

  totalJarakPerJam[jam] += jarak;
  jumlahSampelPerJam[jam]++;

  if (tinggi < BATAS_AMAN) {
    totalAman++;
  }

  else if (tinggi < BATAS_PANTAU) {
    totalPantau++;
  }

  else {
    totalPenuh++;
  }

  if (jarak < jarakMinimum) {
    jarakMinimum = jarak;
  }

  if (jarak > jarakMaksimum) {
    jarakMaksimum = jarak;
  }
}

// ==========================================
// 15. URL ENCODING
// ==========================================
String urlEncode(String teks) {

  String hasil = "";

  char hex[] = "0123456789ABCDEF";

  for (int i = 0; i < teks.length(); i++) {

    uint8_t c = (uint8_t)teks[i];

    if (
      (c >= 'a' && c <= 'z') ||
      (c >= 'A' && c <= 'Z') ||
      (c >= '0' && c <= '9') ||
      c == '-' || c == '_' ||
      c == '.' || c == '~'
    ) {

      hasil += (char)c;
    }

    else {

      hasil += '%';
      hasil += hex[c >> 4];
      hasil += hex[c & 0x0F];
    }
  }

  return hasil;
}

// ==========================================
// 16. MEMBUAT GRAFIK PNG
// ==========================================
String buatGrafikPNG() {

  DynamicJsonDocument dokumen(12000);

  dokumen["width"] = 1000;
  dokumen["height"] = 600;
  dokumen["format"] = "png";
  dokumen["backgroundColor"] = "#FFFFFF";
  dokumen["version"] = "4";

  JsonObject chart =
    dokumen.createNestedObject("chart");

  chart["type"] = "line";

  JsonObject data =
    chart.createNestedObject("data");

  JsonArray labels =
    data.createNestedArray("labels");

  JsonArray datasets =
    data.createNestedArray("datasets");

  JsonObject dataset =
    datasets.createNestedObject();

  dataset["label"] =
    "Jarak sensor ke permukaan limbah (m)";

  dataset["borderColor"] = "#2563EB";
  dataset["backgroundColor"] =
    "rgba(37,99,235,0.15)";

  dataset["fill"] = true;
  dataset["tension"] = 0.3;

  JsonArray nilaiJarak =
    dataset.createNestedArray("data");

  for (int i = 0; i < 24; i++) {

    char labelJam[10];

    sprintf(labelJam, "%02d:00", i);

    labels.add(labelJam);

    if (jumlahSampelPerJam[i] > 0) {

      float rataRata =
        totalJarakPerJam[i] /
        jumlahSampelPerJam[i];

      nilaiJarak.add(rataRata);
    }

    else {

      nilaiJarak.add(nullptr);
    }
  }

  JsonObject options =
    chart.createNestedObject("options");

  JsonObject plugins =
    options.createNestedObject("plugins");

  JsonObject title =
    plugins.createNestedObject("title");

  title["display"] = true;
  title["text"] =
    "Grafik Pemantauan Limbah Harian";

  JsonObject scales =
    options.createNestedObject("scales");

  JsonObject y =
    scales.createNestedObject("y");

  JsonObject judulY =
    y.createNestedObject("title");

  judulY["display"] = true;
  judulY["text"] = "Jarak sensor (m)";

  String isiJSON;

  serializeJson(dokumen, isiJSON);

  WiFiClientSecure koneksi;
  koneksi.setInsecure();

  HTTPClient https;

  https.begin(
    koneksi,
    "https://quickchart.io/chart/create"
  );

  https.addHeader(
    "Content-Type",
    "application/json"
  );

  int kode = https.POST(isiJSON);

  String jawaban = https.getString();

  https.end();

  if (kode != 200) {

    Serial.println("Gagal membuat grafik.");
    Serial.println(jawaban);

    return "";
  }

  DynamicJsonDocument hasil(2048);

  DeserializationError error =
    deserializeJson(hasil, jawaban);

  if (error || !hasil["success"]) {
    return "";
  }

  return hasil["url"].as<String>();
}

// ==========================================
// 17. MENGIRIM GAMBAR KE TELEGRAM
// ==========================================
bool kirimFotoTelegram(
  String chat_id,
  String urlFoto,
  String caption
) {

  WiFiClientSecure koneksi;
  koneksi.setInsecure();

  HTTPClient https;

  String alamat =
    "https://api.telegram.org/bot" +
    String(BOT_TOKEN) +
    "/sendPhoto";

  https.begin(koneksi, alamat);

  https.addHeader(
    "Content-Type",
    "application/x-www-form-urlencoded"
  );

  String data =
    "chat_id=" + urlEncode(chat_id) +
    "&photo=" + urlEncode(urlFoto) +
    "&caption=" + urlEncode(caption);

  int kode = https.POST(data);

  String jawaban = https.getString();

  https.end();

  Serial.println(jawaban);

  return kode == 200;
}

// ==========================================
// 18. MEMBUAT REKAP HARIAN
// ==========================================
String buatRekapHarian() {

  struct tm waktu;

  if (!getLocalTime(&waktu)) {
    return "Waktu tidak tersedia.";
  }

  char tanggal[20];

  strftime(
    tanggal,
    sizeof(tanggal),
    "%d-%m-%Y",
    &waktu
  );

  String pesan =
    "🏭 REKAP HARIAN PEMANTAUAN LIMBAH\n\n";

  pesan += "📅 Tanggal: ";
  pesan += String(tanggal);

  pesan += "\n\n📊 RINGKASAN KONDISI";

  pesan += "\n🟢 Aman: ";
  pesan += String(totalAman);

  pesan += "\n🟡 Perlu dipantau: ";
  pesan += String(totalPantau);

  pesan += "\n🔴 Penuh: ";
  pesan += String(totalPenuh);

  pesan += "\n⚠️ Sensor error: ";
  pesan += String(totalSensorError);

  pesan += "\n\n🚨 Kejadian wadah penuh: ";
  pesan += String(kejadianPenuh);

  if (jarakMinimum != 9999) {

    pesan += "\n\n📏 Jarak minimum: ";
    pesan += String(jarakMinimum, 2);
    pesan += " m";

    pesan += "\n📏 Jarak maksimum: ";
    pesan += String(jarakMaksimum, 2);
    pesan += " m";
  }

  pesan += "\n\n📦 Tinggi tabung: 5,00 m";
  pesan += "\n🕡 Waktu rekap: 18.30 WIB";

  return pesan;
}

// ==========================================
// 19. MENGIRIM REKAP DAN GRAFIK
// ==========================================
void kirimRekapHarian() {

  Serial.println("Membuat rekap harian...");

  String urlGrafik = buatGrafikPNG();

  if (urlGrafik == "") {

    kirimKeSemua(
      "⚠️ Grafik harian gagal dibuat. "
      "Periksa koneksi internet ESP32."
    );

    return;
  }

  String caption = buatRekapHarian();

  for (int i = 0; i < JUMLAH_CHAT; i++) {

    bool berhasil = kirimFotoTelegram(
      String(CHAT_IDS[i]),
      urlGrafik,
      caption
    );

    if (berhasil) {
      Serial.println("Rekap berhasil dikirim.");
    }

    else {
      Serial.println("Gagal mengirim rekap.");
    }

    delay(500);
  }

  struct tm waktu;

  if (getLocalTime(&waktu)) {

    hariTerakhirRekap = waktu.tm_yday;
    tahunTerakhirRekap = waktu.tm_year;
  }

  // Mengosongkan data untuk hari berikutnya
  for (int i = 0; i < 24; i++) {

    totalJarakPerJam[i] = 0;
    jumlahSampelPerJam[i] = 0;
  }

  totalAman = 0;
  totalPantau = 0;
  totalPenuh = 0;
  totalSensorError = 0;

  kejadianPenuh = 0;

  jarakMinimum = 9999;
  jarakMaksimum = 0;

  Serial.println("Rekap harian selesai.");
}

// ==========================================
// 20. MENANGANI PESAN TELEGRAM
// ==========================================
void tanganiPesanBaru(int jumlahPesan) {

  for (int i = 0; i < jumlahPesan; i++) {

    String chat_id =
      String(bot.messages[i].chat_id);

    if (!chatDiizinkan(chat_id)) {
      continue;
    }

    String teks = bot.messages[i].text;

    if (teks == "/start") {

      String pesan =
        "🏭 SMART INDUSTRIAL WASTE MONITORING\n\n";

      pesan += "✅ Sistem pemantauan aktif.\n\n";

      pesan += "📋 DAFTAR PERINTAH:\n";
      pesan += "🔹 /start - Menu bantuan\n";
      pesan += "🔹 /status - Kondisi terkini\n";
      pesan += "🔹 /rekap - Rekap sementara\n\n";

      pesan +=
        "📡 Rekap otomatis pukul 18.30 WIB.";

      bot.sendMessage(chat_id, pesan, "");
    }

    else if (teks == "/status") {

      String pesan =
        "🏭 SMART INDUSTRIAL WASTE MONITORING\n\n";

      if (tinggiLimbahSekarang < 0) {

        pesan += "⚠️ Sensor tidak terbaca.";
      }

      else {

        pesan += "📏 Jarak sensor: ";
        pesan += String(jarakSekarang, 2);
        pesan += " m";

        pesan += "\n📦 Tinggi limbah: ";
        pesan += String(tinggiLimbahSekarang, 2);
        pesan += " m";

        pesan += "\n📊 Status: ";
        pesan += tentukanStatus(tinggiLimbahSekarang);
      }

      bot.sendMessage(chat_id, pesan, "");
    }

    else if (teks == "/rekap") {

      bot.sendMessage(
        chat_id,
        buatRekapHarian(),
        ""
      );
    }
  }
}

// ==========================================
// 21. SETUP
// ==========================================
void setup() {

  Serial.begin(115200);

  pinMode(MERAH, OUTPUT);
  pinMode(KUNING, OUTPUT);
  pinMode(HIJAU, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  pinMode(TRIG, OUTPUT);
  pinMode(ECHO, INPUT);

  digitalWrite(TRIG, LOW);

  digitalWrite(MERAH, LOW);
  digitalWrite(KUNING, LOW);
  digitalWrite(HIJAU, LOW);
  digitalWrite(BUZZER, LOW);

  randomSeed(micros());

  // Menghubungkan Wi-Fi
  Serial.println("Menghubungkan ke Wi-Fi...");

  WiFi.begin(WIFI_SSID, WIFI_PASS);

  telegramClient.setInsecure();

  while (WiFi.status() != WL_CONNECTED) {

    delay(500);
    Serial.print(".");
  }

  Serial.println("\nWi-Fi terhubung!");

  // Mengatur zona waktu WIB
  configTime(
    7 * 3600,
    0,
    "pool.ntp.org",
    "time.google.com"
  );

  Serial.println("Sinkronisasi waktu...");

  struct tm waktu;

  if (getLocalTime(&waktu, 15000)) {

    Serial.println("Waktu WIB berhasil disinkronkan.");
  }

  else {

    Serial.println("Waktu belum tersinkronisasi.");
  }

  kirimKeSemua(
    "🏭 SMART INDUSTRIAL WASTE MONITORING\n\n"
    "✅ Sistem berhasil aktif!\n"
    "📡 Sensor siap melakukan pemantauan.\n\n"
    "📏 Tinggi tabung: 5 meter\n"
    "🕡 Rekap harian: 18.30 WIB"
  );
}

// ==========================================
// 22. LOOP UTAMA
// ==========================================
void loop() {

  // Membaca sensor setiap 1 detik
  if (millis() - waktuSensor >= INTERVAL_SENSOR) {

    waktuSensor = millis();

    jarakSekarang = ukurJarak();

    aturIndikator(jarakSekarang);

    if (tinggiLimbahSekarang >= 0) {

      Serial.print("Jarak sensor: ");
      Serial.print(jarakSekarang, 2);
      Serial.println(" m");

      Serial.print("Tinggi limbah: ");
      Serial.print(tinggiLimbahSekarang, 2);
      Serial.println(" m");
    }

    Serial.println("-------------------------");
  }

  // Menyimpan data setiap 1 menit
  if (
    millis() - waktuPencatatan >=
    INTERVAL_PENCATATAN
  ) {

    waktuPencatatan = millis();

    simpanDataHarian(jarakSekarang);
  }

  // Memeriksa pesan Telegram
  if (
    millis() - waktuTelegram >=
    INTERVAL_TELEGRAM
  ) {

    waktuTelegram = millis();

    int jumlahPesan =
      bot.getUpdates(bot.last_message_received + 1);

    while (jumlahPesan) {

      tanganiPesanBaru(jumlahPesan);

      jumlahPesan =
        bot.getUpdates(bot.last_message_received + 1);
    }
  }

  // Rekap otomatis pukul 18.30 WIB
  struct tm waktu;

  if (getLocalTime(&waktu)) {

    bool waktunyaRekap =
      waktu.tm_hour > 18 ||
      (
        waktu.tm_hour == 18 &&
        waktu.tm_min >= 30
      );

    bool belumRekapHariIni =
      hariTerakhirRekap != waktu.tm_yday ||
      tahunTerakhirRekap != waktu.tm_year;

    if (waktunyaRekap && belumRekapHariIni) {

      kirimRekapHarian();
    }
  }

  delay(50);
}
