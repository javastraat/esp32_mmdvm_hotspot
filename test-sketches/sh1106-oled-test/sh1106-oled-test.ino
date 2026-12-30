/*
 * ESP32 MMDVM Hotspot
 * Copyright (c) 2025-2026 PD2EMC and PD8JO
 *
 * Amateur Radio Non-Commercial License: free for licensed radio amateurs,
 * no commercial use without the written consent of the authors.
 * See LICENSE in the project root:
 * https://github.com/javastraat/esp32_mmdvm_hotspot
 */

/*
 * SH1106 OLED test - for the "web preview shows content, physical screen stays blank" report
 * on the s3-oled board (board_s3_oled.h). Tester can't read the chip markings on their OLED
 * module, so this is a direct test instead: if THIS sketch (SH1106 driver) lights up the same
 * physical screen that stayed blank under the main firmware's SSD1306 driver, that confirms the
 * module is actually an SH1106 clone, not SSD1306 - same I2C address, different internal
 * addressing, so an SSD1306 driver can init successfully (I2C ACK OK) while drawing nothing
 * visible.
 *
 * Wiring: same pins as the main firmware's OLED (see src/boards/board_s3_oled.h):
 *   SDA = GPIO 17, SCL = GPIO 18, address 0x3C
 *
 * Library needed (Arduino IDE Library Manager): "Adafruit SH110X" (by Adafruit) - installs
 * Adafruit GFX Library + Adafruit BusIO as dependencies if not already present.
 *
 * Flash this sketch standalone (plain ESP32-S3 board in the IDE, no need to touch the main
 * firmware). Reboot and watch the screen - expect a border, some text, and a few filled shapes.
 * Also watch the Serial Monitor at 115200 baud for the begin() result.
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

#define OLED_SDA_PIN 17
#define OLED_SCL_PIN 18
#define OLED_I2C_ADDR 0x3C
#define OLED_WIDTH 128
#define OLED_HEIGHT 64

Adafruit_SH1106G display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("[SH1106 test] Starting Wire on SDA=17 SCL=18...");
  Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);

  Serial.println("[SH1106 test] Calling display.begin(0x3C)...");
  if (!display.begin(OLED_I2C_ADDR, true)) {
    Serial.println("[SH1106 test] begin() FAILED - no response at 0x3C. Check wiring/power, "
                    "or try address 0x3D (some modules use it instead).");
    while (true) delay(1000);
  }
  Serial.println("[SH1106 test] begin() OK - drawing test pattern now.");

  display.clearDisplay();
  display.drawRect(0, 0, OLED_WIDTH, OLED_HEIGHT, SH110X_WHITE);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(8, 8);
  display.println("SH1106 TEST");
  display.setCursor(8, 20);
  display.println("If you see this,");
  display.setCursor(8, 30);
  display.println("your OLED is SH1106");
  display.setCursor(8, 40);
  display.println("not SSD1306.");
  display.fillCircle(100, 50, 8, SH110X_WHITE);
  display.display();

  Serial.println("[SH1106 test] display() sent - check the screen now.");
}

void loop() {
  // Blink an inverted frame every second so it's obvious the screen is actually updating,
  // not just showing a stuck power-on pattern
  static bool inv = false;
  inv = !inv;
  display.invertDisplay(inv);
  delay(1000);
}
