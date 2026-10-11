#include "core/channels.h"

namespace core {

Channels::Channels(IChannelIo &io, IChannelStore &store, const ChannelConfig *config, int count)
    : io_(io), store_(store), count_(count < 0 ? 0 : (count > NUM_CHANNELS ? NUM_CHANNELS : count)) {
  for (int i = 0; i < NUM_CHANNELS; i++) {
    // Slots past `count` are never reachable; give them a harmless config.
    cfg_[i] = i < count_ ? config[i] : ChannelConfig{Wiring::Button, Level::None, Level::None, false};
    energised_[i] = false;
    acted_[i] = false;
    lastAction_[i] = 0;
  }
}

void Channels::begin() {
  for (int i = 0; i < count_; i++) {
    bool energised = false;
    // Only a supply relay may come up energised; a button relay never does.
    if (cfg_[i].wiring == Wiring::Supply && cfg_[i].relay != Level::None) {
      if (!store_.load(i + 1, energised)) energised = false;
    }
    energised_[i] = energised;
    applyRelayPin(i);

    if (cfg_[i].sense != Level::None) {
      // Active-low lines idle high through a pull-up; active-high lines idle low.
      io_.configureSense(i + 1, cfg_[i].sense == Level::Low);
    }
  }
}

void Channels::applyRelayPin(int i) {
  if (cfg_[i].relay == Level::None) return;
  bool activeHigh = cfg_[i].relay == Level::High;
  io_.driveRelay(i + 1, energised_[i] ? activeHigh : !activeHigh);
}

bool Channels::inCooldown(int i) {
  return acted_[i] && (io_.now() - lastAction_[i]) < COOLDOWN_MS;
}

void Channels::markAction(int i) {
  acted_[i] = true;
  lastAction_[i] = io_.now();
}

// Energise, wait, release. There is deliberately no way out of this function
// between the two pin writes.
void Channels::press(int i, unsigned long ms) {
  energised_[i] = true;
  applyRelayPin(i);
  io_.wait(ms);
  energised_[i] = false;
  applyRelayPin(i);
  markAction(i);
}

Result Channels::setSupply(int i, bool energised) {
  energised_[i] = energised;
  applyRelayPin(i);
  markAction(i);
  return store_.save(i + 1, energised) ? Result::Ok : Result::OkNotSaved;
}

bool Channels::sensedOn(int ch) {
  int i = ch - 1;
  if (cfg_[i].sense == Level::None) return false;
  return io_.readSense(ch) == (cfg_[i].sense == Level::High);
}

bool Channels::commandedOn(int ch) const {
  int i = ch - 1;
  return energised_[i] != cfg_[i].nc;
}

Result Channels::setPower(int ch, bool on) {
  if (!validChannel(ch)) return Result::InvalidChannel;
  int i = ch - 1;
  if (cfg_[i].relay == Level::None) return Result::NoRelay;

  if (cfg_[i].wiring == Wiring::Supply) {
    if (commandedOn(ch) == on) return on ? Result::AlreadyOn : Result::AlreadyOff;
    if (inCooldown(i)) return Result::Cooldown;
    return setSupply(i, on != cfg_[i].nc);
  }

  // Button: a press toggles the machine, so it is only safe when the sense
  // line tells us which way it will go.
  if (cfg_[i].sense == Level::None) return Result::NoSense;
  if (sensedOn(ch) == on) return on ? Result::AlreadyOn : Result::AlreadyOff;
  if (inCooldown(i)) return Result::Cooldown;
  press(i, PULSE_MS);
  return Result::Ok;
}

Result Channels::toggle(int ch) {
  if (!validChannel(ch)) return Result::InvalidChannel;
  int i = ch - 1;
  if (cfg_[i].relay == Level::None) return Result::NoRelay;
  if (inCooldown(i)) return Result::Cooldown;

  if (cfg_[i].wiring == Wiring::Supply) return setSupply(i, !energised_[i]);
  press(i, PULSE_MS);
  return Result::Ok;
}

Result Channels::hardOff(int ch) {
  if (!validChannel(ch)) return Result::InvalidChannel;
  int i = ch - 1;
  if (cfg_[i].wiring == Wiring::Supply) return setPower(ch, false);
  if (cfg_[i].relay == Level::None) return Result::NoRelay;
  // A long press on a machine that is already off would turn it on.
  if (cfg_[i].sense != Level::None && !sensedOn(ch)) return Result::AlreadyOff;
  if (inCooldown(i)) return Result::Cooldown;
  press(i, HARD_OFF_MS);
  return Result::Ok;
}

std::string Channels::describeConfig(int ch) const {
  const ChannelConfig &cfg = cfg_[ch - 1];
  std::string s = cfg.wiring == Wiring::Supply ? "supply" : "button";
  if (cfg.wiring == Wiring::Supply && cfg.nc) s += " (NC)";
  if (cfg.relay == Level::None) s += ", no relay";
  if (cfg.sense == Level::None) s += ", no sense line";
  return s;
}

std::string Channels::describeState(int ch) {
  const ChannelConfig &cfg = cfg_[ch - 1];
  bool relay = cfg.relay != Level::None;
  bool sense = cfg.sense != Level::None;

  if (cfg.wiring == Wiring::Supply && relay) {
    std::string s = std::string("relay ") + (commandedOn(ch) ? "ON" : "OFF");
    if (sense) s += std::string(", sense reads ") + (sensedOn(ch) ? "ON" : "OFF");
    return s;
  }
  if (sense) return sensedOn(ch) ? "ON" : "OFF";
  return relay ? "state unknown" : "not connected";
}

bool parseChannelNumber(const std::string &text, int &chOut, int count) {
  if (count > NUM_CHANNELS) count = NUM_CHANNELS;
  if (text.size() != 1 || text[0] < '1' || text[0] > '0' + count) return false;
  chOut = text[0] - '0';
  return true;
}

std::string resultMessage(Result r) {
  switch (r) {
    case Result::Ok: return "Done.";
    case Result::OkNotSaved: return "Done, but the new state could not be saved to flash.";
    case Result::InvalidChannel: return "No such channel.";
    case Result::NoRelay: return "This channel has no relay.";
    case Result::NoSense:
      return "This channel has no sense line, so its state is unknown. Use /tog to press the button anyway.";
    case Result::Cooldown: return "Too soon after the last action on this channel. Wait a few seconds.";
    case Result::AlreadyOn: return "Already on. Nothing done.";
    case Result::AlreadyOff: return "Already off. Nothing done.";
  }
  return "Unknown result.";
}

}  // namespace core
