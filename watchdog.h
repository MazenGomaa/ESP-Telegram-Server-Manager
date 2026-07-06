#pragma once

#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <esp_task_wdt.h>
  #include <esp_arduino_version.h>
#endif

inline void initWatchdog() {
#if defined(ESP8266)
  ESP.wdtEnable(WDTO_8S);       // watchdog timer initialization- set to 8 sec
#elif defined(ARDUINO_ARCH_ESP32)
  #if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    esp_task_wdt_config_t wdt_config = {
      .timeout_ms = 8000,
      .idle_core_mask = 0,
      .trigger_panic = true
    };
    esp_task_wdt_reconfigure(&wdt_config);
  #else
    esp_task_wdt_init(8, true);
  #endif
  esp_task_wdt_add(NULL);
#endif
}

inline void feedWatchdog() {
#if defined(ESP8266)
  ESP.wdtFeed();
#elif defined(ARDUINO_ARCH_ESP32)
  esp_task_wdt_reset();
#endif
}
