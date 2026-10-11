#pragma once

#include <cstdint>
#include <string>

// Power channels: up to NUM_CHANNELS relay + sense-line pairs. How each
// channel is wired is fixed at compile time (config.h); the only thing that
// changes at run time is whether a supply relay is on or off.
//
// All behaviour is decided here; pins, time and storage are reached through
// two small interfaces so the same code runs on the boards and in the native
// tests.
//
// Channel numbers in this API are 1-based, as the user types them.

namespace core {

const int NUM_CHANNELS = 5;             // the most a board can have; a board may use fewer
const unsigned long PULSE_MS = 500;      // short press of a power button
const unsigned long HARD_OFF_MS = 5000;  // long press that forces a machine off
const unsigned long COOLDOWN_MS = 5000;  // minimum gap between relay actions on one channel

enum class Wiring : uint8_t {
  Button,  // relay is across a machine's power button: commands press it
  Supply,  // relay switches the supply itself: commands set it and it stays
};

// For `relay`: the GPIO level that energises the relay.
// For `sense`: the GPIO level that means "powered on".
// None: this channel has no relay / no sense line.
enum class Level : uint8_t { None, Low, High };

struct ChannelConfig {
  Wiring wiring;
  Level relay;
  Level sense;
  bool nc;  // Supply only: load is on the normally-closed contact, so an idle relay means ON
};

class IChannelIo {
 public:
  virtual ~IChannelIo() {}
  virtual void driveRelay(int ch, bool high) = 0;        // output at this level
  virtual void configureSense(int ch, bool pullUp) = 0;  // input with pull-up, else pull-down
  virtual bool readSense(int ch) = 0;                    // true = HIGH
  virtual void wait(unsigned long ms) = 0;               // must keep the watchdog fed
  virtual unsigned long now() = 0;                       // milliseconds, may wrap
};

// Remembers, per supply channel, whether its relay is energised.
class IChannelStore {
 public:
  virtual ~IChannelStore() {}
  virtual bool load(int ch, bool &energised) = 0;  // false if nothing usable is stored
  virtual bool save(int ch, bool energised) = 0;
};

enum class Result {
  Ok,
  OkNotSaved,  // done, but the new state could not be written to storage
  InvalidChannel,
  NoRelay,     // this channel has no relay
  NoSense,     // needs a sense line to be safe, and there is none
  Cooldown,    // too soon after the previous relay action
  AlreadyOn,
  AlreadyOff,
};

class Channels {
 public:
  // `config` holds `count` entries, for channels 1 to `count`.
  Channels(IChannelIo &io, IChannelStore &store, const ChannelConfig *config, int count = NUM_CHANNELS);

  // Drives every relay pin to its correct level: button relays released,
  // supply relays as last saved. Call first thing at boot. Missing or
  // unreadable saved state means "relay idle".
  void begin();

  int count() const { return count_; }
  bool validChannel(int ch) const { return ch >= 1 && ch <= count_; }

  // Button: press only if the sense line shows the machine is not already in
  // that state. Supply: set the relay and keep it.
  Result setPower(int ch, bool on);
  // Button: short press, whatever the current state. Supply: flip the relay.
  Result toggle(int ch);
  // Button: hold the button for HARD_OFF_MS (skipped if the sense line
  // already reads off). Supply: same as setPower(ch, false).
  Result hardOff(int ch);

  const ChannelConfig &config(int ch) const { return cfg_[ch - 1]; }
  bool isSupply(int ch) const { return cfg_[ch - 1].wiring == Wiring::Supply; }
  bool hasRelay(int ch) const { return cfg_[ch - 1].relay != Level::None; }
  bool hasSense(int ch) const { return cfg_[ch - 1].sense != Level::None; }
  bool sensedOn(int ch);           // meaningful only if hasSense(ch)
  bool commandedOn(int ch) const;  // meaningful only for a supply channel with a relay

  // "supply" / "button", plus what is missing (plain text, HTML-safe).
  std::string describeConfig(int ch) const;
  // "ON", "OFF", "no sense line", "relay ON, sense reads OFF", ...
  std::string describeState(int ch);

 private:
  IChannelIo &io_;
  IChannelStore &store_;
  int count_;
  ChannelConfig cfg_[NUM_CHANNELS];
  bool energised_[NUM_CHANNELS];
  bool acted_[NUM_CHANNELS];
  unsigned long lastAction_[NUM_CHANNELS];

  bool inCooldown(int i);
  void markAction(int i);
  void applyRelayPin(int i);
  void press(int i, unsigned long ms);
  Result setSupply(int i, bool energised);
};

// Parses "1".."<count>". Returns false for anything else, including "", "0",
// a number above count, "1a" and " 1".
bool parseChannelNumber(const std::string &text, int &chOut, int count = NUM_CHANNELS);

// User-facing sentence for a Result (plain text, HTML-safe).
std::string resultMessage(Result r);

}  // namespace core
