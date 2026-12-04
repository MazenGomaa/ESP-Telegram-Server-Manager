#if defined(ESP8266)
  #include <ESP8266WiFi.h>
  #include <ESPping.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
  #include "ping/ping_sock.h"
  #include "lwip/ip_addr.h"
  #include "lwip/ip4_addr.h"
#endif

#include "pc_ping.h"
#include "watchdog.h"

#if defined(ARDUINO_ARCH_ESP32)
static volatile bool pingSessionDone = false;
static volatile uint32_t pingReplyCount = 0;

static void onPingSuccess(esp_ping_handle_t hdl, void *args) {
  pingReplyCount = pingReplyCount + 1;
}

static void onPingEnd(esp_ping_handle_t hdl, void *args) {
  pingSessionDone = true;
}
#endif

const String pingPc(IPAddress targetIp) {
#if defined(ESP8266)
    bool ret = Ping.ping(targetIp);
#elif defined(ARDUINO_ARCH_ESP32)
    pingReplyCount = 0;
    pingSessionDone = false;

    ip_addr_t target_addr;
    IP_ADDR4(&target_addr, targetIp[0], targetIp[1], targetIp[2], targetIp[3]);

    esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
    config.target_addr = target_addr;
    config.count = 5;

    esp_ping_callbacks_t cbs = {
      .cb_args = nullptr,
      .on_ping_success = onPingSuccess,
      .on_ping_timeout = nullptr,
      .on_ping_end = onPingEnd
    };

    // Starting a session fails when memory or sockets run out, and the
    // handle is then unusable: esp_ping_start() on it would crash.
    esp_ping_handle_t ping = nullptr;
    if (esp_ping_new_session(&config, &cbs, &ping) != ESP_OK || ping == nullptr) {
      return "Ping could not start (out of memory or sockets). Try again later.";
    }
    esp_ping_start(ping);

    unsigned long pingStart = millis();
    while (!pingSessionDone && millis() - pingStart < 10000) {
      feedWatchdog();
      delay(50);
    }

    esp_ping_stop(ping);
    esp_ping_delete_session(ping);

    bool ret = pingReplyCount > 0;
#endif
    String message = "PC is ";
    if (ret) {
      message += "connected";
    } else {
      message += "not connected";
    }
    return message;
}
