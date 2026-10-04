#pragma once

#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <esp_task_wdt.h>
  #include <esp_arduino_version.h>
#endif

#include "config.h"

// ESP32 only: change the task watchdog timeout. No-op on ESP8266, whose
// watchdog period is fixed.
inline void setWatchdogTimeout(unsigned long seconds) {
#if defined(ARDUINO_ARCH_ESP32)
  #if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    esp_task_wdt_config_t wdt_config = {
      .timeout_ms = (uint32_t)(seconds * 1000),
      .idle_core_mask = 0,
      .trigger_panic = true
    };
    esp_task_wdt_reconfigure(&wdt_config);
  #else
    esp_task_wdt_init(seconds, true);
  #endif
#else
  (void)seconds;
#endif
}

// Arms the watchdog with the long boot timeout: setup() contains library
// calls (the TLS connect to Telegram) that block for longer than the run-time
// timeout and can't be fed from outside. Call armRunWatchdog() when setup()
// is done.
inline void initWatchdog() {
#if defined(ESP8266)
  ESP.wdtEnable(WDTO_8S);
#elif defined(ARDUINO_ARCH_ESP32)
  setWatchdogTimeout(WDT_BOOT_TIMEOUT_S);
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

// Tightens the watchdog to the run-time timeout once setup() has finished.
inline void armRunWatchdog() {
  setWatchdogTimeout(WDT_RUN_TIMEOUT_S);
  feedWatchdog();
}
