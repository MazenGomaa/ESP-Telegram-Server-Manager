#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include <string>
#include <vector>

#include "core/text.h"

#include "commands.h"
#include "telegram_bot.h"
#include "send_wol.h"
#include "pc_ping.h"
#include "external_ip.h"
#include "uptime.h"
#include "ota.h"
#include "watchdog.h"
#include "secrets.h"
#include "config.h"
#include "core/channels.h"
#include "channels_hw.h"

#if defined(ARDUINO_ARCH_ESP32)
#include "devices.h"
#include "arp.h"
#include "scan.h"
#elif defined(ESP8266)
#include <user_interface.h>
#endif

#if defined(CONFIG_IDF_TARGET_ESP32C3)
  #define BOARD_NAME "ESP32-C3"
#elif defined(ARDUINO_ARCH_ESP32)
  #define BOARD_NAME "ESP32"
#else
  #define BOARD_NAME "ESP8266"
#endif

static String htmlEscape(const String &in) {
  return String(core::htmlEscape(in.c_str()).c_str());
}

// Help text for one topic, or every topic when topic is "". Returns "" for
// an unknown topic.
static String helpText(const String &topic) {
  String text = "";
#if defined(ARDUINO_ARCH_ESP32)
  bool all = topic == "";
  if (all || topic == "power") {
    text += "<b>Power</b> (target = channel 1-5 or a bound device name; without one, the selected device)\n";
    text += "/pwstat [target] - Power state of all channels, or one\n";
    text += "/on [target] - Turn on\n";
    text += "/off [target] - Turn off\n";
    text += "/off -f &lt;target&gt; - Hard power-off: hold the power button 5 seconds\n";
    text += "/tog [target] - Press the power button / flip the supply relay\n";
    text += "/bind &lt;name&gt; &lt;1-5&gt; - Attach a saved device to a channel\n";
    text += "/unbind &lt;name&gt; - Detach it\n\n";
  }
  if (all || topic == "net") {
    text += "<b>Net</b> (act on the selected device)\n";
    text += "/wol - Send a Wake-on-LAN packet\n";
    text += "/ping - Check whether it answers on the network\n";
    text += "/extip - External IP of this network\n\n";
  }
  if (all || topic == "devices") {
    text += "<b>Devices</b>\n";
    text += "/scan [start] [end] - Scan the network (default 1-50)\n";
    text += "/add &lt;name&gt; &lt;ip, mac or #n&gt; - Save a device; #n is a row of the last scan\n";
    text += "/devices - List saved devices\n";
    text += "/remove &lt;name&gt; - Delete a saved device\n";
    text += "/select &lt;name&gt; - Choose the default target\n\n";
  }
  if (all || topic == "esp") {
    text += "<b>ESP</b>\n";
    text += "/uptime - Time since boot\n";
    text += "/version - Firmware build and board\n";
    text += "/alive - Check the bot is running\n";
    text += "/ledon, /ledoff - Onboard LED\n";
    text += "/ota - Allow a firmware update for 5 minutes\n";
    text += "/restart - Restart the ESP\n\n";
  }
  if (all) text += "One topic only: /help power, /help net, /help devices, /help esp";
#else
  if (topic != "") return text;
  String n = "&lt;1-" + String(CHANNEL_COUNT) + "&gt;";
  text += "/pwstat - Power state of all channels\n";
  text += "/on " + n + " - Turn a channel on\n";
  text += "/off " + n + " - Turn it off\n";
  text += "/off -f " + n + " - Hard power-off: hold the power button 5 seconds\n";
  text += "/tog " + n + " - Press the power button / flip the supply relay\n";
  text += "/wol - Send a Wake-on-LAN packet\n";
  text += "/ping - Check the PC's network status\n";
  text += "/extip - External IP of this network\n";
  text += "/uptime - Time since boot\n";
  text += "/version - Firmware build and board\n";
  text += "/alive - Check the bot is running\n";
  text += "/ledon, /ledoff - Onboard LED\n";
  text += "/ota - Allow a firmware update for 5 minutes\n";
  text += "/restart - Restart the ESP";
#endif
  return text;
}

static String toString(const std::string &s) {
  return String(s.c_str());
}

// Why the chip last restarted, in words, for /version. The reason is only
// known for the most recent boot.
static const char *resetReasonText() {
#if defined(ARDUINO_ARCH_ESP32)
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power-on or reset button";
    case ESP_RST_SW: return "software restart (/restart, OTA, or the 10-hour restart)";
    case ESP_RST_PANIC: return "crash";
    case ESP_RST_INT_WDT: return "interrupt watchdog";
    case ESP_RST_TASK_WDT: return "watchdog (the loop was stuck)";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout (supply voltage dipped)";
    case ESP_RST_DEEPSLEEP: return "wake from deep sleep";
    case ESP_RST_EXT: return "external reset pin";
    default: return "other (USB or flashing)";
  }
#else
  switch (ESP.getResetInfoPtr()->reason) {
    case REASON_DEFAULT_RST: return "power-on";
    case REASON_WDT_RST: return "hardware watchdog";
    case REASON_EXCEPTION_RST: return "crash";
    case REASON_SOFT_WDT_RST: return "watchdog (the loop was stuck)";
    case REASON_SOFT_RESTART: return "software restart (/restart, OTA, or the 10-hour restart)";
    case REASON_DEEP_SLEEP_AWAKE: return "wake from deep sleep";
    case REASON_EXT_SYS_RST: return "reset button or flashing";
    default: return "unknown";
  }
#endif
}

// Telegram rejects messages over 4096 characters. Long replies are sent in
// several messages, split on line boundaries. They go to the owner directly
// rather than as a reply to a message, because the result of a background
// scan arrives after the command that asked for it has returned.
static void sendLong(const String &text) {
  const unsigned int LIMIT = 3500;
  unsigned int start = 0;
  while (start < text.length()) {
    unsigned int end = text.length();
    if (end - start > LIMIT) {
      int newline = text.lastIndexOf('\n', start + LIMIT);
      end = (newline > (int)start) ? (unsigned int)newline + 1 : start + LIMIT;
    }
    bot.sendTo(MY_ID, text.substring(start, end));
    feedWatchdog();
    start = end;
  }
}

// The ESP8266 has no device registry: there a channel is only ever named by
// its number, and nothing is bound or selected.
static String channelDeviceName(int ch) {
#if defined(ARDUINO_ARCH_ESP32)
  return getChannelDeviceName(ch);
#else
  (void)ch;
  return "";
#endif
}

static String selectedDeviceName() {
#if defined(ARDUINO_ARCH_ESP32)
  return getSelectedDeviceName();
#else
  return "";
#endif
}

// What a power command accepts as its target, for usage messages.
static String targetHint() {
#if defined(ARDUINO_ARCH_ESP32)
  return "channel 1-" + String(CHANNEL_COUNT) + " or device name";
#else
  return "channel 1-" + String(CHANNEL_COUNT);
#endif
}

// "Channel 3" or "Channel 3 (nas)". Device names are validated when saved,
// so they are safe to echo.
static String channelLabel(int ch) {
  String label = "Channel " + String(ch);
  String name = channelDeviceName(ch);
  if (name != "") label += " (" + name + ")";
  return label;
}

// Resolves a target word to a channel: a channel number or, on boards with a
// device registry, the name of a device bound to a channel. On failure,
// replies to the user and returns false.
static bool resolveTarget(TBMessage &msg, const std::string &target, int &ch) {
  if (core::parseChannelNumber(target, ch, CHANNEL_COUNT)) return true;

#if defined(ARDUINO_ARCH_ESP32)
  String name = toString(target);
  int bound = getDeviceChannel(name);
  if (bound < 0) {
    bot.sendMessage(msg, "No channel or saved device named '" + htmlEscape(name) + "'. Channels are 1 to 5.");
    return false;
  }
  if (bound == 0) {
    bot.sendMessage(msg, "'" + htmlEscape(name) + "' has no channel bound. Use /bind " + htmlEscape(name) + " &lt;1-5&gt;.");
    return false;
  }
  ch = bound;
  return true;
#else
  bot.sendMessage(msg, "Channel must be 1 to " + String(CHANNEL_COUNT) + ".");
  return false;
#endif
}

static String channelSummary(int ch) {
  core::Channels &c = channels();
  String label = "Channel " + String(ch);
#if defined(ARDUINO_ARCH_ESP32)
  String name = channelDeviceName(ch);
  if (name == "") {
    label += " (no device)";
  } else {
    label += " (" + name + (name == selectedDeviceName() ? ", selected)" : ")");
  }
#endif
  return label + ": " + toString(c.describeState(ch)) + " | " + toString(c.describeConfig(ch));
}

enum PowerAction { ACTION_TOGGLE, ACTION_ON, ACTION_OFF };

#if defined(ARDUINO_ARCH_ESP32)
// The channel of the device chosen with /select. On failure, replies to the
// user and returns false; it never guesses a channel.
static bool selectedChannel(TBMessage &msg, const String &command, int &ch) {
  String name = getSelectedDeviceName();
  if (name == "") {
    bot.sendMessage(msg, "No device selected. Use " + command + " &lt;channel 1-5 or device name&gt;, or /select a device first.");
    return false;
  }
  int bound = getDeviceChannel(name);
  if (bound <= 0) {
    bot.sendMessage(msg, "The selected device, " + name + ", has no channel bound. Use /bind " + name + " &lt;1-5&gt;, or give a channel number.");
    return false;
  }
  ch = bound;
  return true;
}
#endif

// /on, /off, /tog. An explicit target (channel number or device name) always
// wins; without one they act on the selected device's channel. The ESP8266
// has no devices, so there the channel number is required.
//
// "/off -f" is the hard power-off: on a button channel it holds the power
// button for 5 seconds. It always needs an explicit target.
static void powerCommand(TBMessage &msg, const std::vector<std::string> &args, PowerAction action) {
  String command = toString(args[0]);
  bool force = false;
  std::vector<std::string> targets;
  for (size_t i = 1; i < args.size(); i++) {
    if (args[i] == "-f") force = true;
    else targets.push_back(args[i]);
  }

  if (force && action != ACTION_OFF) {
    bot.sendMessage(msg, "-f only applies to /off (hard power-off).");
    return;
  }
#if defined(ARDUINO_ARCH_ESP32)
  if (targets.size() > 1 || (force && targets.empty())) {
    bot.sendMessage(msg, force ? "Usage: /off -f &lt;" + targetHint() + "&gt;. It never uses the selected device."
                               : "Usage: " + command + " [" + targetHint() + "]");
    return;
  }
#else
  if (targets.size() != 1) {
    bot.sendMessage(msg, "Usage: " + command + (force ? " -f" : "") + " &lt;" + targetHint() + "&gt;");
    return;
  }
#endif

  int ch;
  if (targets.size() == 1) {
    if (!resolveTarget(msg, targets[0], ch)) return;
  } else {
#if defined(ARDUINO_ARCH_ESP32)
    if (!selectedChannel(msg, command, ch)) return;
#else
    return;
#endif
  }

  core::Channels &c = channels();
  String label = channelLabel(ch);
  bool supply = c.isSupply(ch);
  bool hold = force && !supply;

  if (hold && c.hasRelay(ch) && !(c.hasSense(ch) && !c.sensedOn(ch))) {
    bot.sendMessage(msg, label + ": holding the power button for 5 seconds...");
  }

  core::Result result;
  if (action == ACTION_TOGGLE) result = c.toggle(ch);
  else if (action == ACTION_ON) result = c.setPower(ch, true);
  else if (force) result = c.hardOff(ch);
  else result = c.setPower(ch, false);

  String text = label + ": ";
  if (result == core::Result::Ok || result == core::Result::OkNotSaved) {
    if (supply) {
      text += String("relay switched ") + (c.commandedOn(ch) ? "ON" : "OFF") + ".";
    } else if (hold) {
      text += "power button held for 5 seconds.";
    } else {
      text += "power button pressed.";
    }
    if (result == core::Result::OkNotSaved) {
      text += " Warning: the new state could not be saved to flash.";
    }
  } else {
    text += toString(core::resultMessage(result));
  }
  bot.sendMessage(msg, text);
}

static void pwstatCommand(TBMessage &msg, const std::vector<std::string> &args) {
  if (args.size() > 2) {
    bot.sendMessage(msg, "Usage: /pwstat [" + targetHint() + "]");
    return;
  }
  if (args.size() == 2) {
    int ch;
    if (resolveTarget(msg, args[1], ch)) bot.sendMessage(msg, channelSummary(ch));
    return;
  }
  // Two lines per channel, blank line between: the channel and its device,
  // then its state. "relay" is the commanded state of a supply relay; a
  // button relay has no state of its own, so it isn't shown.
  core::Channels &c = channels();
  String selected = selectedDeviceName();
  String all = "";
  for (int ch = 1; ch <= c.count(); ch++) {
    String name = channelDeviceName(ch);
    if (ch > 1) all += "\n";
    all += "<b>" + String(ch) + "</b>";
    if (name != "") {
      all += " " + name;
      if (name == selected) all += " (selected)";
    }
    all += "\n";

    String state = "";
    if (c.isSupply(ch) && c.hasRelay(ch)) {
      state += String("relay ") + (c.commandedOn(ch) ? "<b>ON</b>" : "off");
    }
    if (c.hasSense(ch)) {
      if (state != "") state += ", ";
      state += String("sense ") + (c.sensedOn(ch) ? "<b>ON</b>" : "off");
    }
    if (state == "") state = c.hasRelay(ch) ? "state unknown" : "not connected";
    all += state + "\n";
  }
  sendLong(all);
}

#if defined(ARDUINO_ARCH_ESP32)

// Separator between the fields of a one-line list entry.
// Lists are plain lines, not padded columns: Telegram clients don't all show
// code blocks in a fixed-width font, so padding can't be relied on to align.
static const char *const SEP = " | ";

static const char *const SCAN_BUSY = "A scan is already running. Wait for it to finish.";

// Sends the result of a full scan: a numbered list of what answered. A row
// whose MAC belongs to a saved device also shows that device's name.
static void reportScan(const std::vector<ScanEntry> &found) {
  if (found.empty()) {
    bot.sendTo(MY_ID, "Scan finished: no devices found.");
    return;
  }
  IPAddress me = WiFi.localIP();
  String list = "Found " + String(found.size()) + " on " + String(me[0]) + "." + String(me[1]) + "." + String(me[2]) + ".x\n\n";
  for (size_t i = 0; i < found.size(); i++) {
    list += "<b>" + String(i + 1) + "</b>" + SEP + "." + String(found[i].ip[3]) + SEP + found[i].mac;
    String name = getDeviceNameByMac(found[i].mac);
    if (name != "") list += String(SEP) + "<b>" + name + "</b>";
    list += "\n";
  }
  list += "\nSave one with /add &lt;name&gt; #&lt;number&gt;";
  sendLong(list);
}

// /scan runs in the background: this only starts it. The list is sent when
// the scan ends, and the bot keeps answering other commands meanwhile.
static void scanCommand(TBMessage &msg, const String &text) {
  int startOctet = 1;
  int endOctet = 50;
  if (!core::parseScanRange(text.substring(5).c_str(), startOctet, endOctet)) {
    bot.sendMessage(msg, "Usage: /scan [start] [end] - both between 1 and 254, start not above end");
    return;
  }
  bool started = startScan(startOctet, endOctet, "", [](const std::vector<ScanEntry> &found, const ScanEntry *) {
    reportScan(found);
  });
  if (!started) {
    bot.sendMessage(msg, SCAN_BUSY);
    return;
  }
  bot.sendMessage(msg, "Scanning " + String(startOctet) + "-" + String(endOctet) + ", about " +
                           String(scanSeconds(startOctet, endOctet)) + " seconds. I'll send the list when it's done.");
}

static void bindCommand(TBMessage &msg, const std::vector<std::string> &args) {
  int ch;
  if (args.size() != 3 || !core::parseChannelNumber(args[2], ch)) {
    bot.sendMessage(msg, "Usage: /bind &lt;name&gt; &lt;1-5&gt;");
    return;
  }
  String name = toString(args[1]);
  String takenBy;
  switch (bindDevice(name, ch, takenBy)) {
    case BIND_OK:
      bot.sendMessage(msg, name + " is now bound to channel " + String(ch) + ".");
      break;
    case BIND_NO_DEVICE:
      bot.sendMessage(msg, "No saved device named '" + htmlEscape(name) + "'. Use /add first.");
      break;
    case BIND_CHANNEL_TAKEN:
      bot.sendMessage(msg, "Channel " + String(ch) + " is already bound to " + takenBy + ". Use /unbind " + takenBy + " first.");
      break;
  }
}

static void unbindCommand(TBMessage &msg, const std::vector<std::string> &args) {
  if (args.size() != 2) {
    bot.sendMessage(msg, "Usage: /unbind &lt;name&gt;");
    return;
  }
  String name = toString(args[1]);
  if (unbindDevice(name)) {
    bot.sendMessage(msg, name + " is no longer bound to a channel. No relay was changed.");
  } else {
    bot.sendMessage(msg, "No saved device named '" + htmlEscape(name) + "'.");
  }
}

static void addCommand(TBMessage &msg, const std::vector<std::string> &args) {
  if (args.size() != 3) {
    bot.sendMessage(msg, "Usage: /add &lt;name&gt; &lt;ip, mac or #row&gt;");
    return;
  }
  String name = toString(args[1]);
  String target = toString(args[2]);
  const String fullMessage = "Device list is full (" + String(MAX_DEVICES) + " max). Use /remove to free a slot.";

  if (!core::isValidDeviceName(args[1])) {
    bot.sendMessage(msg, "Device names can't contain &lt; &gt; or &amp; characters, and can't be only digits.");
  } else if (target.startsWith("#")) {
    // A row of the last /scan, which is kept in RAM only.
    const std::vector<ScanEntry> &found = lastScan();
    String digits = target.substring(1);
    long row = digits.toInt();
    bool numeric = digits.length() > 0 && digits.length() <= 3;
    for (unsigned int i = 0; i < digits.length(); i++) {
      if (!isDigit(digits[i])) numeric = false;
    }
    if (found.empty()) {
      bot.sendMessage(msg, "There is no scan to pick from. Run /scan first.");
    } else if (!numeric || row < 1 || row > (long)found.size()) {
      bot.sendMessage(msg, "Row must be 1 to " + String(found.size()) + ", as numbered in the last /scan.");
    } else {
      const ScanEntry &entry = found[row - 1];
      bot.sendMessage(msg, saveDevice(name, entry.ip.toString(), entry.mac)
                               ? String("Added " + name + ": " + entry.ip.toString() + " / " + entry.mac)
                               : fullMessage);
    }
  } else if (target.indexOf(':') >= 0) {
    target.toUpperCase();
    if (!core::isValidMac(target.c_str())) {
      bot.sendMessage(msg, "Invalid MAC address. Expected format: AA:BB:CC:DD:EE:FF");
      return;
    }
    // Looking for a MAC means sweeping the whole /24, which takes a while,
    // so it runs in the background and the device is saved when it ends.
    bool started = startScan(1, 254, target, [name, target, fullMessage](const std::vector<ScanEntry> &, const ScanEntry *match) {
      if (match != nullptr) {
        String ip = match->ip.toString();
        bot.sendTo(MY_ID, saveDevice(name, ip, target) ? String("Added " + name + ": " + ip + " / " + target) : fullMessage);
      } else if (deviceExists(name)) {
        bot.sendTo(MY_ID, "Could not find " + target + " on the network right now. The existing entry for " + name + " was left unchanged.");
      } else {
        // A machine that is off can't answer the scan, but /wol only needs the MAC.
        bot.sendTo(MY_ID, saveDevice(name, "", target)
                              ? String("Added " + name + " with MAC " + target + " only: it was not found on the network right now. /wol will work; /add it again while it is on so /ping has an IP.")
                              : fullMessage);
      }
    });
    if (!started) {
      bot.sendMessage(msg, SCAN_BUSY);
      return;
    }
    bot.sendMessage(msg, "Looking for " + target + " on the network, up to " + String(scanSeconds(1, 254)) +
                             " seconds. I'll confirm when " + name + " is saved.");
  } else if (target.indexOf('.') >= 0) {
    IPAddress ip;
    if (!ip.fromString(target)) {
      bot.sendMessage(msg, "Invalid IP address.");
      return;
    }
    // Use the parsed address from here on, never the raw user text.
    target = ip.toString();
    arpSendRequest(ip);
    String mac;
    bool resolved = false;
    unsigned long askedAt = millis();
    while (!resolved && millis() - askedAt < ARP_REPLY_WAIT_MS) {
      feedWatchdog();
      delay(10);
      resolved = arpLookup(ip, mac);
    }
    if (resolved) {
      bot.sendMessage(msg, saveDevice(name, target, mac) ? String("Added " + name + ": " + target + " / " + mac) : fullMessage);
    } else {
      bot.sendMessage(msg, "Could not resolve MAC address for that IP.");
    }
  } else {
    bot.sendMessage(msg, "Usage: /add &lt;name&gt; &lt;ip, mac or #row&gt;");
  }
}

#endif  // ARDUINO_ARCH_ESP32

void handleNewMessage(TBMessage &msg) {

  Serial.print("handleNewMessage from ");
  Serial.println((long)msg.sender.id);

  if (msg.sender.id != MY_ID) return;

  String text = msg.text;
  std::vector<std::string> args = core::splitWords(text.c_str());
  String cmd = args.empty() ? String("") : String(args[0].c_str());

  String from_name = msg.sender.firstName;
  if (from_name == "") from_name = "Guest";

  if (text == "/wol") {
#if defined(ESP8266)
    sendWOL(MAC_ADDR);
    bot.sendMessage(msg, "WoL Packet sent!");
#elif defined(ARDUINO_ARCH_ESP32)
    String mac;
    if (!getSelectedDeviceMAC(mac)) {
      bot.sendMessage(msg, "No device selected. Use /select &lt;name&gt; first.");
    } else {
      sendWOL(mac.c_str());
      bot.sendMessage(msg, "WoL Packet sent to " + getSelectedDeviceName() + ".");
    }
#endif
  }
  else if (text == "/alive") {
    bot.sendMessage(msg, "yuuup!");
  }
  else if (text == "/ping") {
#if defined(ESP8266)
    bot.sendMessage(msg, "Pinging PC....");
    bot.sendMessage(msg, pingPc(PC_IP));
#elif defined(ARDUINO_ARCH_ESP32)
    String ipStr;
    IPAddress ip;
    if (!getSelectedDeviceIP(ipStr)) {
      bot.sendMessage(msg, "No device selected. Use /select &lt;name&gt; first.");
    } else if (ipStr == "" || !ip.fromString(ipStr)) {
      bot.sendMessage(msg, getSelectedDeviceName() + " has no IP saved. /add it again while it is on.");
    } else {
      bot.sendMessage(msg, "Pinging " + getSelectedDeviceName() + "....");
      bot.sendMessage(msg, pingPc(ip));
    }
#endif
  }
  else if (text == "/extip") {
    bot.sendMessage(msg, "Checking external IP....");
    bot.sendMessage(msg, getExternalIP());
  }
  else if (text == "/uptime") {
    bot.sendMessage(msg, formatUptime());
  }
  else if (text == "/version") {
    String version = "Firmware built " __DATE__ " " __TIME__ " for " BOARD_NAME ".";
#if defined(ARDUINO_ARCH_ESP32)
    version += "\nPins at last boot - relay: " + bootRelaySnapshot() + ", sense: " + bootSenseSnapshot();
    version += "\n(E = relay pin still energised across the reset, r = released)";
#endif
    version += String("\nLast restart: ") + resetReasonText() + ". Signal now: " + String(WiFi.RSSI()) + " dBm.";
    bot.sendMessage(msg, version);
  }
  else if (text == "/ledon") {
    digitalWrite(ledPin, LOW); // turn the LED on
    bot.sendMessage(msg, "Led is ON");
  }
  else if (text == "/ledoff") {
    digitalWrite(ledPin, HIGH); // turn the LED off
    bot.sendMessage(msg, "Led is OFF");
  }
  else if (text == "/ota") {
    triggerOTA();
    bot.sendMessage(msg, "OTA update mode enabled for 5 minutes. Device IP: " + WiFi.localIP().toString());
  }
  else if (text == "/restart") {
    bot.sendMessage(msg, "Restarting...");
    // Give the reply time to go out. Messages still queued when the bot
    // comes back are discarded at boot, so this can't loop.
    unsigned long sentAt = millis();
    while (millis() - sentAt < 2000) {
      feedWatchdog();
      delay(20);
    }
    ESP.restart();
  }
#if defined(ARDUINO_ARCH_ESP32)
  else if (cmd == "/scan") {
    scanCommand(msg, text);
  }
  else if (cmd == "/add") {
    addCommand(msg, args);
  }
  else if (text == "/devices") {
    sendLong(listDevices());
  }
  else if (cmd == "/remove") {
    if (args.size() != 2) {
      bot.sendMessage(msg, "Usage: /remove &lt;name&gt;");
    } else if (removeDevice(args[1].c_str())) {
      // Channel settings and relay state belong to the channel, so removing
      // a device never moves a relay.
      bot.sendMessage(msg, "Removed device: " + String(args[1].c_str()));
    } else {
      bot.sendMessage(msg, "No saved device named '" + htmlEscape(args[1].c_str()) + "'.");
    }
  }
  else if (cmd == "/select") {
    if (args.size() != 2) {
      bot.sendMessage(msg, "Usage: /select &lt;name&gt;");
    } else if (selectDevice(args[1].c_str())) {
      bot.sendMessage(msg, "Selected device: " + String(args[1].c_str()));
    } else {
      bot.sendMessage(msg, "No saved device named '" + htmlEscape(args[1].c_str()) + "'.");
    }
  }
  else if (cmd == "/bind") {
    bindCommand(msg, args);
  }
  else if (cmd == "/unbind") {
    unbindCommand(msg, args);
  }
#endif
  else if (cmd == "/on") {
    powerCommand(msg, args, ACTION_ON);
  }
  else if (cmd == "/off") {
    powerCommand(msg, args, ACTION_OFF);
  }
  else if (cmd == "/tog") {
    powerCommand(msg, args, ACTION_TOGGLE);
  }
  else if (cmd == "/pwstat") {
    pwstatCommand(msg, args);
  }
  else if (text == "/start") {
    String welcome = "Welcome to <b>PCman Bot</b>, " + htmlEscape(from_name) + ".\n\n";
#if defined(ARDUINO_ARCH_ESP32)
    welcome += "/pwstat - Power state of all channels\n";
    welcome += "/on, /off, /tog - Switch a machine\n";
    welcome += "/devices - Saved devices\n";
    welcome += "/select &lt;name&gt; - Choose the default target\n";
    welcome += "/help - All commands";
#else
    welcome += helpText("");
#endif
    bot.sendMessage(msg, welcome);
  }
  else if (cmd == "/help") {
    String topic = args.size() == 2 ? String(args[1].c_str()) : String("");
    String help = args.size() <= 2 ? helpText(topic) : String("");
    if (help == "") {
#if defined(ARDUINO_ARCH_ESP32)
      help = "Usage: /help, or /help power, /help net, /help devices, /help esp";
#else
      help = "Usage: /help";
#endif
    }
    bot.sendMessage(msg, help);
  }
  else if (text.startsWith("/")) {
    bot.sendMessage(msg, "Unknown command. Send /help for the list.");
  }
}
