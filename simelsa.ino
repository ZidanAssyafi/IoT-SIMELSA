// =====================================================================
// PROYEK: PORTAL IRIGASI OTOMATIS (SIMELSA) + BLYNK MANUAL OVERRIDE
// SENSOR : CAPACITIVE SOIL MOISTURE (RESPONSIVE EMA) & ULTRASONIC
// OUTPUT : MOTOR SERVO (100° TERTUTUP - 0° TERBUKA) & LED INDIKATOR
// =====================================================================

/* --- KONFIGURASI TEMPLATE BLYNK IoT --- */
#define BLYNK_TEMPLATE_ID "TMPL6VRuNLmPH"
#define BLYNK_TEMPLATE_NAME "SIMELSA"
#define BLYNK_AUTH_TOKEN "UcNxvaIXHb5wNKiyVJJHBJV0sqHnFFLw"

#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>

// --- KREDENSIAL WIFI ---
char ssid[] = "someone";
char pass[] = "simelsa1";

BlynkTimer timer;

// --- KONFIGURASI PIN ESP32 ---
const int soilPin     = 32;  // Sensor Kelembapan Tanah -> Pin D32
const int trigPin     = 5;   // Ultrasonik Trig -> Pin D5
const int echoPin     = 18;  // Ultrasonik Echo -> Pin D18
const int servoPin    = 13;  // Kabel ORANYE Servo -> Pin D13
const int ledMerah    = 26;  // LED MERAH -> Menyala saat Sawah Kering / Portal Terbuka
const int ledHijau    = 25;  // LED HIJAU -> Menyala saat Sawah Basah / Portal Tertutup

// --- SETTING PWM SERVO ---
const int freq       = 50;        
const int resolution = 10;        

// --- NILAI KALIBRASI SENSOR TANAH ---
// Nilai 3300 -> Udara terbuka / tanah kering kerontang (0%)
const int nilaiKering = 3300;     
// Nilai 1600 -> Air murni / lumpur sawah sangat basah (100%)
const int nilaiBasah  = 1600;     

// --- VARIABEL GLOBAL ---
int soilAnalog        = 0;
float kelembapanPersen = 0.0; 
float kelembapanEMA    = -1.0; // Memori filter smoothing
long durasiSuara      = 0;
int jarakObjek        = 0;
int sudutSekarang     = 100;   // Posisi awal 100° (Portal Tertutup)

// Variabel untuk mode Manual & Keterangan Status
bool modeManualAktif = false; 
bool perintahBuka    = false; 
String kondisiTanah  = "";

// --- FUNGSI MENERIMA PERINTAH DARI SWITCH BLYNK (Virtual Pin V4) ---
BLYNK_WRITE(V4) {
  int nilaiSwitch = param.asInt();
  if (nilaiSwitch == 1) {
    modeManualAktif = true;  
    Serial.println("\n[!] MODE MANUAL BLYNK AKTIF -> Memaksa Portal Terbuka!");
  } else {
    modeManualAktif = false; 
    Serial.println("\n[!] MODE MANUAL MATI -> Kembali ke Mode Otomatis Sensor!");
  }
}

// --- FUNGSI PEMBANTU: MENGGERAKKAN SERVO ---
void gerakServo(int sudut) {
  // Diturunkan ke 20 (dari 26) agar servo benar-benar mentok tepat di sudut 0° absolut
  int duty = map(sudut, 0, 180, 20, 128);
  ledcWrite(servoPin, duty);
}

// --- FUNGSI PEMBANTU: BACA KELEMBAPAN (SENSITIF & HALUS) ---
float bacaKelembapanSensitif() {
  long totalAnalog = 0;
  const int jumlahSampel = 10; // 10 sampel cepat agar respons lebih sensitif
  
  // 1. Oversampling cepat untuk membuang noise listrik
  for (int i = 0; i < jumlahSampel; i++) {
    totalAnalog += analogRead(soilPin);
    delay(2);
  }
  soilAnalog = totalAnalog / jumlahSampel;
  
  // 2. Mapping ke persentase desimal
  float persentaseMentah = (float)(soilAnalog - nilaiKering) / (nilaiBasah - nilaiKering) * 100.0;
  
  if (persentaseMentah < 0.0)   persentaseMentah = 0.0;
  if (persentaseMentah > 100.0) persentaseMentah = 100.0;

  // 3. Exponential Moving Average (EMA) - Sensitivitas Ditingkatkan
  // Alpha 0.35 (35% data baru) membuat persentase jauh lebih cepat merespons perubahan air
  float alpha = 0.35; 
  
  if (kelembapanEMA < 0.0) {
    kelembapanEMA = persentaseMentah; 
  } else {
    kelembapanEMA = (alpha * persentaseMentah) + ((1.0 - alpha) * kelembapanEMA);
  }

  // 4. Penentuan Keterangan Kondisi Tanah berdasarkan persentase
  if (kelembapanEMA < 30.0) {
    kondisiTanah = "SANGAT KERING (Tanah Retak / Butuh Air)";
  } else if (kelembapanEMA <= 70.0) {
    kondisiTanah = "LEMBAP NORMAL (Mulai Kering / Transisi)";
  } else {
    kondisiTanah = "SANGAT BASAH (Sawah Tergenang / Cukup Air)";
  }
  
  return kelembapanEMA;
}

void setup() {
  pinMode(trigPin, OUTPUT);
  pinMode(echoPin, INPUT);  
  pinMode(ledMerah, OUTPUT);
  pinMode(ledHijau, OUTPUT);
  
  ledcAttach(servoPin, freq, resolution);
  
  // Inisialisasi: PORTAL TERTUTUP (100 Derajat) & Lampu Hijau Nyala
  gerakServo(100);
  sudutSekarang = 100;
  digitalWrite(ledMerah, LOW);   
  digitalWrite(ledHijau, HIGH); 
  
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n=================================================");
  Serial.println("   SISTEM IRIGASI OTOMATIS SIMELSA AKTIF         ");
  Serial.println("=================================================");
  
  Serial.println("Menghubungkan ke WiFi dan Server Blynk...");
  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  Serial.println("Berhasil Terhubung ke Blynk!");
  
  timer.setInterval(1000L, jalankanSistem);
}

// --- FUNGSI UTAMA LOGIKA SISTEM ---
void jalankanSistem() {
  // 1. BACA SENSOR KELEMBAPAN TANAH
  kelembapanPersen = bacaKelembapanSensitif();

  // 2. BACA SENSOR ULTRASONIK
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);
  
  durasiSuara = pulseIn(echoPin, HIGH, 30000); 
  
  if (durasiSuara == 0) {
    jarakObjek = 0; 
  } else {
    jarakObjek = durasiSuara * 0.034 / 2;
  }

  // 3. LOGIKA IRIGASI (KEDUA SYARAT HARUS TERPENUHI)
  // Batas 70% sebagai indikator utama irigasi
  bool syaratBuka  = (jarakObjek >= 3) && (kelembapanPersen < 70.0);
  bool syaratTutup = (jarakObjek < 3)  && (kelembapanPersen > 70.0);
  
  String statusPortal = "";

  if (modeManualAktif) {
    perintahBuka = true;
    statusPortal = "TERBUKA (Mode Manual BLYNK Aktif)";
  } else {
    if (syaratBuka) {
      perintahBuka = true;
      statusPortal = "TERBUKA (Sawah Kering: Jarak >= 3cm & Lembap < 70%)";
    } else if (syaratTutup) {
      perintahBuka = false;
      statusPortal = "TERTUTUP (Sawah Basah: Jarak < 3cm & Lembap > 70%)";
    } else {
      // Retensi Status (Mencegah katup berkedip saat masa transisi air)
      if (perintahBuka) {
        statusPortal = "TERBUKA (Proses Irigasi: Menunggu Sawah Basah Penuh)";
      } else {
        statusPortal = "TERTUTUP (Menunggu Syarat Irigasi Terpenuhi)";
      }
    }
  }

  // 4. EKSEKUSI PERGERAKAN SERVO (100° = Tutup, 0° = Buka)
  if (perintahBuka) {
    // Kondisi Terbuka -> Sawah Diisi Air (Servo buka searah jarum jam sampai habis / 0°)
    digitalWrite(ledMerah, HIGH);  
    digitalWrite(ledHijau, LOW);   
    Blynk.virtualWrite(V5, 255);   
    Blynk.virtualWrite(V6, 0);     
    
    if (sudutSekarang > 0) {
      while (sudutSekarang > 0) {
        sudutSekarang--;
        gerakServo(sudutSekarang);
        delay(5); 
      }
    }
  } else {
    // Kondisi Tertutup -> Sawah Sudah Basah/Aman (Servo tutup berlawanan arah jarum jam ke 100°)
    digitalWrite(ledMerah, LOW);   
    digitalWrite(ledHijau, HIGH);  
    Blynk.virtualWrite(V5, 0);     
    Blynk.virtualWrite(V6, 255);   
    
    if (sudutSekarang < 100) {
      while (sudutSekarang < 100) {
        sudutSekarang++;
        gerakServo(sudutSekarang);
        delay(15); 
      }
    }
  }

  // 5. KIRIM DATA KE SERIAL & BLYNK
  cetakMonitoring(statusPortal);
}

void loop() {
  Blynk.run();
  timer.run();
}

// --- FUNGSI CETAK KE TERMINAL & KIRIM DATA BLYNK ---
void cetakMonitoring(String statusPortal) {
  Serial.println("----------- DATA MONITORING SISTEM -----------");
  Serial.print(" > Kelembapan Tanah : "); Serial.print(kelembapanPersen, 2); Serial.println("%");
  Serial.print(" > Nilai Analog Raw : "); Serial.print(soilAnalog);           Serial.print(" -> "); Serial.println(kondisiTanah);
  Serial.print(" > Jarak Level Air  : "); Serial.print(jarakObjek);           Serial.println(" cm");
  Serial.print(" > Posisi Katup     : "); Serial.print(sudutSekarang);          Serial.println("°");
  Serial.print(" > STATUS PORTAL    : "); Serial.println(statusPortal);
  Serial.println("----------------------------------------------\n");

  // Pengiriman Datastream ke Dashboard Web Blynk
  Blynk.virtualWrite(V0, kelembapanPersen);
  Blynk.virtualWrite(V1, jarakObjek);
  Blynk.virtualWrite(V2, sudutSekarang);
  Blynk.virtualWrite(V3, statusPortal);
}