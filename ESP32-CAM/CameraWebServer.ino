#include "esp_camera.h"
#include <WiFi.h>
#include <PubSubClient.h>

#define CAMERA_MODEL_AI_THINKER
#include "camera_pins.h"

// GPIO ESP32-CAM
#define LED_BUILTIN 4
#define RELAY_PIN 2
#define RFID_SIGNAL_PIN 14      // Nhận tín hiệu từ ESP32 RFID
#define RETURN_UNLOCK_PIN 13    // Báo ngược về ESP32 RFID

// ==========================
// WIFI & MQTT
// ==========================
const char* ssid = "TP-Link_E6F8";
const char* password = "81986460";
const char* TB_HOST = "thingsboard.cloud";
const uint16_t TB_PORT = 1883;
const char* accessToken = "sibyfNk5kxFdwZpvQZb0";

WiFiClient wifiClient;
PubSubClient client(wifiClient);


// Biến logic
boolean matchFace = false;     
boolean activeRelay = false;

unsigned long prevMillis = 0;
int interval = 3000;  // mở cửa 3 giây

void startCameraServer();

// HÀM GỬI LOG LÊN THINGSBOARD
void sendDoorLog(String method) {
  if (client.connected()) {
    // Tạo chuỗi JSON: {"event":"OPENED", "method":"FaceID..."}
    String payload = "{\"event\":\"OPENED\", \"method\":\"" + method + "\"}";
    
    // Gửi lên topic telemetry
    client.publish("v1/devices/me/telemetry", payload.c_str());
    Serial.println(">>> Đã gửi Log: " + payload);
  }
}


// HÀM MỞ CỬA CHUNG (SỬA LẠI)
void unlockDoor(String reason) {
  if (!activeRelay) {
    activeRelay = true;
    
    // Bật Relay và LED
    digitalWrite(RELAY_PIN, HIGH);
    digitalWrite(RETURN_UNLOCK_PIN, HIGH);
    digitalWrite(LED_BUILTIN, HIGH); 
    
    Serial.println("✔ MỞ CỬA! Lý do: " + reason);
    
    // Gửi log lên mạng ngay khi mở
    sendDoorLog(reason);

    prevMillis = millis(); // Lưu thời điểm mở
  }
}


// HÀM ĐÓNG CỬA
void closeDoor() {
  activeRelay = false;
  matchFace = false; // Reset trạng thái
  
  digitalWrite(RELAY_PIN, LOW);
  digitalWrite(RETURN_UNLOCK_PIN, LOW);
  digitalWrite(LED_BUILTIN, LOW); 
  
  Serial.println("✖ ĐÃ ĐÓNG CỬA (Hết thời gian)");
}


// CALLBACK: nhận RPC từ ThingsBoard
void callback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (int i = 0; i < length; i++) msg += (char)payload[i];

  Serial.println("RPC received: " + msg);

  // Nếu tìm thấy RPC method = "open_door"
  if (msg.indexOf("open_door") != -1) {
    unlockDoor("Remote MQTT");  // Mở cửa và ghi lý do là Remote
  }
}


// KẾT NỐI MQTT
void connectMQTT() {
  while (!client.connected()) {
    Serial.print("Connecting to ThingsBoard...");
    if (client.connect("ESP32CAM", accessToken, NULL)) {
      Serial.println("connected!");
      client.subscribe("v1/devices/me/rpc/request/+");
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" try again in 2s");
      delay(2000);
    }
  }
}


// SETUP
void setup() {
  Serial.begin(115200);
  Serial.setDebugOutput(true);

  // --- GPIO ---
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);

  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);

  pinMode(RFID_SIGNAL_PIN, INPUT);
  pinMode(RETURN_UNLOCK_PIN, OUTPUT);
  digitalWrite(RETURN_UNLOCK_PIN, LOW);

  // --- CAMERA CONFIG ---
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  if (psramFound()) {
    config.frame_size = FRAMESIZE_QVGA;
    config.jpeg_quality = 10;
    config.fb_count = 2;
  } else {
    config.frame_size = FRAMESIZE_QVGA;
    config.jpeg_quality = 12;
    config.fb_count = 1;
  }

  if (esp_camera_init(&config) != ESP_OK) {
    Serial.println("Camera init failed!");
    return;
  }


  // WIFI
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  Serial.println("\nConnecting to WiFi...");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected! IP: " + WiFi.localIP().toString());

  // ===========================
  // MQTT
  // ===========================
  client.setServer(TB_HOST, TB_PORT);
  client.setCallback(callback);

  // WebServer Face
  startCameraServer();
}


// LOOP
void loop() {
  // 1. Duy trì kết nối MQTT
  if (!client.connected()) {
    connectMQTT();
  }
  client.loop();

  // 2. Auto close door (ưu tiên cao nhất)
  if (activeRelay && (millis() - prevMillis > interval)) {
    closeDoor();
  }

  // 3. Kiểm tra tín hiệu RFID
  // Nếu chân RFID LOW -> Thoát luôn, không xét Face
  if (digitalRead(RFID_SIGNAL_PIN) == LOW) {
    return;
  }

  // 4. Nếu có RFID (đã qua bước 3) VÀ có Face đúng VÀ cửa chưa mở
  if (matchFace && !activeRelay) {
    unlockDoor("FaceID + RFID"); // Gọi hàm mở cửa chung
    matchFace = false;           // Reset ngay để tránh mở lại liên tục
  }
}