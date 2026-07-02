# Smart Home Project (ESP32)

This is an IoT-based Smart Home project built using the ESP32 microcontroller, PlatformIO, and the Arduino framework. The project integrates various sensors and actuators to automate home environments, monitor conditions in real-time, and provide remote control capabilities via the **Blynk** platform.

## 🚀 Features

*   **IoT Dashboard Integration:** Remote monitoring and control using Blynk (Virtual Pins).
*   **Climate & Environment Monitoring:** 
    *   Temperature & Humidity (DHT11/22)
    *   Gas/Smoke detection (MQ-series)
    *   Soil Moisture sensing
    *   Ambient Light sensing (LDR)
*   **Automated Actuators:**
    *   Smart Window Blinds & Clothesline (Stepper motors) reacting to daylight.
    *   Water Pump automated by soil moisture levels.
    *   Cooling Fans controlled via Shift Register (74HC595).
    *   Servo-controlled doors.
*   **Security System:**
    *   4x3 Keypad (via I2C) for password-protected door access.
    *   IR Sensor for motion detection.
    *   Buzzer alarms for gas leaks.
*   **Local UI:** 16x2 I2C LCD displaying real-time sensor data and system status.
*   **Real-Time & Non-blocking:** Utilizes FreeRTOS tasks (Dual-core processing) and tick-based non-blocking logic to ensure the motor control and sensor reading run smoothly without interrupting each other.

## 🛠 Hardware & Components

*   **Microcontroller:** ESP32 (esp32doit-devkit-v1)
*   **Actuators:**
    *   Stepper Motors x4 (using dedicated `StepperP` class)
    *   Servo Motors x2
    *   DC Water Pump
*   **Sensors:** DHT, Soil Moisture, LDR, MQ Gas, IR Sensor
*   **Modules:**
    *   74HC595 Shift Register
    *   I2C LCD (0x27)
    *   I2C Keypad (0x20)
    *   Buzzer & LEDs

## 📦 Dependencies

The project relies on the following PlatformIO libraries:
*   `ESP32Servo` by madhephaestus
*   `Blynk` by blynkkk
*   `dhtESP32-rmt` by htmltiger
*   `LiquidCrystal_I2C` by marcoschwartz
*   `Keypad` & `Keypad_I2C`

## ⚙️ Setup & Installation

1.  Clone this repository.
2.  Open the project in **VS Code** with the **PlatformIO** extension.
3.  Configure your WiFi credentials and Blynk Auth Token in `src/main.cpp`:
    ```cpp
    char WIFI_SSID[] = "Your_WiFi_SSID";
    char WIFI_PASS[] = "Your_WiFi_PASSWORD";
    #define BLYNK_AUTH_TOKEN "Your_Blynk_Token"
    ```
4.  Build and upload the firmware to your ESP32 (`Upload` button in PlatformIO).

## 📄 License
This project is open-source.