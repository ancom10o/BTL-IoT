#include <WiFi.h>
#include <WiFiUdp.h>
#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <ArduinoJson.h>

// ====== Wi-Fi ======
const char* WIFI_SSID = "POCO X3 PRO";
const char* WIFI_PASS = "ha160904@";

// ====== IP & Port Controller ======
const char* CTRL_IP = "10.92.35.88";   // <-- Địa chỉ IP của ESP32 Controller
const int   UDP_PORT = 18830;          // Cổng UDP đích

// ====== Cảm biến ======
#define DHTPIN   4          // DHT11 nối chân GPIO4
#define DHTTYPE  DHT11
#define SOIL_PIN 34         // Cảm biến đất nối chân GPIO34

DHT dht(DHTPIN, DHTTYPE);
WiFiUDP udp;
uint32_t lastSend = 0;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n[SENSOR] Đang kết nối Wi-Fi...");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.print("\n Wi-Fi đã kết nối! IP: ");
  Serial.println(WiFi.localIP());

  dht.begin();
  pinMode(SOIL_PIN, INPUT);
  Serial.println("[SENSOR] Bắt đầu đọc dữ liệu cảm biến...");
}

void loop() {
  // Gửi dữ liệu mỗi 10 giây
  if (millis() - lastSend < 10000) return;
  lastSend = millis();

  // Đọc cảm biến DHT11
  float h = dht.readHumidity();
  float t = dht.readTemperature();


  // Làm tròn 1 chữ số sau dấu phẩy
  h = roundf(h * 10) / 10;
  t = roundf(t * 10) / 10;

  // Đọc cảm biến đất
  int soil = analogRead(SOIL_PIN);

  // Tạo JSON
  StaticJsonDocument<200> doc;
  doc["temp"] = t;
  doc["hum"]  = h;
  doc["soil"] = soil;

  // Gửi UDP
  char payload[128];
  size_t n = serializeJson(doc, payload);

  udp.beginPacket(CTRL_IP, UDP_PORT);
  udp.write((uint8_t*)payload, n);
  udp.endPacket();

  Serial.print("[SENSOR] Đã gửi: ");
  Serial.println(payload);
}
