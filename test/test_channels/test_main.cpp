#include <unity.h>

#include <string>
#include <vector>

#include "core/channels.h"

using core::Channels;
using core::ChannelConfig;
using core::Level;
using core::Result;
using core::Wiring;

// ---- fakes -----------------------------------------------------------------

struct FakeIo : core::IChannelIo {
  enum PinState { Untouched, DrivenLow, DrivenHigh };
  PinState relay[core::NUM_CHANNELS + 1];
  bool senseHigh[core::NUM_CHANNELS + 1];
  int sensePull[core::NUM_CHANNELS + 1];  // 0 untouched, 1 pull-up, 2 pull-down
  unsigned long clock = 1000;
  std::vector<std::string> log;  // relay writes and waits, in order

  FakeIo() {
    for (int i = 0; i <= core::NUM_CHANNELS; i++) {
      relay[i] = Untouched;
      senseHigh[i] = true;  // pulled up, machine off
      sensePull[i] = 0;
    }
  }
  void driveRelay(int ch, bool high) override {
    relay[ch] = high ? DrivenHigh : DrivenLow;
    log.push_back("r" + std::to_string(ch) + (high ? "H" : "L"));
  }
  void configureSense(int ch, bool pullUp) override { sensePull[ch] = pullUp ? 1 : 2; }
  bool readSense(int ch) override { return senseHigh[ch]; }
  void wait(unsigned long ms) override {
    clock += ms;
    log.push_back("w" + std::to_string(ms));
  }
  unsigned long now() override { return clock; }
};

struct FakeStore : core::IChannelStore {
  bool has[core::NUM_CHANNELS + 1] = {};
  bool energised[core::NUM_CHANNELS + 1] = {};
  bool failSaves = false;

  bool load(int ch, bool &e) override {
    if (!has[ch]) return false;
    e = energised[ch];
    return true;
  }
  bool save(int ch, bool e) override {
    if (failSaves) return false;
    has[ch] = true;
    energised[ch] = e;
    return true;
  }
};

// The ESP32 board: channels 1-3 switch supplies, 4-5 press power buttons.
static const ChannelConfig BOARD[core::NUM_CHANNELS] = {
    {Wiring::Supply, Level::Low, Level::Low, false},
    {Wiring::Supply, Level::Low, Level::Low, false},
    {Wiring::Supply, Level::Low, Level::Low, false},
    {Wiring::Button, Level::Low, Level::Low, false},
    {Wiring::Button, Level::Low, Level::Low, false},
};
static const int SUPPLY = 1;
static const int BUTTON = 4;

// Odd cases: 1 supply on the NC contact, 2 supply active-high without sense,
// 3 sense only, 4 button without sense, 5 button active-high with
// active-high sense.
static const ChannelConfig ODD[core::NUM_CHANNELS] = {
    {Wiring::Supply, Level::Low, Level::Low, true},
    {Wiring::Supply, Level::High, Level::None, false},
    {Wiring::Supply, Level::None, Level::Low, false},
    {Wiring::Button, Level::Low, Level::None, false},
    {Wiring::Button, Level::High, Level::High, false},
};

static FakeIo *io;
static FakeStore *store;

void setUp() {
  io = new FakeIo();
  store = new FakeStore();
}
void tearDown() {
  delete io;
  delete store;
}

static void pastCooldown() { io->clock += core::COOLDOWN_MS; }

// ---- boot ------------------------------------------------------------------

static void test_boot_with_nothing_saved_leaves_every_relay_idle() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  for (int c = 1; c <= core::NUM_CHANNELS; c++) {
    TEST_ASSERT_EQUAL(FakeIo::DrivenHigh, io->relay[c]);  // active-low, idle high
    TEST_ASSERT_EQUAL(1, io->sensePull[c]);               // pull-up
  }
}

static void test_boot_restores_supply_relay_without_releasing_it_first() {
  store->has[2] = true;
  store->energised[2] = true;
  Channels ch(*io, *store, BOARD);
  ch.begin();
  TEST_ASSERT_EQUAL(FakeIo::DrivenLow, io->relay[2]);
  TEST_ASSERT_TRUE(ch.commandedOn(2));
  for (const std::string &e : io->log) {
    TEST_ASSERT_TRUE_MESSAGE(e != "r2H", "relay 2 was released during boot");
  }
}

static void test_boot_never_energises_a_button_relay() {
  store->has[BUTTON] = true;
  store->energised[BUTTON] = true;  // stale, e.g. the channel used to be a supply
  Channels ch(*io, *store, BOARD);
  ch.begin();
  TEST_ASSERT_EQUAL(FakeIo::DrivenHigh, io->relay[BUTTON]);
}

static void test_boot_leaves_missing_pins_alone_and_sets_pulls_by_polarity() {
  Channels ch(*io, *store, ODD);
  ch.begin();
  TEST_ASSERT_EQUAL(FakeIo::Untouched, io->relay[3]);
  TEST_ASSERT_EQUAL(0, io->sensePull[2]);
  TEST_ASSERT_EQUAL(0, io->sensePull[4]);
  TEST_ASSERT_EQUAL(1, io->sensePull[1]);               // active-low: pull-up
  TEST_ASSERT_EQUAL(2, io->sensePull[5]);               // active-high: pull-down
  TEST_ASSERT_EQUAL(FakeIo::DrivenLow, io->relay[2]);   // active-high idles low
  TEST_ASSERT_EQUAL(FakeIo::DrivenLow, io->relay[5]);
}

// ---- button channels -------------------------------------------------------

static void test_button_toggle_presses_and_always_releases() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  io->log.clear();
  TEST_ASSERT_TRUE(ch.toggle(BUTTON) == Result::Ok);
  TEST_ASSERT_EQUAL(3, (int)io->log.size());
  TEST_ASSERT_EQUAL_STRING("r4L", io->log[0].c_str());
  TEST_ASSERT_EQUAL_STRING("w500", io->log[1].c_str());
  TEST_ASSERT_EQUAL_STRING("r4H", io->log[2].c_str());
}

static void test_button_press_uses_configured_polarity() {
  Channels ch(*io, *store, ODD);
  ch.begin();
  io->log.clear();
  ch.toggle(5);
  TEST_ASSERT_EQUAL_STRING("r5H", io->log[0].c_str());
  TEST_ASSERT_EQUAL_STRING("r5L", io->log[2].c_str());
}

static void test_button_press_does_not_touch_other_channels_or_storage() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  io->log.clear();
  ch.toggle(BUTTON);
  for (const std::string &e : io->log) {
    TEST_ASSERT_TRUE(e[0] == 'w' || e[1] == '4');
  }
  TEST_ASSERT_FALSE(store->has[BUTTON]);
}

static void test_button_on_off_press_only_when_sense_disagrees() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  io->senseHigh[BUTTON] = false;  // active-low: machine is on
  io->log.clear();
  TEST_ASSERT_TRUE(ch.setPower(BUTTON, true) == Result::AlreadyOn);
  TEST_ASSERT_EQUAL(0, (int)io->log.size());
  TEST_ASSERT_TRUE(ch.setPower(BUTTON, false) == Result::Ok);
  TEST_ASSERT_EQUAL(3, (int)io->log.size());

  io->senseHigh[BUTTON] = true;  // machine is off
  pastCooldown();
  io->log.clear();
  TEST_ASSERT_TRUE(ch.setPower(BUTTON, false) == Result::AlreadyOff);
  TEST_ASSERT_EQUAL(0, (int)io->log.size());
  TEST_ASSERT_TRUE(ch.setPower(BUTTON, true) == Result::Ok);
}

static void test_button_on_off_honour_active_high_sense() {
  Channels ch(*io, *store, ODD);
  ch.begin();
  io->senseHigh[5] = true;  // active-high: machine is on
  TEST_ASSERT_TRUE(ch.sensedOn(5));
  TEST_ASSERT_TRUE(ch.setPower(5, true) == Result::AlreadyOn);
}

static void test_button_without_sense_refuses_on_off_but_toggles() {
  Channels ch(*io, *store, ODD);
  ch.begin();
  io->log.clear();
  TEST_ASSERT_TRUE(ch.setPower(4, true) == Result::NoSense);
  TEST_ASSERT_TRUE(ch.setPower(4, false) == Result::NoSense);
  TEST_ASSERT_EQUAL(0, (int)io->log.size());
  TEST_ASSERT_TRUE(ch.toggle(4) == Result::Ok);
}

static void test_hard_off_holds_five_seconds() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  io->senseHigh[BUTTON] = false;  // on
  io->log.clear();
  TEST_ASSERT_TRUE(ch.hardOff(BUTTON) == Result::Ok);
  TEST_ASSERT_EQUAL_STRING("r4L", io->log[0].c_str());
  TEST_ASSERT_EQUAL_STRING("w5000", io->log[1].c_str());
  TEST_ASSERT_EQUAL_STRING("r4H", io->log[2].c_str());
}

static void test_hard_off_skipped_when_already_off_but_allowed_without_sense() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  TEST_ASSERT_TRUE(ch.hardOff(BUTTON) == Result::AlreadyOff);

  FakeIo io2;
  Channels odd(io2, *store, ODD);
  odd.begin();
  TEST_ASSERT_TRUE(odd.hardOff(4) == Result::Ok);  // no sense line: nothing to check
}

// ---- supply channels -------------------------------------------------------

static void test_supply_on_off_holds_and_survives_reboot() {
  {
    Channels ch(*io, *store, BOARD);
    ch.begin();
    io->log.clear();
    TEST_ASSERT_TRUE(ch.setPower(SUPPLY, true) == Result::Ok);
    TEST_ASSERT_EQUAL(1, (int)io->log.size());  // one pin write, no pulse
    TEST_ASSERT_EQUAL(FakeIo::DrivenLow, io->relay[SUPPLY]);
    TEST_ASSERT_TRUE(ch.setPower(SUPPLY, true) == Result::AlreadyOn);
  }
  FakeIo io2;
  Channels rebooted(io2, *store, BOARD);
  rebooted.begin();
  TEST_ASSERT_EQUAL(FakeIo::DrivenLow, io2.relay[SUPPLY]);
  TEST_ASSERT_TRUE(rebooted.commandedOn(SUPPLY));

  pastCooldown();
  io2.clock += core::COOLDOWN_MS;
  TEST_ASSERT_TRUE(rebooted.setPower(SUPPLY, false) == Result::Ok);
  TEST_ASSERT_EQUAL(FakeIo::DrivenHigh, io2.relay[SUPPLY]);
  TEST_ASSERT_TRUE(rebooted.setPower(SUPPLY, false) == Result::AlreadyOff);
}

static void test_supply_ignores_sense_when_deciding() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  io->senseHigh[SUPPLY] = false;  // sense says "on" although the relay is off
  TEST_ASSERT_TRUE(ch.setPower(SUPPLY, true) == Result::Ok);
  TEST_ASSERT_EQUAL(FakeIo::DrivenLow, io->relay[SUPPLY]);
}

static void test_supply_toggle_flips() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  TEST_ASSERT_TRUE(ch.toggle(SUPPLY) == Result::Ok);
  TEST_ASSERT_TRUE(ch.commandedOn(SUPPLY));
  pastCooldown();
  TEST_ASSERT_TRUE(ch.toggle(SUPPLY) == Result::Ok);
  TEST_ASSERT_FALSE(ch.commandedOn(SUPPLY));
  TEST_ASSERT_TRUE(store->has[SUPPLY]);
  TEST_ASSERT_FALSE(store->energised[SUPPLY]);
}

static void test_supply_hard_off_is_plain_off() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  ch.setPower(SUPPLY, true);
  pastCooldown();
  io->log.clear();
  TEST_ASSERT_TRUE(ch.hardOff(SUPPLY) == Result::Ok);
  TEST_ASSERT_EQUAL(1, (int)io->log.size());  // no 5 s hold
  TEST_ASSERT_FALSE(ch.commandedOn(SUPPLY));
}

static void test_supply_nc_wiring_means_idle_relay_is_on() {
  Channels ch(*io, *store, ODD);
  ch.begin();
  TEST_ASSERT_EQUAL(FakeIo::DrivenHigh, io->relay[1]);  // relay idle
  TEST_ASSERT_TRUE(ch.commandedOn(1));                  // load is on
  TEST_ASSERT_TRUE(ch.setPower(1, true) == Result::AlreadyOn);
  TEST_ASSERT_TRUE(ch.setPower(1, false) == Result::Ok);
  TEST_ASSERT_EQUAL(FakeIo::DrivenLow, io->relay[1]);   // energised to cut power
  TEST_ASSERT_TRUE(store->energised[1]);
}

static void test_supply_action_reports_when_storage_fails() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  store->failSaves = true;
  TEST_ASSERT_TRUE(ch.setPower(SUPPLY, true) == Result::OkNotSaved);
  TEST_ASSERT_EQUAL(FakeIo::DrivenLow, io->relay[SUPPLY]);  // the action still happened
}

// ---- shared rules ----------------------------------------------------------

static void test_cooldown_refuses_second_action_then_allows() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  TEST_ASSERT_TRUE(ch.toggle(BUTTON) == Result::Ok);
  io->log.clear();
  TEST_ASSERT_TRUE(ch.toggle(BUTTON) == Result::Cooldown);
  TEST_ASSERT_EQUAL(0, (int)io->log.size());
  TEST_ASSERT_TRUE(ch.toggle(5) == Result::Ok);  // other channels are independent
  pastCooldown();
  TEST_ASSERT_TRUE(ch.toggle(BUTTON) == Result::Ok);

  TEST_ASSERT_TRUE(ch.setPower(SUPPLY, true) == Result::Ok);
  TEST_ASSERT_TRUE(ch.setPower(SUPPLY, false) == Result::Cooldown);
  TEST_ASSERT_TRUE(ch.commandedOn(SUPPLY));
}

static void test_cooldown_survives_clock_wraparound() {
  io->clock = 0xFFFFFFFFUL - 1000;
  Channels ch(*io, *store, BOARD);
  ch.begin();
  TEST_ASSERT_TRUE(ch.toggle(BUTTON) == Result::Ok);
  io->clock += 2000;  // wraps past zero where unsigned long is 32-bit
  TEST_ASSERT_TRUE(ch.toggle(BUTTON) == Result::Cooldown);
  pastCooldown();
  TEST_ASSERT_TRUE(ch.toggle(BUTTON) == Result::Ok);
}

static void test_channel_without_relay_refuses_all_actions() {
  Channels ch(*io, *store, ODD);
  ch.begin();
  TEST_ASSERT_TRUE(ch.toggle(3) == Result::NoRelay);
  TEST_ASSERT_TRUE(ch.setPower(3, true) == Result::NoRelay);
  TEST_ASSERT_TRUE(ch.hardOff(3) == Result::NoRelay);
  TEST_ASSERT_EQUAL(FakeIo::Untouched, io->relay[3]);
}

static void test_invalid_channel_numbers() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  TEST_ASSERT_TRUE(ch.toggle(0) == Result::InvalidChannel);
  TEST_ASSERT_TRUE(ch.toggle(6) == Result::InvalidChannel);
  TEST_ASSERT_TRUE(ch.setPower(-1, true) == Result::InvalidChannel);
  TEST_ASSERT_TRUE(ch.hardOff(99) == Result::InvalidChannel);
}

// A board with fewer channels than the maximum (the ESP8266 has four).
static void test_board_with_four_channels() {
  store->has[5] = true;
  store->energised[5] = true;  // must never be read or acted on
  Channels ch(*io, *store, BOARD, 4);
  ch.begin();
  TEST_ASSERT_EQUAL(4, ch.count());
  TEST_ASSERT_EQUAL(FakeIo::DrivenHigh, io->relay[4]);
  TEST_ASSERT_EQUAL(FakeIo::Untouched, io->relay[5]);
  TEST_ASSERT_EQUAL(0, io->sensePull[5]);

  TEST_ASSERT_TRUE(ch.validChannel(4));
  TEST_ASSERT_FALSE(ch.validChannel(5));
  TEST_ASSERT_TRUE(ch.toggle(5) == Result::InvalidChannel);
  TEST_ASSERT_TRUE(ch.setPower(5, true) == Result::InvalidChannel);
  TEST_ASSERT_TRUE(ch.hardOff(5) == Result::InvalidChannel);
  TEST_ASSERT_EQUAL(FakeIo::Untouched, io->relay[5]);

  TEST_ASSERT_TRUE(ch.setPower(1, true) == Result::Ok);
  TEST_ASSERT_TRUE(ch.commandedOn(1));
}

// ---- descriptions ------------------------------------------------------------

static void test_describe_state() {
  Channels ch(*io, *store, BOARD);
  ch.begin();
  io->senseHigh[BUTTON] = false;
  TEST_ASSERT_EQUAL_STRING("ON", ch.describeState(BUTTON).c_str());
  io->senseHigh[BUTTON] = true;
  TEST_ASSERT_EQUAL_STRING("OFF", ch.describeState(BUTTON).c_str());

  TEST_ASSERT_EQUAL_STRING("relay OFF, sense reads OFF", ch.describeState(SUPPLY).c_str());
  ch.setPower(SUPPLY, true);
  io->senseHigh[SUPPLY] = false;
  TEST_ASSERT_EQUAL_STRING("relay ON, sense reads ON", ch.describeState(SUPPLY).c_str());

  FakeIo io2;
  Channels odd(io2, *store, ODD);
  odd.begin();
  TEST_ASSERT_EQUAL_STRING("relay OFF", odd.describeState(2).c_str());
  TEST_ASSERT_EQUAL_STRING("OFF", odd.describeState(3).c_str());  // sense only
  TEST_ASSERT_EQUAL_STRING("state unknown", odd.describeState(4).c_str());
}

static void test_describe_config_and_messages_are_html_safe() {
  Channels ch(*io, *store, ODD);
  ch.begin();
  TEST_ASSERT_EQUAL_STRING("supply (NC)", ch.describeConfig(1).c_str());
  TEST_ASSERT_EQUAL_STRING("supply, no sense line", ch.describeConfig(2).c_str());
  TEST_ASSERT_EQUAL_STRING("supply, no relay", ch.describeConfig(3).c_str());
  TEST_ASSERT_EQUAL_STRING("button, no sense line", ch.describeConfig(4).c_str());
  TEST_ASSERT_EQUAL_STRING("button", ch.describeConfig(5).c_str());

  for (int r = (int)Result::Ok; r <= (int)Result::AlreadyOff; r++) {
    std::string m = core::resultMessage((Result)r);
    TEST_ASSERT_FALSE(m.empty());
    TEST_ASSERT_TRUE(m.find_first_of("<>&") == std::string::npos);
  }
}

static void test_parseChannelNumber() {
  int c = 0;
  TEST_ASSERT_TRUE(core::parseChannelNumber("1", c));
  TEST_ASSERT_EQUAL(1, c);
  TEST_ASSERT_TRUE(core::parseChannelNumber("5", c));
  TEST_ASSERT_EQUAL(5, c);
  TEST_ASSERT_FALSE(core::parseChannelNumber("", c));
  TEST_ASSERT_FALSE(core::parseChannelNumber("0", c));
  TEST_ASSERT_FALSE(core::parseChannelNumber("6", c));
  TEST_ASSERT_FALSE(core::parseChannelNumber("12", c));
  TEST_ASSERT_FALSE(core::parseChannelNumber("1a", c));
  TEST_ASSERT_FALSE(core::parseChannelNumber(" 1", c));
  TEST_ASSERT_FALSE(core::parseChannelNumber("nas", c));

  TEST_ASSERT_TRUE(core::parseChannelNumber("4", c, 4));
  TEST_ASSERT_EQUAL(4, c);
  TEST_ASSERT_FALSE(core::parseChannelNumber("5", c, 4));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_boot_with_nothing_saved_leaves_every_relay_idle);
  RUN_TEST(test_boot_restores_supply_relay_without_releasing_it_first);
  RUN_TEST(test_boot_never_energises_a_button_relay);
  RUN_TEST(test_boot_leaves_missing_pins_alone_and_sets_pulls_by_polarity);
  RUN_TEST(test_button_toggle_presses_and_always_releases);
  RUN_TEST(test_button_press_uses_configured_polarity);
  RUN_TEST(test_button_press_does_not_touch_other_channels_or_storage);
  RUN_TEST(test_button_on_off_press_only_when_sense_disagrees);
  RUN_TEST(test_button_on_off_honour_active_high_sense);
  RUN_TEST(test_button_without_sense_refuses_on_off_but_toggles);
  RUN_TEST(test_hard_off_holds_five_seconds);
  RUN_TEST(test_hard_off_skipped_when_already_off_but_allowed_without_sense);
  RUN_TEST(test_supply_on_off_holds_and_survives_reboot);
  RUN_TEST(test_supply_ignores_sense_when_deciding);
  RUN_TEST(test_supply_toggle_flips);
  RUN_TEST(test_supply_hard_off_is_plain_off);
  RUN_TEST(test_supply_nc_wiring_means_idle_relay_is_on);
  RUN_TEST(test_supply_action_reports_when_storage_fails);
  RUN_TEST(test_cooldown_refuses_second_action_then_allows);
  RUN_TEST(test_cooldown_survives_clock_wraparound);
  RUN_TEST(test_channel_without_relay_refuses_all_actions);
  RUN_TEST(test_invalid_channel_numbers);
  RUN_TEST(test_board_with_four_channels);
  RUN_TEST(test_describe_state);
  RUN_TEST(test_describe_config_and_messages_are_html_safe);
  RUN_TEST(test_parseChannelNumber);
  return UNITY_END();
}
