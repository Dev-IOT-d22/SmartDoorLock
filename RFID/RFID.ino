#include <SPI.h>
#include <MFRC522.h>
#include <LiquidCrystal.h>

// -----------------------------------------------------------------
// --- CẤU HÌNH CHÂN ---
// -----------------------------------------------------------------

// RFID RC522
#define RST_PIN   2
#define SS_PIN    5

// Tín hiệu gửi sang ESP32-CAM
#define FACE_ENABLE_PIN 25     // GPIO25 gửi tín hiệu sang ESP32-CAM (GPIO14)

// Nhận trạng thái mở khóa từ ESP32-CAM
#define CAM_UNLOCK_PIN 26      // ESP32-CAM đưa HIGH ở GPIO15

// LCD 1602 (không I2C)
#define LCD_RS 21
#define LCD_E 22
#define LCD_D4 15
#define LCD_D5 4
#define LCD_D6 13
#define LCD_D7 27

// Khởi tạo
LiquidCrystal lcd(LCD_RS, LCD_E, LCD_D4, LCD_D5, LCD_D6, LCD_D7);
MFRC522 mfrc522(SS_PIN, RST_PIN);

// UID hợp lệ
String authorizedUID = "8F 58 1F 1F";

String lastMessage = "";

// -----------------------------------------------------------------
// --- LCD Update ---
// -----------------------------------------------------------------
void updateLCD(String message) {
  if (message == lastMessage) return;
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(message);
  lastMessage = message;
}

// -----------------------------------------------------------------
// --- SETUP ---
// -----------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  
  SPI.begin();
  mfrc522.PCD_Init();

  pinMode(FACE_ENABLE_PIN, OUTPUT);
  digitalWrite(FACE_ENABLE_PIN, LOW);

  pinMode(CAM_UNLOCK_PIN, INPUT);
  digitalWrite(CAM_UNLOCK_PIN, LOW);

  lcd.begin(16, 2);
  updateLCD("HAY QUET THE");

  Serial.println("RFID Ready...");
}

// -----------------------------------------------------------------
// --- LOOP ---
// -----------------------------------------------------------------
void loop() {

  // Nếu ESP32-CAM báo cửa đang mở
  /*if (digitalRead(CAM_UNLOCK_PIN) == HIGH) {
    updateLCD("DANG MO CUA");
  }
*/
  // Chờ thẻ mới
  if (!mfrc522.PICC_IsNewCardPresent()) return;
  if (!mfrc522.PICC_ReadCardSerial()) return;

  // Lấy UID
  String scannedUID = "";
  for (byte i = 0; i < mfrc522.uid.size; i++) {
    scannedUID.concat(String(mfrc522.uid.uidByte[i] < 0x10 ? " 0" : " "));
    scannedUID.concat(String(mfrc522.uid.uidByte[i], HEX));
  }
  scannedUID.trim();
  scannedUID.toUpperCase();

  Serial.print("UID: ");
  Serial.println(scannedUID);

  // So sánh UID
  if (scannedUID == authorizedUID) {

    // In ra LCD
    updateLCD("THE HOP LE");
    Serial.println("THE HOP LE");

    // Chờ 1 giây
    delay(1000);

    // Thông báo sang ESP32-CAM: chuẩn bị quét mặt
    updateLCD("QUET KHUON MAT");

    digitalWrite(FACE_ENABLE_PIN, HIGH);
    delay(3000);   // Tạo xung 500ms
    digitalWrite(FACE_ENABLE_PIN, LOW);

    // Chờ tín hiệu mở cửa từ ESP32-CAM
    updateLCD("Dang quet mat");

    unsigned long timeout = millis();
    bool opened = false;

    while (millis() - timeout < 5000) {   // timeout 8 giây
      if (digitalRead(CAM_UNLOCK_PIN) == HIGH) {
        updateLCD("CUA DA MO!");
        Serial.println("ESP32-CAM da mo cua");
        opened = true;
        break;
      }
    }

    if (!opened) {
      updateLCD("KHUON MAT SAI");
      Serial.println("Khong nhan dien duoc");
    }

    delay(2000);
    updateLCD("HAY QUET THE");

  } else {

    updateLCD("THE KHONG HOP LE");
    Serial.println("THE KHONG HOP LE");
    delay(1500);
    updateLCD("HAY QUET THE");

  }

  // Reset RFID
  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();
}
