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
 * Hardware Settings Page
 * GPIO pin and hardware peripheral settings (LED, OLED, SD Card).
 */

#ifndef WEB_SYSTEM_HARDWARE_H
#define WEB_SYSTEM_HARDWARE_H

#include <Arduino.h>
#include "src/web/include/html_out.h"
#include "src/web/include/styles.h"
#include "src/web/include/navigation.h"
#include "src/web/include/utils.h"
#include "src/boards/board.h"

// --- MMDVM modem pins in use (Modem Settings, NVS; defaults from the board profile) ---
extern int mmdvmRxPin;
extern int mmdvmTxPin;
extern int mmdvmBootPin;
extern int mmdvmResetPin;
extern int mmdvmWakeupPin;

// --- LED/Button ---
extern int buttonPin;
extern int ledPin;

// --- OLED ---
extern int i2cSclPin;
extern int i2cSdaPin;
extern int oledHeight;
extern int oledI2cAddress;
extern bool oledEnabled;
extern int oledWidth;
extern bool oledSh1106;

// --- SD Card ---
extern bool sdcardEnabled;
extern int sdCsPin;
extern int spiMisoPin;
extern int spiMosiPin;
extern int spiSclkPin;

String getSystemHardwarePageHTML()
{
  HtmlOut html;
  html.reserve(41000);
  html = "<!DOCTYPE html><html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Hardware Settings</title>";
  html += getSharedStyles();
  html += "</head><body>";
  html += getNavigation("system-hardware");

  html += "<div class='container'>";
  html += "<h1>Hardware Settings</h1>";
  html += "<p>Configure GPIO pins and hardware peripherals.</p>";

  html += "<div class='admin-grid'>";

#if BOARD_HAS_TFT
  // TFT boards: the pins are fixed by the board (compiled-in board profile, src/boards/), the firmware
  // does not use the LED/OLED/SD settings below → read-only overview instead of editable cards
  auto pinRow = [&](const char *label, const String &value) {
    html += "<div class='metric'><span class='metric-label'>" + String(label) + "</span><span>" + value + "</span></div>";
  };
  auto pin = [](int p) { return p >= 0 ? String("GPIO ") + String(p) : String("-"); };
  String dataPins;
  for (int i = 0; i < 8; i++) dataPins += (i ? ", " : "") + String(BOARD.tftDataPins[i]);

  html += "<div class='card'>";
  html += "<h3>Display</h3>";
  pinRow("Type:", "ST7789 TFT " + String(BOARD.tftHeight) + "x" + String(BOARD.tftWidth) + ", 8-bit parallel");
  pinRow("Data D0-D7:", "GPIO " + dataPins);
  pinRow("WR / RD:", pin(BOARD.tftWrPin) + " / " + pin(BOARD.tftRdPin));
  pinRow("CS / DC / RST:", pin(BOARD.tftCsPin) + " / " + pin(BOARD.tftDcPin) + " / " + pin(BOARD.tftRstPin));
  pinRow("Backlight:", pin(BOARD.tftBacklightPin));
  pinRow("Display power:", pin(BOARD.tftPowerPin));
  html += "</div>";

  html += "<div class='card'>";
  html += "<h3>Buttons &amp; Battery</h3>";
  pinRow("Button 1:", pin(BOARD.buttonPin) + " (brightness, hold = CW ID)");
  pinRow("Button 2:", pin(BOARD.button2Pin) + " (next screen)");
  {
    extern int encoderAPin, encoderBPin;            // set by the board preset (Modem Settings)
    pinRow("Rotary encoder:", encoderAPin >= 0 && encoderBPin >= 0
                                ? "A " + pin(encoderAPin) + " / B " + pin(encoderBPin) + " (turn = screens, push = button 1)"
                                : String("none"));
  }
  pinRow("Status LED:", BOARD.ledPin >= 0 ? pin(BOARD.ledPin) : String("none"));
  pinRow("Battery:", BOARD.hasBattery ? pin(BOARD.batteryPin) + " (ADC, 1:2 divider)" : String("none"));
  html += "</div>";

  html += "<div class='card'>";
  html += "<h3>MMDVM Modem</h3>";
  // the pins in use (Modem Settings); defaults come from the board profile
  pinRow("ESP32 RX / TX:", pin(mmdvmRxPin) + " / " + pin(mmdvmTxPin));
  pinRow("BOOT0 / RESET:", pin(mmdvmBootPin) + " / " + pin(mmdvmResetPin));
  pinRow("Wakeup:", mmdvmWakeupPin >= 0 ? pin(mmdvmWakeupPin) : String("none (GPIO 15 = display power)"));
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-top:10px;'>Change in <a href='/system-modem' "
          "style='color:var(--link-color);'>Modem Settings</a>.</p>";
  html += "</div>";

  html += "</div>"; // Close admin-grid

  html += "<div class='info' style='margin-top:20px'>";
  html += "<strong>" + String(BOARD.name) + ":</strong> these pins are fixed by the board and built into the firmware. "
          "This board has no SD card slot, no Ethernet and no OLED (Ethernet + SD card: LilyGO T-ETH-Elite).";
  html += "</div>";
#else
  // Card 1: LED & Button Settings
  html += "<div class='card'>";
  html += "<h3>LED & Button Settings</h3>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>LED Pin:</span>";
  html += "<input type='text' id='led-pin' value='" + String(ledPin) + "' style='width: 120px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>Button Pin:</span>";
  html += "<input type='text' id='button-pin' value='" + String(buttonPin) + "' style='width: 120px; padding-right: 8px;'>";
  html += "</div>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-top:10px;'>";
  html += "GPIO pin for built-in LED and OLED toggle button.";
  html += "</p>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' onclick='saveLedButtonSettings()'>Save</button>";
  html += "<button class='btn btn-danger' onclick='resetLedButtonSettings()'>Reset to Default</button>";
  html += "</div>";
  html += "</div>";

  // Card 2: OLED Settings
  html += "<div class='card'>";
  html += "<h3>OLED Settings</h3>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>OLED Enabled:</span>";
  html += "<label class='switch'>";
  html += "<input type='checkbox' id='oled-enable'" + String(oledEnabled ? " checked" : "") + ">";
  html += "<span class='slider'></span>";
  html += "</label>";
  html += "</div>";
  html += "<div class='metric'>";
  // Screen types with the numbers of Pi-Star / MMDVMHost ([OLED] Type), so a Pi-Star user finds his screen.
  // Under the hood two drivers: SSD1306 (types 3 and 4) and SH1106 (type 6). The other types are shown
  // but cannot be chosen: SPI screens (0, 1), 128x32 (2, our screens are laid out for 64 rows) and the
  // 96x96 greyscale SSD1327 (5).
  html += "<span class='metric-label'>OLED Screen Type:</span>";
  html += "<select id='oled-controller' style='max-width:60%;'>";
  html += "<option value='0'" + String(!oledSh1106 ? " selected" : "") + ">Type 3 / 4 - SSD1306 / SSD1308 128x64 (0.96&quot;, 2.42&quot; SSD1309)</option>";
  html += "<option value='1'" + String(oledSh1106 ? " selected" : "") + ">Type 6 - SH1106 128x64 (1.3&quot;)</option>";
  html += "<option disabled>Type 0 / 1 - SPI screens (not supported)</option>";
  html += "<option disabled>Type 2 - SSD1306 128x32 (0.91&quot;, not supported)</option>";
  html += "<option disabled>Type 5 - Seeed 96x96 SSD1327 (not supported)</option>";
  html += "</select>";
  html += "</div>";
  html += "<p style='font-size:0.8em;color:var(--text-muted);margin-top:4px;'>The type numbers are the same as in Pi-Star "
          "(MMDVMHost [OLED] Type). 0.96&quot; screens are almost always type 3, 1.3&quot; screens almost always "
          "type 6 (SH1106): same I2C address, different chip. If the screen stays blank or shows a shifted image "
          "while the web preview works, choose the other type and Save - this setting + a reboot, no other firmware.</p>";
  html += "<details style='margin-top:10px;'>";
  html += "<summary style='cursor:pointer;color:var(--link-color);font-size:0.9em;'>Advanced Pin Configuration</summary>";
  html += "<div style='margin-top:8px;'>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>I2C SDA Pin:</span>";
  html += "<input type='text' id='i2c-sda' value='" + String(i2cSdaPin) + "' style='width: 120px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>I2C SCL Pin:</span>";
  html += "<input type='text' id='i2c-scl' value='" + String(i2cSclPin) + "' style='width: 120px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>I2C Address:</span>";
  {
    String hexAddr = "0x" + String(oledI2cAddress, HEX);
    hexAddr.toUpperCase();
    html += "<input type='text' id='oled-addr' value='" + (oledI2cAddress == 0x3C ? "0x3C" : (oledI2cAddress == 0x3D ? "0x3D" : hexAddr)) + "' style='width: 120px; padding-right: 8px;'>";
  }
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>OLED Width:</span>";
  html += "<input type='text' id='oled-width' value='" + String(oledWidth) + "' style='width: 120px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>OLED Height:</span>";
  html += "<input type='text' id='oled-height' value='" + String(oledHeight) + "' style='width: 120px; padding-right: 8px;'>";
  html += "</div>";
  html += "</div>";
  html += "</details>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-top:10px;'>";
  html += "Configure OLED display I2C pins, address, and resolution.";
  html += "</p>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' onclick='saveOledSettings()'>Save</button>";
  html += "<button class='btn btn-danger' onclick='resetOledSettings()'>Reset to Default</button>";
  html += "</div>";
  html += "</div>";

  // Card 3: SD Card Settings
  html += "<div class='card'>";
  html += "<h3>SD Card Settings</h3>";
  html += "<div class='metric'>";
  html += "<span class='metric-label'>SD Card Enabled:</span>";
  html += "<label class='switch'>";
  html += "<input type='checkbox' id='sdcard-enabled'" + String(sdcardEnabled ? " checked" : "") + ">";
  html += "<span class='slider'></span>";
  html += "</label>";
  html += "</div>";
  html += "<details style='margin-top:10px;'>";
  html += "<summary style='cursor:pointer;color:var(--link-color);font-size:0.9em;'>Advanced Pin Configuration</summary>";
  html += "<div style='margin-top:8px;'>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>SPI MISO Pin:</span>";
  html += "<input type='text' id='spi-miso' value='" + String(spiMisoPin) + "' style='width: 120px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>SPI MOSI Pin:</span>";
  html += "<input type='text' id='spi-mosi' value='" + String(spiMosiPin) + "' style='width: 120px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>SPI SCLK Pin:</span>";
  html += "<input type='text' id='spi-sclk' value='" + String(spiSclkPin) + "' style='width: 120px; padding-right: 8px;'>";
  html += "</div>";
  html += "<div class='metric' style='position:relative;'>";
  html += "<span class='metric-label'>SD CS Pin:</span>";
  html += "<input type='text' id='sd-cs' value='" + String(sdCsPin) + "' style='width: 120px; padding-right: 8px;'>";
  html += "</div>";
  html += "</div>";
  html += "</details>";
  html += "<p style='font-size:0.85em;color:var(--text-muted);margin-top:10px;'>";
  html += "Configure SD card SPI interface pins.";
  html += "</p>";
  html += "<div class='action-buttons-vertical' style='margin-top:15px;'>";
  html += "<button class='btn btn-success' onclick='saveSdCardSettings()'>Save</button>";
  html += "<button class='btn btn-danger' onclick='resetSdCardSettings()'>Reset to Default</button>";
  html += "</div>";
  html += "</div>";

  html += "</div>"; // Close admin-grid

  // Save All & Reboot button
  html += "<div class='action-buttons-vertical' style='margin-top:20px;'>";
  html += "<button class='btn btn-success' onclick='saveAllHardwareSettings()'>Save All &amp; Reboot</button>";
  html += "</div>";
  html += "<div class='info' style='margin-top:20px'>";
  html += "<strong>Note:</strong> After changing settings, click Save All &amp; Reboot for all changes to take effect.";
  html += "</div>";
#endif

  // JavaScript functions
  html += "<script>";

  // Modal helpers
  html += "window.showModal = function(contentFn) {";
  html += "  var overlay = document.createElement('div');";
  html += "  overlay.className = 'modal-overlay';";
  html += "  var box = document.createElement('div');";
  html += "  box.className = 'modal-box';";
  html += "  contentFn(box, function() { document.body.removeChild(overlay); });";
  html += "  overlay.appendChild(box);";
  html += "  overlay.addEventListener('click', function(e) { if (e.target === overlay) document.body.removeChild(overlay); });";
  html += "  document.body.appendChild(overlay);";
  html += "  return overlay;";
  html += "};";
  html += "window.showAlert = function(msg) {";
  html += "  showModal(function(box, close) {";
  html += "    box.innerHTML = '<h4>' + msg + '</h4>';";
  html += "    var btns = document.createElement('div');";
  html += "    btns.className = 'modal-buttons';";
  html += "    var ok = document.createElement('button');";
  html += "    ok.textContent = 'OK';";
  html += "    ok.className = 'btn btn-primary';";
  html += "    ok.onclick = close;";
  html += "    btns.appendChild(ok);";
  html += "    box.appendChild(btns);";
  html += "  });";
  html += "};";
  html += "window.showConfirm = function(msg, onYes) {";
  html += "  showModal(function(box, close) {";
  html += "    box.innerHTML = '<h4>' + msg + '</h4>';";
  html += "    var btns = document.createElement('div');";
  html += "    btns.className = 'modal-buttons';";
  html += "    var yes = document.createElement('button');";
  html += "    yes.textContent = 'Yes';";
  html += "    yes.className = 'btn btn-success';";
  html += "    yes.onclick = function() { close(); onYes(); };";
  html += "    var no = document.createElement('button');";
  html += "    no.textContent = 'Cancel';";
  html += "    no.className = 'btn btn-danger';";
  html += "    no.onclick = close;";
  html += "    btns.appendChild(yes);";
  html += "    btns.appendChild(no);";
  html += "    box.appendChild(btns);";
  html += "  });";
  html += "};";

  // LED/Button Settings
  html += "function saveLedButtonSettings() {";
  html += "  var ledPin = document.getElementById('led-pin').value;";
  html += "  var buttonPin = document.getElementById('button-pin').value;";
  html += "  if (ledPin < 0 || ledPin > 48) { showAlert('LED pin must be 0-48'); return; }";
  html += "  if (buttonPin < 0 || buttonPin > 48) { showAlert('Button pin must be 0-48'); return; }";
  html += "  showConfirm('Save LED/Button settings and reboot?', function() {";
  html += "    fetch('/api/save-led-button-settings', {";
  html += "      method: 'POST',";
  html += "      headers: {'Content-Type': 'application/x-www-form-urlencoded'},";
  html += "      body: 'ledpin=' + ledPin + '&buttonpin=' + buttonPin";
  html += "    }).then(r => r.text()).then(msg => {";
  html += "      showAlert(msg + '<br><br>The device will now reboot.');";
  html += "      fetch('/api/reboot', {method: 'POST'});";
  html += "      document.body.innerHTML = '<div style=\"display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif;font-size:24px;\">Rebooting... Page will reload in 10 seconds.</div>';";
  html += "      setTimeout(function() { location.reload(); }, 10000);";
  html += "    });";
  html += "  });";
  html += "}";
  html += "function resetLedButtonSettings() {";
  html += "  showConfirm('Reset LED/Button settings to default and reboot?', function() {";
  html += "    fetch('/api/reset-led-button-settings', {method: 'POST'}).then(r => r.text()).then(msg => {";
  html += "      showAlert(msg + '<br><br>The device will now reboot.');";
  html += "      fetch('/api/reboot', {method: 'POST'});";
  html += "      document.body.innerHTML = '<div style=\"display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif;font-size:24px;\">Rebooting... Page will reload in 10 seconds.</div>';";
  html += "      setTimeout(function() { location.reload(); }, 10000);";
  html += "    });";
  html += "  });";
  html += "}";

  // OLED Settings
  html += "function saveOledSettings() {";
  html += "  var oledEnabled = document.getElementById('oled-enable').checked ? '1' : '0';";
  html += "  var oledCtrl = document.getElementById('oled-controller').value;";
  html += "  var i2cSda = document.getElementById('i2c-sda').value;";
  html += "  var i2cScl = document.getElementById('i2c-scl').value;";
  html += "  var oledAddr = document.getElementById('oled-addr').value;";
  html += "  var oledWidth = document.getElementById('oled-width').value;";
  html += "  var oledHeight = document.getElementById('oled-height').value;";
  html += "  if (i2cSda < 0 || i2cSda > 48) { showAlert('I2C SDA pin must be 0-48'); return; }";
  html += "  if (i2cScl < 0 || i2cScl > 48) { showAlert('I2C SCL pin must be 0-48'); return; }";
  html += "  var addrUpper = oledAddr.toUpperCase(); if (addrUpper != '0X3C' && addrUpper != '0X3D') { showAlert('OLED I2C address must be 0x3C or 0x3D'); return; }";
  html += "  if (oledWidth < 64 || oledWidth > 256) { showAlert('OLED width must be 64-256'); return; }";
  html += "  if (oledHeight < 32 || oledHeight > 128) { showAlert('OLED height must be 32-128'); return; }";
  html += "  showConfirm('Save OLED settings and reboot?', function() {";
  html += "    fetch('/api/save-oled-settings', {";
  html += "      method: 'POST',";
  html += "      headers: {'Content-Type': 'application/x-www-form-urlencoded'},";
  html += "      body: 'oledenabled=' + oledEnabled + '&oledsh1106=' + oledCtrl + '&i2csda=' + i2cSda + '&i2cscl=' + i2cScl + '&oledaddr=' + oledAddr + '&oledwidth=' + oledWidth + '&oledheight=' + oledHeight";
  html += "    }).then(r => r.text()).then(msg => {";
  html += "      showAlert(msg + '<br><br>The device will now reboot.');";
  html += "      fetch('/api/reboot', {method: 'POST'});";
  html += "      document.body.innerHTML = '<div style=\"display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif;font-size:24px;\">Rebooting... Page will reload in 10 seconds.</div>';";
  html += "      setTimeout(function() { location.reload(); }, 10000);";
  html += "    });";
  html += "  });";
  html += "}";
  html += "function resetOledSettings() {";
  html += "  showConfirm('Reset OLED settings to default and reboot?', function() {";
  html += "    fetch('/api/reset-oled-settings', {method: 'POST'}).then(r => r.text()).then(msg => {";
  html += "      showAlert(msg + '<br><br>The device will now reboot.');";
  html += "      fetch('/api/reboot', {method: 'POST'});";
  html += "      document.body.innerHTML = '<div style=\"display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif;font-size:24px;\">Rebooting... Page will reload in 10 seconds.</div>';";
  html += "      setTimeout(function() { location.reload(); }, 10000);";
  html += "    });";
  html += "  });";
  html += "}";

  // SD Card Settings
  html += "function saveSdCardSettings() {";
  html += "  var sdEnabled = document.getElementById('sdcard-enabled').checked ? '1' : '0';";
  html += "  var spiMiso = document.getElementById('spi-miso').value;";
  html += "  var spiMosi = document.getElementById('spi-mosi').value;";
  html += "  var spiSclk = document.getElementById('spi-sclk').value;";
  html += "  var sdCs = document.getElementById('sd-cs').value;";
  html += "  showConfirm('Save SD Card settings and reboot?', function() {";
  html += "    fetch('/api/save-sdcard-settings', {";
  html += "      method: 'POST',";
  html += "      headers: {'Content-Type': 'application/x-www-form-urlencoded'},";
  html += "      body: 'sdcard_en=' + sdEnabled + '&spi_miso=' + spiMiso + '&spi_mosi=' + spiMosi + '&spi_sclk=' + spiSclk + '&sd_cs=' + sdCs";
  html += "    }).then(r => r.text()).then(msg => {";
  html += "      showAlert(msg + '<br><br>The device will now reboot.');";
  html += "      fetch('/api/reboot', {method: 'POST'});";
  html += "      document.body.innerHTML = '<div style=\"display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif;font-size:24px;\">Rebooting... Page will reload in 10 seconds.</div>';";
  html += "      setTimeout(function() { location.reload(); }, 10000);";
  html += "    });";
  html += "  });";
  html += "}";
  html += "function resetSdCardSettings() {";
  html += "  showConfirm('Reset SD Card settings to default and reboot?', function() {";
  html += "    fetch('/api/reset-sdcard-settings', {method: 'POST'}).then(r => r.text()).then(msg => {";
  html += "      showAlert(msg + '<br><br>The device will now reboot.');";
  html += "      fetch('/api/reboot', {method: 'POST'});";
  html += "      document.body.innerHTML = '<div style=\"display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif;font-size:24px;\">Rebooting... Page will reload in 10 seconds.</div>';";
  html += "      setTimeout(function() { location.reload(); }, 10000);";
  html += "    });";
  html += "  });";
  html += "}";

  // Save All & Reboot
  html += "function saveAllHardwareSettings() {";
  html += "  showConfirm('Save all hardware settings and reboot?', function() {";
  html += "    var post = function(url, body) {";
  html += "      return fetch(url, { method: 'POST', headers: {'Content-Type': 'application/x-www-form-urlencoded'}, body: body });";
  html += "    };";
  html += "    var lPin = document.getElementById('led-pin').value;";
  html += "    var bPin = document.getElementById('button-pin').value;";
  html += "    var oledEn = document.getElementById('oled-enable').checked ? '1' : '0';";
  html += "    var oledCtrlAll = document.getElementById('oled-controller').value;";
  html += "    var sda = document.getElementById('i2c-sda').value;";
  html += "    var scl = document.getElementById('i2c-scl').value;";
  html += "    var oAddr = document.getElementById('oled-addr').value;";
  html += "    var oW = document.getElementById('oled-width').value;";
  html += "    var oH = document.getElementById('oled-height').value;";
  html += "    var sdEn = document.getElementById('sdcard-enabled').checked ? '1' : '0';";
  html += "    var sMiso = document.getElementById('spi-miso').value;";
  html += "    var sMosi = document.getElementById('spi-mosi').value;";
  html += "    var sSclk = document.getElementById('spi-sclk').value;";
  html += "    var sCsPin = document.getElementById('sd-cs').value;";
  html += "    post('/api/save-led-button-settings', 'ledpin=' + lPin + '&buttonpin=' + bPin)";
  html += "    .then(function() { return post('/api/save-oled-settings', 'oledenabled=' + oledEn + '&oledsh1106=' + oledCtrlAll + '&i2csda=' + sda + '&i2cscl=' + scl + '&oledaddr=' + oAddr + '&oledwidth=' + oW + '&oledheight=' + oH); })";
  html += "    .then(function() { return post('/api/save-sdcard-settings', 'sdcard_en=' + sdEn + '&spi_miso=' + sMiso + '&spi_mosi=' + sMosi + '&spi_sclk=' + sSclk + '&sd_cs=' + sCsPin); })";
  html += "    .then(function() {";
  html += "      showAlert('All hardware settings saved.<br><br>The device will now reboot.');";
  html += "      fetch('/api/reboot', {method: 'POST'});";
  html += "      document.body.innerHTML = '<div style=\"display:flex;justify-content:center;align-items:center;height:100vh;font-family:sans-serif;font-size:24px;\">Rebooting... Page will reload in 10 seconds.</div>';";
  html += "      setTimeout(function() { location.reload(); }, 10000);";
  html += "    }).catch(function(err) {";
  html += "      showAlert('Error saving settings: ' + err);";
  html += "    });";
  html += "  });";
  html += "}";

  html += "</script>";

  html += "</div>"; // Close container
  html += getFooter();
  html += "</body></html>";
  return html;
}

#endif // WEB_SYSTEM_HARDWARE_H
