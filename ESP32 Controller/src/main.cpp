#define BLYNK_TEMPLATE_ID "TMPL6GW3K7ADC"
#define BLYNK_TEMPLATE_NAME "ESP32  BLYNK"
#define BLYNK_AUTH_TOKEN "mlA1s_RmPSFOoddfJpYcFEQwPQvZTxqo"

#include <WiFi.h>
#include <WiFiUdp.h>
#include <ArduinoJson.h>
#include <Adafruit_NeoPixel.h>
#include <BlynkSimpleEsp32.h>

// ===== Wi-Fi =====
const char* WIFI_SSID = "POCO X3 PRO";
const char* WIFI_PASS = "ha160904@";

// ===== Blynk =====
BlynkTimer blynkTimer;

// ===== UDP =====
#define UDP_PORT 18830
WiFiUDP udp;

// ===== Phần cứng =====
#define PUMP_PIN   18
#define LED_PIN    17
#define LED_COUNT  24

// module kích mức HIGH
const bool PUMP_ACTIVE_LOW = false;
inline int pumpOnLevel()  { return PUMP_ACTIVE_LOW ? LOW  : HIGH; }
inline int pumpOffLevel() { return PUMP_ACTIVE_LOW ? HIGH : LOW;  }

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

// ===== Ngưỡng & thời gian =====
const int SOIL_WET_OFF   = 1500;
const int SOIL_MOIST_LOW = 2000;
const int SOIL_MID       = 2500;
const int SOIL_DRY       = 3000;

const uint32_t PUMP_RUN_MIN1 = 10UL * 1000UL; // 10s
const uint32_t PUMP_RUN_MIN3 = 20UL * 1000UL; // 20s
const uint32_t PUMP_RUN_MIN4 = 25UL * 1000UL; // 25s
const uint32_t PUMP_RUN_MIN5 = 30UL * 1000UL; // 30s
const uint32_t SOAK_TIME_MS  = 10UL * 60UL * 1000UL; // nghỉ 10 phút

// ===== Trạng thái =====
enum Mode { MODE_AUTO = 0, MODE_MANUAL = 1 };
Mode modeCur = MODE_AUTO;

int   soilLatest = -1;
float humLatest  = NAN;
float tempLatest = NAN;

bool pumpState = false;
uint32_t pumpRunUntil  = 0;
uint32_t cooldownUntil = 0;

// ===== Tiện ích =====
void pumpOn()  {
  digitalWrite(PUMP_PIN, pumpOnLevel());
  pumpState = true;
  Blynk.virtualWrite(V4, 1); // LED trạng thái bơm
  Serial.printf("[CTRL] Pump ON (GPIO18=%d)\n", pumpOnLevel());
}
void pumpOff() {
  digitalWrite(PUMP_PIN, pumpOffLevel());
  pumpState = false;
  Blynk.virtualWrite(V4, 0);
  Serial.printf("[CTRL] Pump OFF (GPIO18=%d)\n", pumpOffLevel());
}

void ledsFill(uint8_t r, uint8_t g, uint8_t b){
  for (int i=0; i<LED_COUNT; i++) strip.setPixelColor(i, r, g, b);
  strip.show();
}
void showSoilColor(int soil){
  if (soil <= SOIL_WET_OFF)            ledsFill(0,120,0);   // xanh
  else if (soil <= SOIL_MID)           ledsFill(120,80,0);  // vàng
  else                                 ledsFill(120,0,0);   // đỏ
}

uint32_t decidePumpDurationMs(int soil, float rh, float tC){
  if (soil <= SOIL_WET_OFF) return 0;
  if (soil > SOIL_DRY)  return PUMP_RUN_MIN5;
  if (soil > SOIL_MID)  return PUMP_RUN_MIN4;
  if (soil > SOIL_MOIST_LOW){
    if (rh < 60 || tC > 33) return PUMP_RUN_MIN3;
    if (rh >= 80 && tC < 30) return 0;
    return 0;
  }
  if (rh < 60 || tC > 33) return PUMP_RUN_MIN1;
  return 0;
}

// ===== Cập nhật UI cho công tắc Pump (V11) =====
void updatePumpSwitchUi() {
  bool disable = (modeCur == MODE_AUTO);
  // Vô hiệu hóa switch khi AUTO (nếu widget hỗ trợ)
  Blynk.setProperty(V11, "isDisabled", disable);
  // Đổi màu gợi ý (tùy, không bắt buộc)
  Blynk.setProperty(V11, "color", disable ? "#9E9E9E" : "#00C853");
  // Đồng bộ hiển thị ON/OFF theo trạng thái thực
  Blynk.virtualWrite(V11, pumpState ? 1 : 0);
}

// ===== Gửi dữ liệu lên Blynk định kỳ =====
void sendToBlynk(){
  if (soilLatest >= 0) {
    Blynk.virtualWrite(V1, soilLatest); // gốc ADC ( analyst to digital converter )
    int soilPercent = map(soilLatest, 3600, 1400, 0, 100); // map sang %
    soilPercent = constrain(soilPercent, 0, 100);
    Blynk.virtualWrite(V6, soilPercent); // gửi dạng %
  }
  if (!isnan(tempLatest)) Blynk.virtualWrite(V2, tempLatest);
  if (!isnan(humLatest))  Blynk.virtualWrite(V3, humLatest);
}

// ===== Đồng bộ khi vừa kết nối Blynk =====
BLYNK_CONNECTED() {
  Blynk.syncVirtual(V10, V11); // lấy trạng thái 2 công tắc
  updatePumpSwitchUi();        // áp lại disable & trạng thái pump
  sendToBlynk();
}

// ===== Điều khiển từ Blynk =====
// V10 = 0: AUTO, 1: MANUAL
BLYNK_WRITE(V10) {
  int sw = param.asInt();
  if (sw == 0) {
    modeCur = MODE_AUTO;
    pumpOff(); // an toàn khi vào auto
    Serial.println("[CTRL] Mode: AUTO");
  } else {
    modeCur = MODE_MANUAL;
    Serial.println("[CTRL] Mode: MANUAL");
  }
  updatePumpSwitchUi();
  sendToBlynk();
}

// V11 = bật/tắt bơm (chỉ hiệu lực khi MANUAL)
BLYNK_WRITE(V11){
  int sw = param.asInt();
  if (modeCur == MODE_MANUAL){
    if (sw) pumpOn(); else pumpOff();
  } else {
    // AUTO: không cho điều khiển -> trả lại trạng thái thực
    Blynk.virtualWrite(V11, pumpState ? 1 : 0);
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n[CTRL] Booting...");

  pinMode(PUMP_PIN, OUTPUT);
  digitalWrite(PUMP_PIN, pumpOffLevel());

  strip.begin(); strip.setBrightness(80); strip.clear(); strip.show();

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("[CTRL] Wi-Fi");
  while (WiFi.status() != WL_CONNECTED){ delay(500); Serial.print("."); }
  Serial.print("\nWi-Fi OK: "); Serial.println(WiFi.localIP());

  // Blynk
  Blynk.begin(BLYNK_AUTH_TOKEN, WIFI_SSID, WIFI_PASS); // TCP tới blynk.cloud:80
  blynkTimer.setInterval(5000, sendToBlynk);           // gửi mỗi 5s

  // UDP
  udp.begin(UDP_PORT);
  Serial.printf("[CTRL] Listening UDP %d...\n", UDP_PORT);
}

void loop() {
  Blynk.run();
  blynkTimer.run();

  const uint32_t now = millis();

  // Nhận dữ liệu từ Sensor qua UDP (JSON: {"soil":..., "hum":..., "temp":...})
  int packetSize = udp.parsePacket();
  if (packetSize) {
    char buf[256];
    int len = udp.read(buf, sizeof(buf)-1);
    if (len<0) len=0;
    buf[len]=0;

    StaticJsonDocument<200> doc;
    if (!deserializeJson(doc, buf)) {
      soilLatest = doc["soil"] | soilLatest;
      humLatest  = doc["hum"]  | humLatest;
      tempLatest = doc["temp"] | tempLatest;

      Serial.printf("[CTRL] RX soil=%d hum=%.1f temp=%.1f\n", soilLatest, humLatest, tempLatest);
      if (soilLatest >= 0) showSoilColor(soilLatest);

      // AUTO: quyết định chạy khi không cooldown & bơm đang tắt
      if (modeCur==MODE_AUTO && soilLatest>=0 && !pumpState && now>=cooldownUntil) {
        uint32_t runMs = decidePumpDurationMs(soilLatest, humLatest, tempLatest);
        Serial.printf("[CTRL] Decide -> runMs=%lus\n", (unsigned long)(runMs/1000));
        if (runMs>0) { pumpOn(); pumpRunUntil = now + runMs; }
      }
    }
  }

  // Hết thời gian chạy -> tắt & vào SOAK
  if (pumpState && pumpRunUntil && now >= pumpRunUntil) {
    pumpOff();
    pumpRunUntil = 0;
    cooldownUntil = now + SOAK_TIME_MS;
    Serial.printf("[CTRL] Enter SOAK %lus\n", (unsigned long)(SOAK_TIME_MS/1000));
  }

  // Log ngắn
  static uint32_t tmr=0;
  if (now - tmr > 5000){
    tmr=now;
    Serial.printf("[CTRL] pump=%s | cooldown %lus | mode=%s\n",
      pumpState?"ON":"OFF",
      (now<cooldownUntil)?(unsigned long)((cooldownUntil-now)/1000):0UL,
      (modeCur==MODE_AUTO)?"AUTO":"MANUAL");
  }
}
