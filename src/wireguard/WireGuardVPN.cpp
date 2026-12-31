/*
 * WireGuard implementation for ESP32 Arduino by Kenta Ida (fuga@fugafuga.org)
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Patched for ESP-IDF v5.3+ (Arduino ESP32 Core 3.x) TCPIP core locking
 * Renamed to WireGuardVPN to avoid collision with the external WireGuard-ESP32 library
 */
#include "WireGuardVPN.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"

#include "lwip/err.h"
#include "lwip/sys.h"
#include "lwip/ip.h"
#include "lwip/netdb.h"
#include "lwip/tcpip.h"

#include "esp32-hal-log.h"

#include "esp_netif.h"
#include "esp_netif_net_stack.h"

extern "C" {
#include "wireguardif.h"
#include "wireguard-platform.h"
}

// Wireguard instance
static struct netif wg_netif_struct = {0};
static struct netif *wg_netif = NULL;
static struct netif *previous_default_netif = NULL;
static uint8_t wireguard_peer_index = WIREGUARDIF_INVALID_INDEX;

#define TAG "[WireGuard] "

bool WireGuardVPN::begin(const IPAddress& localIP, const char* privateKey, const char* remotePeerAddress, const char* remotePeerPublicKey, uint16_t remotePeerPort, const char* dns, const char* allowedIps) {
	struct wireguardif_init_data wg;
	struct wireguardif_peer peer;
	ip_addr_t ipaddr = IPADDR4_INIT(static_cast<uint32_t>(localIP));
	ip_addr_t netmask = IPADDR4_INIT_BYTES(255, 255, 255, 255);
	ip_addr_t gateway = IPADDR4_INIT_BYTES(0, 0, 0, 0);

	this->_error = "";
	assert(privateKey != NULL);
	assert(remotePeerAddress != NULL);
	assert(remotePeerPublicKey != NULL);
	assert(remotePeerPort != 0);

	// Setup the WireGuard device structure
	wg.private_key = privateKey;
    wg.listen_port = remotePeerPort;

	wg.bind_netif = NULL;

	// Initialise the first WireGuard peer structure
	wireguardif_peer_init(&peer);
	// If we know the endpoint's address can add here
	bool success_get_endpoint_ip = false;
    for(int retry = 0; retry < 5; retry++) {
        ip_addr_t endpoint_ip = IPADDR4_INIT_BYTES(0, 0, 0, 0);
        struct addrinfo *res = NULL;
        struct addrinfo hint;
        memset(&hint, 0, sizeof(hint));
        memset(&endpoint_ip, 0, sizeof(endpoint_ip));
        if( lwip_getaddrinfo(remotePeerAddress, NULL, &hint, &res) != 0 ) {
			vTaskDelay(pdMS_TO_TICKS(2000));
			continue;
		}
		success_get_endpoint_ip = true;
        struct in_addr addr4 = ((struct sockaddr_in *) (res->ai_addr))->sin_addr;
        inet_addr_to_ip4addr(ip_2_ip4(&endpoint_ip), &addr4);
        lwip_freeaddrinfo(res);

        peer.endpoint_ip = endpoint_ip;
        log_i(TAG "%s is %3d.%3d.%3d.%3d"
			, remotePeerAddress
            , (endpoint_ip.u_addr.ip4.addr >>  0) & 0xff
            , (endpoint_ip.u_addr.ip4.addr >>  8) & 0xff
            , (endpoint_ip.u_addr.ip4.addr >> 16) & 0xff
            , (endpoint_ip.u_addr.ip4.addr >> 24) & 0xff
            );
		break;
    }
	if( !success_get_endpoint_ip  ) {
		log_e(TAG "failed to get endpoint ip.");
		this->_error = "Server address not found";
		return false;
	}

	// Register the new WireGuard network interface with lwIP
	// TCPIP core locking required on ESP-IDF v5.3+
	LOCK_TCPIP_CORE();
	wg_netif = netif_add(&wg_netif_struct, ip_2_ip4(&ipaddr), ip_2_ip4(&netmask), ip_2_ip4(&gateway), &wg, &wireguardif_init, &ip_input);
	UNLOCK_TCPIP_CORE();

	if( wg_netif == nullptr ) {
		log_e(TAG "failed to initialize WG netif.");
		this->_error = "Check the private key";
		return false;
	}

	// Mark the interface as administratively up, link up flag is set automatically when peer connects
	LOCK_TCPIP_CORE();
	netif_set_up(wg_netif);
	UNLOCK_TCPIP_CORE();

	peer.public_key = remotePeerPublicKey;
	peer.preshared_key = NULL;
	// Allow all IPs through tunnel
	// Parse allowed IPs (e.g., "0.0.0.0/0" or "10.0.0.0/24")
	if (allowedIps && strlen(allowedIps) > 0) {
		char allowedIpStr[32] = {0};
		strncpy(allowedIpStr, allowedIps, sizeof(allowedIpStr)-1);
		char* slash = strchr(allowedIpStr, '/');
		uint8_t mask = 32;
		if (slash) {
			*slash = '\0';
			mask = atoi(slash+1);
		}
		ip_addr_t allowed_ip;
		if (ipaddr_aton(allowedIpStr, &allowed_ip)) {
			peer.allowed_ip = allowed_ip;
			ip_2_ip4(&peer.allowed_mask)->addr = htonl(mask == 0 ? 0 : (0xFFFFFFFF << (32 - mask)));
		} else {
			// fallback to 0.0.0.0/0
			peer.allowed_ip = IPADDR4_INIT_BYTES(0,0,0,0);
			peer.allowed_mask = IPADDR4_INIT_BYTES(0,0,0,0);
		}
	} else {
		peer.allowed_ip = IPADDR4_INIT_BYTES(0,0,0,0);
		peer.allowed_mask = IPADDR4_INIT_BYTES(0,0,0,0);
	}

	// Set DNS if provided (user must handle actual DNS config elsewhere if needed)
	// Example: store or log for user code to use
	if (dns && strlen(dns) > 0) {
		ESP_LOGI(TAG, "WireGuard DNS: %s", dns);
	}

	peer.endport_port = remotePeerPort;

    // Initialize the platform
    wireguard_platform_init();

	// Register the new WireGuard peer with the network interface
	LOCK_TCPIP_CORE();
	wireguardif_add_peer(wg_netif, &peer, &wireguard_peer_index);
	UNLOCK_TCPIP_CORE();

	this->_is_initialized = true;
	if (wireguard_peer_index == WIREGUARDIF_INVALID_INDEX) {
		this->end();
		this->_error = "Check the public key";
		return false;
	}

	if (!ip_addr_isany(&peer.endpoint_ip)) {
		// Start outbound connection to peer
        log_i(TAG "connecting wireguard...");
		LOCK_TCPIP_CORE();
		wireguardif_connect(wg_netif, wireguard_peer_index);
		UNLOCK_TCPIP_CORE();
	}

	return true;
}

bool WireGuardVPN::answers() const {
	if( !this->_is_initialized ) return false;
	LOCK_TCPIP_CORE();
	bool up = wireguardif_peer_is_up(wg_netif, wireguard_peer_index, NULL, NULL) == ERR_OK;
	UNLOCK_TCPIP_CORE();
	return up;
}

bool WireGuardVPN::hasRoute() const {
	return this->_is_initialized && netif_default == wg_netif;
}

void WireGuardVPN::useRoute() {
	if( !this->_is_initialized ) return;
	LOCK_TCPIP_CORE();
	if( netif_default != wg_netif ) {
		// Save the current default interface for restoring when shutting down the WG interface.
		previous_default_netif = netif_default;
		// Set default interface to WG device.
		netif_set_default(wg_netif);
	}
	UNLOCK_TCPIP_CORE();
}

void WireGuardVPN::end() {
	if( !this->_is_initialized ) return;

	// Wi-Fi or Ethernet, whichever the system uses now: that can be another one than when the tunnel opened
	char name[NETIF_NAMESIZE] = {0};
	esp_netif_t *now = esp_netif_get_default_netif();
	if( now == NULL || esp_netif_get_netif_impl_name(now, name) != ESP_OK ) name[0] = 0;

	LOCK_TCPIP_CORE();
	// Restore the default interface.
	if( netif_default == wg_netif ) {
		struct netif *back = name[0] ? netif_find(name) : NULL;
		netif_set_default(back ? back : previous_default_netif);
	}
	previous_default_netif = nullptr;
	// Disconnect the WG interface.
	wireguardif_disconnect(wg_netif, wireguard_peer_index);
	// Remove peer from the WG interface
	wireguardif_remove_peer(wg_netif, wireguard_peer_index);
	wireguard_peer_index = WIREGUARDIF_INVALID_INDEX;
	// Shutdown the wireguard interface.
	wireguardif_shutdown(wg_netif);
	// Remove the WG interface;
	netif_remove(wg_netif);
	UNLOCK_TCPIP_CORE();

	wg_netif = nullptr;
	this->_is_initialized = false;
}
