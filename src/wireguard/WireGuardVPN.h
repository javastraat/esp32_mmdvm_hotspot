/*
 * WireGuard implementation for ESP32 Arduino by Kenta Ida (fuga@fugafuga.org)
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Renamed to WireGuardVPN to avoid collision with the external WireGuard-ESP32 library
 */
#pragma once
#include <IPAddress.h>

class WireGuardVPN
{
private:
    bool _is_initialized = false;
    const char* _error = "";
public:
    bool begin(const IPAddress& localIP, const char* privateKey, const char* remotePeerAddress, const char* remotePeerPublicKey, uint16_t remotePeerPort, const char* dns, const char* allowedIps);
    void end();
    // Changes for this firmware: begin() leaves the default route alone, see useRoute()
    bool answers() const;            // the server has answered and the keys are fresh
    bool hasRoute() const;           // the internet traffic goes through the tunnel
    void useRoute();                 // from now on it does; end() gives the route back
    const char* error() const { return this->_error; }   // why begin() returned false
    bool is_initialized() const { return this->_is_initialized; }
};
