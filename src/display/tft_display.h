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
 * tft_display.h - Colour TFT display task (boards with BOARD_HAS_TFT, e.g. LilyGO T-Display-S3)
 *
 * Replaces the OLED task on TFT boards. Draws into a framebuffer in PSRAM and sends it to the
 * panel in one go (no flicker). Buttons: button 1 = brightness (short) / CW ID (long) /
 * recovery (3x during the boot screen); button 2 = next screen.
 * Only compiled for TFT boards: eth-elite builds contain none of this code.
 */

#ifndef TFT_DISPLAY_H
#define TFT_DISPLAY_H

#include "include/config.h"

#if BOARD_HAS_TFT
#include <stdint.h>
void initTftTask();
// First thing in setup(): after "Switch off" or an empty battery the modem reset, screen power and button
// pins are still locked (deep sleep), and stay so until they are released.
void tftReleaseSleepPins();
// Short notice on the screen for ms milliseconds (title, a big line, a small line), from any task.
// It shows instead of the normal screen; system messages (updates, reboot) still come first.
// From fernandofatech's CE fork.
void tftNotify(const char *title, const char *line1, const char *line2, uint32_t ms);
// UniversalMesh message for the screen, from any task. is112: red alarm screen until a push (max 2 min),
// over calls. Otherwise (Ch 1 chat): a short notice once no call is on.
void tftMeshMessage(bool is112, const char *ch, const char *from, const char *text);
// Net reminder (system_nets.cpp): shown at once for 10 s, also over a call; after the menu when somebody is in it. ASCII texts;
// startsAt = clock (s), the minutes left count down. Busy = the last one is still waiting or on the screen.
void tftNetReminder(const char *name, const char *when, uint32_t startsAt);
bool tftNetReminderBusy();
// Boot logo (/bootlogo_tft.bin or /bootlogo.bin) changed or removed: the TFT task reads it again;
// preview = show the boot screen for 3 s right away. Any task. From fernandofatech's CE fork.
void tftReloadBootLogo(bool preview);
// Current screen image for the web interface (RGB565, little-endian, row by row), or nullptr if
// the display is not ready. Read-only; may change while it is being read (small tearing is fine).
const uint16_t *tftFramebuffer(int &width, int &height);
// Backlight, same steps as button 1: 0 = full, 1 = mid, 2 = dim, 3 = off. Set from any task: the TFT
// task applies it. tftSetPower(true) restores the last brightness that was not "off".
int  tftGetBrightnessStep();
void tftSetBrightnessStep(int step);
void tftSetPower(bool on);
// Battery (boards with a battery ADC): smoothed voltage, LiPo percentage, USB guess. false = no battery
// or not measured yet. Also published over MQTT (sensor topic) every minute + "battery_low" at 10 %.
bool tftBatteryStatus(float &volts, int &percent, bool &usb);
// Battery calibration (no multimeter needed): learned by itself when unplugged after 3 h or more on
// USB, or started by hand with a full battery and USB unplugged; ~3 min later the factor
// full-cell-voltage / reading is stored per unit (NVS "hwcal", survives a factory reset). State: one of TFT_BATCAL_*; factor = current one (1.0 = none); lastRaw = last attempt's
// average reading; secondsLeft while running.
enum { TFT_BATCAL_IDLE = 0, TFT_BATCAL_RUNNING, TFT_BATCAL_DONE, TFT_BATCAL_REFUSED, TFT_BATCAL_USB };
void tftBatteryCalStart();
void tftBatteryCalReset();
void tftBatteryCalMeter(float volts);       // multimeter reading of the cell, on battery (web, DIY boards)
int  tftBatteryCalState(float &factor, float &lastRaw, int &secondsLeft);
bool tftBatteryCalAuto();                    // the running measurement is the automatic one (after a 3 h charge)
const char *tftBatteryCalSource();          // "none", "by hand", "learned", "measured"
// Input from the web interface, same as the encoder / buttons: "left", "right", "push"
void tftInputEvent(const char *key);
#endif

#endif // TFT_DISPLAY_H
