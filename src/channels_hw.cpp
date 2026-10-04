#if defined(ARDUINO_ARCH_ESP32)

#include <Arduino.h>
#include <Preferences.h>
#include <driver/gpio.h>

#include "channels_hw.h"
#include "config.h"
#include "watchdog.h"

namespace {

class BoardIo : public core::IChannelIo {
 public:
  void driveRelay(int ch, bool high) override {
    int pin = RELAY_PINS[ch - 1];
    if (pin < 0) return;
    // Set the level before enabling the output driver, so the pin never
    // drives the wrong level for an instant.
    gpio_set_level((gpio_num_t)pin, high ? 1 : 0);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, high ? HIGH : LOW);
  }

  void configureSense(int ch, bool pullUp) override {
    int pin = SENSE_PINS[ch - 1];
    if (pin < 0) return;
    pinMode(pin, pullUp ? INPUT_PULLUP : INPUT_PULLDOWN);
  }

  bool readSense(int ch) override {
    int pin = SENSE_PINS[ch - 1];
    if (pin < 0) return false;
    return digitalRead(pin) == HIGH;
  }

  void wait(unsigned long ms) override {
    unsigned long start = millis();
    while (millis() - start < ms) {
      feedWatchdog();
      delay(20);
    }
    feedWatchdog();
  }

  unsigned long now() override { return millis(); }
};

// One byte per supply channel under the "channels" namespace, keys
// "en1".."en5": 1 if the relay is energised.
class NvsStore : public core::IChannelStore {
 public:
  bool load(int ch, bool &energised) override {
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, true)) return false;
    uint8_t value = prefs.getUChar(key(ch).c_str(), UNSET);
    prefs.end();
    if (value > 1) return false;
    energised = value == 1;
    return true;
  }

  bool save(int ch, bool energised) override {
    Preferences prefs;
    if (!prefs.begin(NAMESPACE, false)) return false;
    bool ok = prefs.putUChar(key(ch).c_str(), energised ? 1 : 0) == 1;
    prefs.end();
    return ok;
  }

 private:
  static constexpr const char *NAMESPACE = "channels";
  static const uint8_t UNSET = 0xFF;
  static String key(int ch) { return "en" + String(ch); }
};

BoardIo boardIo;
NvsStore nvsStore;
core::ChannelConfig boardConfig[core::NUM_CHANNELS];
core::Channels *instance = nullptr;

core::Level levelFor(int8_t pin, uint8_t active) {
  if (pin < 0) return core::Level::None;
  return active == ACTIVE_HIGH ? core::Level::High : core::Level::Low;
}

}  // namespace

void setupChannels() {
  for (int i = 0; i < core::NUM_CHANNELS; i++) {
    boardConfig[i].wiring = CHANNEL_WIRING[i] == WIRING_SUPPLY ? core::Wiring::Supply : core::Wiring::Button;
    boardConfig[i].relay = levelFor(RELAY_PINS[i], RELAY_ACTIVE[i]);
    boardConfig[i].sense = levelFor(SENSE_PINS[i], SENSE_ACTIVE[i]);
    boardConfig[i].nc = SUPPLY_NC[i];
  }
  static core::Channels channelsInstance(boardIo, nvsStore, boardConfig);
  instance = &channelsInstance;
  channelsInstance.begin();
}

core::Channels &channels() {
  return *instance;
}

#endif
