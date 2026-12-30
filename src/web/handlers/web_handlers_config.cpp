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
 * web_handlers_config.cpp - Configuration Export & Import Routes
 *
 * Reads and writes ALL keys from the 'mmdvm' NVS namespace directly via the
 * ESP-IDF iterator, so no maintenance is needed when new settings are added.
 * The active mode and the settings of the YSF, D-Star, M17, P25, NXDN and cross
 * modes have a namespace of their own (MODE_NVS): they come after it.
 *
 * Export format:  key:type=value   (one per line, lines starting with # are comments)
 * Mode settings:  #@namespace key:type=value   (older firmware reads these lines as comments and skips them)
 * Supported types: u8, i8, u16, i16, u32, i32, u64, i64, str
 *
 * Routes:
 *   /api/export-config  - dump all NVS settings as key:type=value text (attachment download)
 *   /api/import-config  - parse key:type=value text and write directly to NVS
 */

#include "src/web/handlers/web_handlers_config.h"
#include "src/system/system_webserver.h"   // extern WebServer server
#include "src/system/system_logger.h"      // addLogMessage()
#include "src/mmdvm/mmdvm_mode.h"          // mmdvmActiveMode

#include <vector>
#include <algorithm>

extern "C" {
#include <nvs_flash.h>
#include <nvs.h>
}

extern void loadSettings();

// Namespaces of the mode settings. The active mode is "active" in "mmode".
static const char *const MODE_NVS[] = {"mmode", "ysf", "dstar", "m17", "p25", "nxdn", "xmode"};
static const int MODE_NVS_COUNT = sizeof(MODE_NVS) / sizeof(MODE_NVS[0]);

// All keys of one namespace as sorted "<prefix>key:type=value" lines. False = it does not exist (never saved)
static bool readNamespace(const char *ns, const String &prefix, std::vector<String> &lines)
{
    nvs_handle_t handle;
    if (nvs_open(ns, NVS_READONLY, &handle) != ESP_OK) return false;

    nvs_iterator_t it = NULL;
    esp_err_t err = nvs_entry_find("nvs", ns, NVS_TYPE_ANY, &it);

    while (err == ESP_OK) {
        nvs_entry_info_t info;
        nvs_entry_info(it, &info);

        String typeName;
        String value;
        bool skip = false;

        switch (info.type) {
            case NVS_TYPE_U8: {
                uint8_t v = 0; nvs_get_u8(handle, info.key, &v);
                typeName = "u8"; value = String(v); break;
            }
            case NVS_TYPE_I8: {
                int8_t v = 0; nvs_get_i8(handle, info.key, &v);
                typeName = "i8"; value = String(v); break;
            }
            case NVS_TYPE_U16: {
                uint16_t v = 0; nvs_get_u16(handle, info.key, &v);
                typeName = "u16"; value = String(v); break;
            }
            case NVS_TYPE_I16: {
                int16_t v = 0; nvs_get_i16(handle, info.key, &v);
                typeName = "i16"; value = String(v); break;
            }
            case NVS_TYPE_U32: {
                uint32_t v = 0; nvs_get_u32(handle, info.key, &v);
                typeName = "u32"; value = String(v); break;
            }
            case NVS_TYPE_I32: {
                int32_t v = 0; nvs_get_i32(handle, info.key, &v);
                typeName = "i32"; value = String(v); break;
            }
            case NVS_TYPE_U64: {
                uint64_t v = 0; nvs_get_u64(handle, info.key, &v);
                char buf[21]; snprintf(buf, sizeof(buf), "%llu", (unsigned long long)v);
                typeName = "u64"; value = String(buf); break;
            }
            case NVS_TYPE_I64: {
                int64_t v = 0; nvs_get_i64(handle, info.key, &v);
                char buf[22]; snprintf(buf, sizeof(buf), "%lld", (long long)v);
                typeName = "i64"; value = String(buf); break;
            }
            case NVS_TYPE_STR: {
                size_t len = 0;
                nvs_get_str(handle, info.key, NULL, &len);
                if (len > 0) {
                    char* buf = (char*)malloc(len);
                    if (buf) {
                        nvs_get_str(handle, info.key, buf, &len);
                        value = String(buf);
                        free(buf);
                    }
                }
                typeName = "str"; break;
            }
            default:
                skip = true; break;  // Skip BLOBs and unknown types
        }

        if (!skip) {
            lines.push_back(prefix + info.key + ":" + typeName + "=" + value);
        }
        err = nvs_entry_next(&it);
    }
    nvs_release_iterator(it);
    nvs_close(handle);

    std::sort(lines.begin(), lines.end(), [](const String& a, const String& b) {
        return a.compareTo(b) < 0;
    });
    return true;
}

// ---------------------------------------------------------------------------
// generateConfigString() — dump all 'mmdvm' NVS keys as key:type=value text, then the mode settings.
// Shared by the export-config HTTP route and the snapshot-save handler.
// ---------------------------------------------------------------------------
String generateConfigString()
{
    String config = "# ESP32 MMDVM Configuration Export\n";
    config += "# Generated: " + String(millis() / 1000) + "s uptime\n";
    config += "# Format: key:type=value  (types: u8 i8 u16 i16 u32 i32 u64 i64 str)\n\n";

    std::vector<String> lines;
    if (!readNamespace("mmdvm", "", lines)) {
        config += "# ERROR: Could not open NVS namespace\n";
        return config;
    }
    for (const auto& line : lines) config += line + "\n";
    size_t total = lines.size();

    config += "\n# Active mode and mode settings (#@namespace key:type=value)\n";
    for (const char *ns : MODE_NVS) {
        lines.clear();
        readNamespace(ns, String("#@") + ns + " ", lines);
        // the mode was never switched on this hotspot: write down the one it runs
        if (!strcmp(ns, "mmode") && lines.empty()) lines.push_back("#@mmode active:u8=" + String(mmdvmActiveMode));
        for (const auto& line : lines) config += line + "\n";
        total += lines.size();
    }
    config += "\n# Total: " + String(total) + " keys\n";
    return config;
}

// ---------------------------------------------------------------------------
// applyConfigString() — parse key:type=value and write directly to NVS. The mode settings (#@ lines) are
// used after a restart; a file without them (older firmware) leaves them as they are.
// Returns the number of keys written. Calls loadSettings() to sync globals.
// Shared by the import-config HTTP route and the snapshot-load handler.
// ---------------------------------------------------------------------------
// Device settings and favourites: kept as they are when a snapshot is loaded from the knob menu (radioOnly)
bool configKeyIsDevice(const String& key)
{
    static const char *const PREFIX[] = {"wifi_", "web_", "eth_", "wg_", "ota_", "mqtt_", "mq_", "mdns_",
                                         "dns_fb_", "ntp_", "oled_", "tft_", "i2c_", "spi_", "sd_", "sdcard_", "enc_"};
    static const char *const EXACT[] = {"button_pin", "led_pin", "mmdvm_rst", "mmdvm_boot", "mmdvm_rx", "mmdvm_tx",
                                        "mmdvm_wakeup", "mmdvm_baud", "initialized", "hs_height", "pwr_mode",
                                        "fw_banner", "fw_chk_h", "dmr_favs", "watchlist", "nets",
                                        "quiet_hours", "bands"};
    for (const char *p : PREFIX) if (key.startsWith(p)) return true;
    for (const char *e : EXACT) if (key == e) return true;
    return false;
}

int applyConfigString(const String& body, bool radioOnly)
{
    nvs_handle_t mainHandle, modeHandle[MODE_NVS_COUNT];
    bool modeOpen[MODE_NVS_COUNT] = {};
    if (nvs_open("mmdvm", NVS_READWRITE, &mainHandle) != ESP_OK) return 0;

    int imported = 0;
    int lineStart = 0;

    while (lineStart < (int)body.length()) {
        int lineEnd = body.indexOf('\n', lineStart);
        if (lineEnd == -1) lineEnd = body.length();

        String line = body.substring(lineStart, lineEnd);
        line.trim();
        lineStart = lineEnd + 1;

        int mode = -1;                                         // index in MODE_NVS
        if (line.startsWith("#@")) {
            int sp = line.indexOf(' ');
            String ns = sp > 0 ? line.substring(2, sp) : String("");
            for (int i = 0; i < MODE_NVS_COUNT; i++) if (ns == MODE_NVS[i]) mode = i;
            if (mode < 0) continue;                            // unknown, from newer firmware
            line = line.substring(sp + 1);
        }
        if (line.length() == 0 || line.startsWith("#")) continue;

        int eq = line.indexOf('=');
        if (eq <= 0) continue;

        String keyType = line.substring(0, eq);
        String val = line.substring(eq + 1);
        keyType.trim();

        // Expect key:type — skip lines without a type annotation
        int colon = keyType.indexOf(':');
        if (colon <= 0) continue;

        String key = keyType.substring(0, colon);
        String typeName = keyType.substring(colon + 1);

        if (key.length() == 0 || key.length() > 15) continue;  // NVS key max 15 chars
        if (radioOnly && (mode < 0 ? configKeyIsDevice(key) : key == "favs" || key == "fcsfavs")) continue;

        if (mode >= 0 && !modeOpen[mode]) {
            if (nvs_open(MODE_NVS[mode], NVS_READWRITE, &modeHandle[mode]) != ESP_OK) continue;
            modeOpen[mode] = true;
        }
        nvs_handle_t handle = mode < 0 ? mainHandle : modeHandle[mode];

        esp_err_t err = ESP_FAIL;
        if      (typeName == "u8")  err = nvs_set_u8 (handle, key.c_str(), (uint8_t) val.toInt());
        else if (typeName == "i8")  err = nvs_set_i8 (handle, key.c_str(), (int8_t)  val.toInt());
        else if (typeName == "u16") err = nvs_set_u16(handle, key.c_str(), (uint16_t)val.toInt());
        else if (typeName == "i16") err = nvs_set_i16(handle, key.c_str(), (int16_t) val.toInt());
        else if (typeName == "u32") err = nvs_set_u32(handle, key.c_str(), (uint32_t)strtoul(val.c_str(), NULL, 10));
        else if (typeName == "i32") err = nvs_set_i32(handle, key.c_str(), (int32_t) strtol (val.c_str(), NULL, 10));
        else if (typeName == "u64") err = nvs_set_u64(handle, key.c_str(), (uint64_t)strtoull(val.c_str(), NULL, 10));
        else if (typeName == "i64") err = nvs_set_i64(handle, key.c_str(), (int64_t) strtoll (val.c_str(), NULL, 10));
        else if (typeName == "str") err = nvs_set_str(handle, key.c_str(), val.c_str());
        else continue;  // Unknown type — skip

        if (err == ESP_OK) imported++;
    }

    nvs_commit(mainHandle);
    nvs_close(mainHandle);
    for (int i = 0; i < MODE_NVS_COUNT; i++) if (modeOpen[i]) { nvs_commit(modeHandle[i]); nvs_close(modeHandle[i]); }

    loadSettings();  // Refresh all runtime globals from the updated NVS

    return imported;
}

// ---------------------------------------------------------------------------
// registerConfigRoutes() — thin HTTP wrappers that delegate to the helpers.
// ---------------------------------------------------------------------------
void registerConfigRoutes()
{
    server.on("/api/export-config", HTTP_GET, []() {
        String config = generateConfigString();
        server.sendHeader("Content-Disposition", "attachment; filename=mmdvm-config.txt");
        server.send(200, "text/plain", config);
    });

    server.on("/api/import-config", HTTP_POST, []() {
        String body = server.arg("plain");
        if (body.length() == 0) {
            server.send(400, "text/plain", "ERROR: No configuration data received");
            return;
        }
        int imported = applyConfigString(body);
        addLogMessage("[System] Configuration imported: " + String(imported) + " settings applied");
        server.send(200, "text/plain", "Configuration imported: " + String(imported) + " settings applied. Restart to use the mode settings.");
    });
}
