// Blynk Config — phải đặt TRƯỚC khi include BlynkSimpleEsp32.h
#define BLYNK_TEMPLATE_ID "TMPL6cwZsyFt_"
#define BLYNK_TEMPLATE_NAME "smart home"
#define BLYNK_PRINT Serial
#define BLYNK_AUTH_TOKEN "mBBOPhVdHkZF8d29GG7Nf8u5xyFj28OU"

#include <Arduino.h>
#include <BlynkSimpleEsp32.h>
#include <ESP32Servo.h>
#include <Keypad_I2C.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>
#include <dhtESP32-rmt.h>

// --- WiFi & Blynk Config ---
char WIFI_SSID[] = "BKTech_2.4G";
char WIFI_PASS[] = "bktech1017";
char BLYNK_AUTH[] = BLYNK_AUTH_TOKEN;

// --- Virtual Pins (Blynk) ---
#define VPIN_TEMP V8
#define VPIN_HUM V9
#define VPIN_GAS V10
#define VPIN_SOIL V11
#define VPIN_PUMP V12
#define VPIN_LDR V13
#define VPIN_DAYLIGHT V14

// --- Cấu hình hệ thống ---
#define SERIAL_BAUD 115200
#define RX2_PIN 16
#define TX2_PIN 17

// Shift Register 74HC595
#define DS_PIN 15
#define STCP_PIN 2
#define SHCP_PIN 4

// Stepper Motor (4 motors)
const int STEP_PINS[] = {23, 21, 18, 5};
const int DIR_BITS[] = {7, 6, 5, 4};
const int NUM_MOTORS = 4;

// LED
#define LED_PIN_27 27
#define LED_PIN_14 14
#define LED_PIN_12 12

// Cảm biến
#define DHT_PIN 32
#define GAS_PIN 39
#define SOIL_PIN 35
#define LDR_PIN 36
#define IR_PIN 34
#define DHT_TYPE 0 // 0 = DHT11, 1 = DHT22

// Thiết bị đầu ra
#define PUMP_PIN 13

// Servo
#define SERVO_PIN_1 25
#define SERVO_PIN_2 33

// I2C
#define SDA_PIN 19
#define SCL_PIN 22
#define LCD_ADDR 0x27
#define KEYPAD_ADDR 0x20

// Ngưỡng & Thời gian
#define DRY_THRESHOLD 3700
#define LIGHT_THRESHOLD 1500
#define LIGHT_HYSTERESIS 300
#define IR_ON_DURATION 3000
#define DOOR_DEBOUNCE_MS 800
#define PASSWORD "1234"

// Buzzer & Gas
#define BUZZER_PIN 26
#define GAS_THRESHOLD 4000
#define BUZZER_DURATION 2000

// Đối tượng toàn cục
Servo myServo1;
Servo myServo2;
volatile bool passwordModeActive =
    false; // Đổi tên từ password để tránh nhầm lẫn

// --- StepperP: Non-blocking position control ---
class StepperP {
private:
  int stepPin = -1;
  unsigned long lastStepTime = 0;
  unsigned long stepBaseTime = 1000;
  long currentPos = 0;
  long targetPos = 0;
  bool running = false;
  bool stepState = false;

public:
  void attach(int pin, unsigned long us = 1000) {
    stepPin = pin;
    stepBaseTime = us;
    pinMode(stepPin, OUTPUT);
  }

  void setSpeed(unsigned long us) { stepBaseTime = us; }

  void moveTo(long target) {
    targetPos = target;
    running = (targetPos != currentPos);
  }

  void update() {
    if (!running || stepPin < 0)
      return;
    if (micros() - lastStepTime >= stepBaseTime) {
      lastStepTime = micros();
      stepState = !stepState;
      digitalWrite(stepPin, stepState);
      if (!stepState) {
        if (targetPos > currentPos)
          currentPos++;
        else if (targetPos < currentPos)
          currentPos--;
        if (targetPos == currentPos)
          running = false;
      }
    }
  }

  long getPos() { return currentPos; }
  bool isRunning() { return running; }
};

// --- MotorControl: 4 StepperP + Shift Register ---
class MotorControl {
private:
  uint8_t shiftState = 0;
  StepperP drivers[NUM_MOTORS];
  SemaphoreHandle_t mutex;

  void writeShiftRegister(uint8_t data) {
    if (xSemaphoreTake(mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      digitalWrite(STCP_PIN, LOW);
      delayMicroseconds(5);
      shiftOut(DS_PIN, SHCP_PIN, MSBFIRST, data);
      delayMicroseconds(5);
      digitalWrite(STCP_PIN, HIGH);
      delayMicroseconds(5);
      shiftState = data;
      xSemaphoreGive(mutex);
    }
  }

public:
  void init() {
    mutex = xSemaphoreCreateMutex();
    pinMode(DS_PIN, OUTPUT);
    pinMode(STCP_PIN, OUTPUT);
    pinMode(SHCP_PIN, OUTPUT);
    for (int i = 0; i < NUM_MOTORS; i++)
      drivers[i].attach(STEP_PINS[i], 1000);
    writeShiftRegister(0);
  }

  void tick() {
    for (int i = 0; i < NUM_MOTORS; i++)
      drivers[i].update();
  }

  void moveTo(int idx, long target, unsigned int us = 1000) {
    if (idx < 0 || idx >= NUM_MOTORS)
      return;
    if (target == drivers[idx].getPos())
      return;
    bool fwd = (target > drivers[idx].getPos());
    if (fwd)
      bitSet(shiftState, DIR_BITS[idx]);
    else
      bitClear(shiftState, DIR_BITS[idx]);
    writeShiftRegister(shiftState);
    drivers[idx].setSpeed(us);
    drivers[idx].moveTo(target);
  }

  void stop(int idx) {
    if (idx < 0 || idx >= NUM_MOTORS)
      return;
    drivers[idx].moveTo(drivers[idx].getPos());
  }

  void setFan(int fanIdx, bool on) {
    if (fanIdx < 0 || fanIdx >= 4)
      return;
    if (on)
      bitSet(shiftState, fanIdx);
    else
      bitClear(shiftState, fanIdx);
    writeShiftRegister(shiftState);
  }

  bool isRunning(int idx) {
    if (idx < 0 || idx >= NUM_MOTORS)
      return false;
    return drivers[idx].isRunning();
  }

  long getPos(int idx) {
    if (idx < 0 || idx >= NUM_MOTORS)
      return 0;
    return drivers[idx].getPos();
  }
};

// Forward declaration
MotorControl motor;

// --- SensorControl: DHT11, Gas, Soil, LDR, Pump, LCD, Blynk ---
class SensorControl {
private:
  LiquidCrystal_I2C lcd;
  unsigned long lastReadTime = 0;
  const unsigned long READ_INTERVAL = 1000;

  float temperature = 0;
  float humidity = 0;
  int gasValue = 0;
  int soilMoisture = 0;
  int ldrValue = 0;
  int currentPumpDuty = 0;
  unsigned long lastRampTime = 0;
  bool pumpOn = false;
  bool isDaylight = false;
  bool startupReady =
      false; // Guard: chặn pump PWM cho đến khi đọc sensor lần đầu

  // Buzzer
  bool buzzerOn = false;
  unsigned long buzzerStartTime = 0;

  void readFastSensors() {
    gasValue = analogRead(GAS_PIN);
    soilMoisture = analogRead(SOIL_PIN);
    ldrValue = analogRead(LDR_PIN);
  }

  void readSlowSensors() {
    // read_dht dùng RMT hardware, không blocking (~25ms)
    uint8_t result = read_dht(temperature, humidity, DHT_PIN, DHT_TYPE);
    if (result != DHT_OK) {
      Serial.printf("[DHT] Lỗi: %d\n", result);
    }
  }

  void controlPump() {
    if (soilMoisture > DRY_THRESHOLD) {
      pumpOn = true;
    } else {
      pumpOn = false;
    }
  }

  void runPumpSoftwarePWM() {
    // Chưa có dữ liệu sensor thực → không kích hoạt, tránh xung nhiễu lúc boot
    if (!startupReady)
      return;

    static int lastDuty = -1;
    int currentDuty = pumpOn ? 0 : 25; // Giữ nguyên logic inverted của user

    if (currentDuty != lastDuty) {
      analogWrite(PUMP_PIN, currentDuty);
      lastDuty = currentDuty;
      Serial.printf("[Pump] State change -> PWM: %d\n", currentDuty);
    }
  }

  void controlBuzzer(unsigned long now) {
    if (gasValue > GAS_THRESHOLD) {
      if (!buzzerOn) {
        buzzerOn = true;
        buzzerStartTime = now;
        digitalWrite(BUZZER_PIN, HIGH);
        Serial.printf("[Buzzer] Gas cao (%d) -> Keu 2s\n", gasValue);
      }
    }
    // Tắt buzzer sau BUZZER_DURATION
    if (buzzerOn && (now - buzzerStartTime >= BUZZER_DURATION)) {
      buzzerOn = false;
      digitalWrite(BUZZER_PIN, LOW);
      Serial.println("[Buzzer] Het 2s -> Tat");
    }
  }

  void controlBlinds() {
    if (ldrValue < LIGHT_THRESHOLD && !isDaylight) {
      isDaylight = true;
      // for (int i = 0; i < 3; i++)
      motor.moveTo(0, 3500, 100);
      motor.moveTo(1, 1970, 100);
      motor.moveTo(2, -1000, 100);

      Serial.println("[Blinds] Sáng → Mở rèm");
    } else if (ldrValue > (LIGHT_THRESHOLD + LIGHT_HYSTERESIS) && isDaylight) {
      isDaylight = false;
      // for (int i = 0; i < 3; i++)
      /*
      rèm trái sáng: 3500  tối: 0
      rèm phải sáng: 1970 tối: 0
      dàn phơi sáng: -1000 tối: 0
       */
      motor.moveTo(0, 0, 100);
      motor.moveTo(1, 0, 100);
      motor.moveTo(2, 0, 100);
      Serial.println("[Blinds] Tối → Đóng rèm");
    }
  }

  void updateLCD() {
    lcd.setCursor(0, 0);
    lcd.printf("T:%.1fC H:%.1f%%  ", temperature, humidity);
    lcd.setCursor(0, 1);
    lcd.printf("G:%d S:%d %s", gasValue, soilMoisture,
               pumpOn ? "P:ON" : "P:OFF");
  }

  void updateBlynk(int stage) {
    if (WiFi.status() != WL_CONNECTED)
      return;

    switch (stage) {
    case 5:
      Blynk.virtualWrite(VPIN_TEMP, temperature);
      break;
    case 6:
      Blynk.virtualWrite(VPIN_HUM, humidity);
      break;
    case 7:
      Blynk.virtualWrite(VPIN_GAS, gasValue);
      break;
    case 8:
      Blynk.virtualWrite(VPIN_SOIL, soilMoisture);
      break;
    case 9:
      Blynk.virtualWrite(VPIN_PUMP, pumpOn ? 1 : 0);
      break;
    case 10:
      Blynk.virtualWrite(VPIN_LDR, ldrValue);
      break;
    case 11:
      Blynk.virtualWrite(VPIN_DAYLIGHT, isDaylight ? 1 : 0);
      break;
    }
  }

public:
  SensorControl() : lcd(0x27, 16, 2) {}

  void init() {
    Wire.begin(SDA_PIN, SCL_PIN);
    Wire.setClock(400000); // Tăng tốc I2C lên 400kHz
    // dhtESP32-rmt không cần begin(), khởi tạo tự động khi gọi read_dht()
    // NOTE: PUMP_PIN & BUZZER_PIN đã được set an toàn từ đầu setup()
    pumpOn = false;
    pinMode(LDR_PIN, INPUT); // Đảm bảo chân 36 là Input
    lcd.init();
    lcd.backlight();
    lcd.setCursor(0, 0);
    lcd.print("Smart Home Init");
    delay(500);

    // Đọc sensor 1 lần đồng bộ để có giá trị thực trước khi vào loop
    // → tránh controlPump() nhận giá trị ADC rác ở chu kỳ đầu tiên
    delay(100); // Cho ADC ổn định sau khi cấp nguồn
    readFastSensors();
    controlPump();
    startupReady = true; // Từ đây mới cho phép pump PWM hoạt động
    Serial.printf("[Init] Sensor boot read: Soil=%d pumpOn=%d\n", soilMoisture,
                  pumpOn);

    lcd.clear();
  }

  void update() {
    unsigned long now = millis();

    // Chạy Software PWM cho bơm (đã tối ưu change detection)
    runPumpSoftwarePWM();

    if (passwordModeActive)
      return;

    // Kỹ thuật Staggering: Chia nhỏ công việc theo thời gian (mỗi 100ms)
    static unsigned long lastTick = 0;
    static int tickStage = 0;

    if (now - lastTick >= 100) {
      lastTick = now;
      tickStage = (tickStage + 1) % 20; // Chu kỳ 2 giây (20 * 100ms)

      switch (tickStage) {
      case 0:
        readFastSensors();
        break;
      case 2:
        controlPump();
        break;
      case 4:
        controlBlinds();
        break;
      case 6:
        controlBuzzer(now);
        break;
      case 8:
        updateLCD();
        break;
      case 10:
        readSlowSensors();
        break; // DHT đọc mọi 2s

      // Gửi dữ liệu Blynk rải rác để tránh nghẽn mạng
      case 12:
        updateBlynk(5);
        break;
      case 13:
        updateBlynk(6);
        break;
      case 14:
        updateBlynk(7);
        break;
      case 15:
        updateBlynk(8);
        break;
      case 16:
        updateBlynk(9);
        break;
      case 17:
        updateBlynk(10);
        break;
      case 18:
        updateBlynk(11);
        break;

      case 19:
        Serial.printf("[Sensor] T:%.1fC H:%.1f%% Gas:%d Soil:%d LDR:%d\n",
                      temperature, humidity, gasValue, soilMoisture, ldrValue);
        break;
      }
    }
  }

  LiquidCrystal_I2C *getLCD() { return &lcd; }
};

// --- IR Sensor ---
namespace IR {
unsigned long onStartTime = 0;
bool active = false;

void init() { pinMode(IR_PIN, INPUT); }

void update() {
  int irVal = digitalRead(IR_PIN);
  if (!active && irVal == LOW) { // Chuyển sang LOW (Active Low)
    if (digitalRead(LED_PIN_14) == LOW) {
      digitalWrite(LED_PIN_14, HIGH);
      active = true;
      onStartTime = millis();
      Serial.println("[IR] Phát hiện → LED3 ON");
    }
  }
  if (active && millis() - onStartTime >= IR_ON_DURATION) {
    digitalWrite(LED_PIN_14, LOW);
    active = false;
    Serial.println("[IR] Hết giờ → LED3 OFF");
  }
}
} // namespace IR

// --- Step 4: Security Keypad ---

namespace Security {

// ── Cấu hình keypad ──────────────────────────────────────────
const byte ROWS = 4;
const byte COLS = 3;
char keys[ROWS][COLS] = {
    {'1', '2', '3'}, {'4', '5', '6'}, {'7', '8', '9'}, {'*', '0', '#'}};
byte rowPins[ROWS] = {0, 1, 2, 3};
byte colPins[COLS] = {4, 5, 6};
Keypad_I2C keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS, KEYPAD_ADDR);

// ── Thời hằng ────────────────────────────────────────────────
const unsigned long INPUT_TIMEOUT = 3000;     // ms không nhấn phím → hủy nhập
const unsigned long MSG_SHOW_DURATION = 2000; // ms hiển thị SUCCESS/WRONG
const unsigned long DOOR_HOLD_DURATION =
    3000; // ms giữ cửa mở trước khi tự đóng

// ── Trạng thái ───────────────────────────────────────────────
char inputBuffer[10];
int inputLen = 0;

bool inPasswordMode = false;    // đang chờ user nhập phím
bool showingMessage = false;    // đang hiển thị SUCCESS/WRONG
bool isLocked = true;           // cửa đang khóa
bool doorReachedTarget = false; // motor 3 đã đến vị trí mở

unsigned long inputTimestamp = 0; // lần cuối nhấn phím
unsigned long msgTimestamp = 0;   // thời điểm bắt đầu hiển thị message
unsigned long doorOpenedAt = 0;   // thời điểm motor 3 đến đích

LiquidCrystal_I2C *lcdPtr = nullptr;

// ── LCD helpers ──────────────────────────────────────────────
void lcdClear() {
  if (!lcdPtr)
    return;
  lcdPtr->setCursor(0, 0);
  lcdPtr->print("                ");
  lcdPtr->setCursor(0, 1);
  lcdPtr->print("                ");
}

void lcdShowPasswordInput() {
  if (!lcdPtr)
    return;
  lcdClear();
  lcdPtr->setCursor(0, 0);
  lcdPtr->print("Nhap mat khau:");
  lcdPtr->setCursor(0, 1);
  for (int i = 0; i < inputLen; i++)
    lcdPtr->print('*');
}

void lcdShowMessage(const char *msg) {
  if (!lcdPtr)
    return;
  lcdClear();
  lcdPtr->setCursor(0, 0);
  lcdPtr->print(msg);
}

// ── Điều khiển cửa (Motor 3) ─────────────────────────────────
void setDoor(bool open) {
  if (open) {
    motor.moveTo(3, 11000, 100);
    Serial.println("[Security] Mo cua -> Motor 3 chay");
  } else {
    motor.moveTo(3, 0, 100);
    Serial.println("[Security] Dong cua -> Motor 3 ve 0");
  }
}

// ── Xử lý nhập phím ──────────────────────────────────────────
void handleKey(char key, unsigned long now) {
  if (key == '#') {
    inputBuffer[inputLen] = '\0';
    if (strcmp(inputBuffer, PASSWORD) == 0) {
      Serial.println("[Security] Mat khau DUNG!");
      lcdShowMessage("  ACCESS OK :)");
      isLocked = false;
      doorReachedTarget = false;
      setDoor(true);
    } else {
      Serial.println("[Security] Mat khau SAI!");
      lcdShowMessage("  WRONG PASS :(");
    }
    inputLen = 0;
    inPasswordMode = false;
    showingMessage = true;
    msgTimestamp = now;
    passwordModeActive = false; // trả LCD về SensorControl

  } else if (key == '*') {
    inputLen = 0;
    lcdShowPasswordInput();

  } else if (inputLen < 9) {
    inputBuffer[inputLen++] = key;
    lcdShowPasswordInput();
  }
}

// ── Init ─────────────────────────────────────────────────────
void init(LiquidCrystal_I2C *lcd) {
  keypad.begin();
  lcdPtr = lcd;
}

// ── Update (gọi mỗi loop) ─────────────────────────────────────
void update() {
  char key = keypad.getKey();
  unsigned long now = millis();

  // 1. Xử lý phím mới
  if (key) {
    Serial.printf("[Keypad] Nhan: %c\n", key);
    passwordModeActive = true; // giữ LCD cho Security

    if (!inPasswordMode) {
      inPasswordMode = true;
      inputLen = 0;
      lcdShowPasswordInput();
    }

    inputTimestamp = now;
    handleKey(key, now);
  }

  // 2. Timeout nhập — không nhấn phím quá INPUT_TIMEOUT
  if (inPasswordMode && (now - inputTimestamp >= INPUT_TIMEOUT)) {
    inPasswordMode = false;
    inputLen = 0;
    passwordModeActive = false;
    lcdClear();
  }

  // 3. Hết thời gian hiển thị SUCCESS/WRONG → trả LCD về sensor
  if (showingMessage && (now - msgTimestamp >= MSG_SHOW_DURATION)) {
    showingMessage = false;
    lcdClear();
  }

  // 4. Auto-lock: giữ cửa mở DOOR_HOLD_DURATION rồi tự đóng
  if (!isLocked) {
    if (motor.getPos(3) == 11000 && !motor.isRunning(3)) {
      if (!doorReachedTarget) {
        doorReachedTarget = true;
        doorOpenedAt = now;
        Serial.println("[Security] Motor 3 den dich -> cho 3s roi dong");
      }
      if (now - doorOpenedAt >= DOOR_HOLD_DURATION) {
        isLocked = true;
        doorReachedTarget = false;
        setDoor(false);
        Serial.println("[Security] Het 3s -> tu dong dong cua");
      }
    }
  } else if (motor.getPos(3) == 0) {
    doorReachedTarget = false; // reset sạch sau khi cửa về 0
  }
}

} // namespace Security

// --- Serial2 Door Control (với debounce) ---
namespace Serial2Door {
bool doorOpen = false;
unsigned long openedAt = 0;
const unsigned long HOLD_DURATION = 3000;

void setDoor(bool open) {
  if (open == doorOpen)
    return;
  doorOpen = open;
  myServo2.write(open ? 90 : 180);
  Serial.printf("[Serial2Door] Cửa %s\n", open ? "MỞ" : "ĐÓNG");
}

void update() {
  unsigned long now = millis();

  // 1. Luôn đọc Serial2 để không bỏ lỡ dữ liệu
  while (Serial2.available()) {
    char c = (char)Serial2.read();
    if (c == '1') {
      Serial.println("[Serial2] Nhận '1' -> Mở cửa/Reset timer");
      setDoor(true);
      openedAt = now; // Cập nhật thời điểm mở (re-trigger)
    }
    // Bỏ qua các ký tự khác ('0', '\n', ...) theo yêu cầu mới
  }

  // 2. Tự động đóng sau 3s kể từ lần cuối nhận '1'
  if (doorOpen && (now - openedAt >= HOLD_DURATION)) {
    Serial.println("[Serial2Door] Hết 3s -> Tự động đóng cửa");
    setDoor(false);
  }
}
} // namespace Serial2Door

// --- LED helper ---
void setLED(int pin, int state) {
  digitalWrite(pin, state);
  Serial.printf("[LED] pin %d → %d\n", pin, state);
}

// --- Global objects ---
SensorControl sensors;

// --- Blynk Virtual Pin Handlers ---
BLYNK_WRITE(V1) { setLED(LED_PIN_27, param.asInt()); }
BLYNK_WRITE(V2) { setLED(LED_PIN_14, param.asInt()); }
BLYNK_WRITE(V3) { setLED(LED_PIN_12, param.asInt()); }
BLYNK_WRITE(V4) { motor.setFan(0, param.asInt()); }
BLYNK_WRITE(V5) { motor.setFan(1, param.asInt()); }
BLYNK_WRITE(V6) { motor.setFan(2, param.asInt()); }
BLYNK_WRITE(V7) { motor.setFan(3, param.asInt()); }
BLYNK_WRITE(V15) {
  int val = param.asInt();
  int angle = val ? 90 : 0;
  myServo1.write(angle);
  Serial.printf("[Servo] V15=%d → %d°\n", val, angle);
}

// --- FreeRTOS Tasks ---
void motorTask(void *pvParameters) {
  for (;;) {
    motor.tick();
    // Chờ 1ms để không chiếm hoàn toàn CPU và cho phép các motor chạy ở speed
    // 1000us Nếu motor cần nhanh hơn, có thể giảm vTaskDelay hoặc dùng
    // delayMicroseconds
    vTaskDelay(pdMS_TO_TICKS(1));
  }
}

// --- Setup & Loop ---
void setup() {
  Serial.begin(SERIAL_BAUD);
  Serial2.begin(SERIAL_BAUD, SERIAL_8N1, RX2_PIN, TX2_PIN);

  // === STARTUP SAFETY: Đặt trạng thái an toàn NGAY ĐẦU, trước mọi init ===
  // Mục đích: tránh GPIO floating trong khoảng thời gian từ boot đến
  // sensors.init()
  pinMode(PUMP_PIN, OUTPUT);
  analogWrite(PUMP_PIN, 0); // duty=25 = TẮT bơm (logic inverted)
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  Serial.println("[Safety] Pump & Buzzer forced OFF");

  delay(500);

  pinMode(LED_PIN_27, OUTPUT);
  digitalWrite(LED_PIN_27, LOW);
  pinMode(LED_PIN_14, OUTPUT);
  digitalWrite(LED_PIN_14, LOW);
  pinMode(LED_PIN_12, OUTPUT);
  digitalWrite(LED_PIN_12, LOW);

  motor.init();
  Serial.println("[Init] Motor OK");

  // Tạo Task Motor với ưu tiên cao (Priority 3)
  xTaskCreatePinnedToCore(motorTask,   /* Task function. */
                          "MotorTask", /* name of task. */
                          4096,        /* Stack size of task */
                          NULL,        /* parameter of the task */
                          3,           /* priority of the task */
                          NULL, /* Task handle to keep track of created task */
                          1);   /* pin task to core 1 */

  myServo1.attach(SERVO_PIN_1);
  myServo1.write(0);
  myServo2.attach(SERVO_PIN_2);
  myServo2.write(180);

  Serial.println("[Init] Servo OK");

  sensors.init();
  Serial.println("[Init] Sensors & LCD OK");
  IR::init();
  Serial.println("[Init] IR Sensor OK");
  Security::init(sensors.getLCD());
  Serial.println("[Init] Keypad Security OK");

  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Blynk.config(BLYNK_AUTH);
  Serial.println("[Init] WiFi & Blynk Config OK (Non-blocking)");
}

void loop() {
  if (WiFi.status() == WL_CONNECTED) {
    Blynk.run();
  }
  sensors.update();
  IR::update();
  Security::update();
  Serial2Door::update();
}
