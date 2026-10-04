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

#if defined(ARDUINO_ARCH_ESP32)
#include "core/channels.h"

#include "devices.h"
#include "arp.h"
#include "scan.h"
#include "channels_hw.h"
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

#if defined(ARDUINO_ARCH_ESP32)

static String toString(const std::string &s) {
  return String(s.c_str());
}

// Telegram rejects messages over 4096 characters. Long replies are sent in
// several messages, split on line boundaries.
static void sendLong(TBMessage &msg, const String &text) {
  const unsigned int LIMIT = 3500;
  unsigned int start = 0;
  while (start < text.length()) {
    unsigned int end = text.length();
    if (end - start > LIMIT) {
      int newline = text.lastIndexOf('\n', start + LIMIT);
      end = (newline > (int)start) ? (unsigned int)newline + 1 : start + LIMIT;
    }
    bot.sendMessage(msg, text.substring(start, end));
    feedWatchdog();
    start = end;
  }
}

// "Channel 3" or "Channel 3 (nas)". Device names are validated when saved,
// so they are safe to echo.
static String channelLabel(int ch) {
  String label = "Channel " + String(ch);
  String name = getChannelDeviceName(ch);
  if (name != "") label += " (" + name + ")";
  return label;
}

// Resolves a target word to a channel: either a number 1-5 or the name of a
// device bound to a channel. On failure, replies to the user and returns false.
static bool resolveTarget(TBMessage &msg, const std::string &target, int &ch) {
  if (core::parseChannelNumber(target, ch)) return true;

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
}

static String channelSummary(int ch) {
  core::Channels &c = channels();
  String name = getChannelDeviceName(ch);
  String label = "Channel " + String(ch);
  if (name == "") {
    label += " (no device)";
  } else {
    label += " (" + name + (name == getSelectedDeviceName() ? ", selected)" : ")");
  }
  return label + ": " + toString(c.describeState(ch)) + " | " + toString(c.describeConfig(ch));
}

enum PowerAction { ACTION_TOGGLE, ACTION_ON, ACTION_OFF };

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

// /on, /off, /tog. An explicit target (channel number or device name) always
// wins; without one they act on the selected device's channel.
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
  if (targets.size() > 1 || (force && targets.empty())) {
    bot.sendMessage(msg, force ? String("Usage: /off -f &lt;channel 1-5 or device name&gt;. It never uses the selected device.")
                               : "Usage: " + command + " [channel 1-5 or device name]");
    return;
  }

  int ch;
  if (targets.size() == 1) {
    if (!resolveTarget(msg, targets[0], ch)) return;
  } else if (!selectedChannel(msg, command, ch)) {
    return;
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
    bot.sendMessage(msg, "Usage: /pwstat [channel 1-5 or device name]");
    return;
  }
  if (args.size() == 2) {
    int ch;
    if (resolveTarget(msg, args[1], ch)) bot.sendMessage(msg, channelSummary(ch));
    return;
  }
  String all = "";
  for (int ch = 1; ch <= core::NUM_CHANNELS; ch++) {
    all += channelSummary(ch) + "\n";
  }
  sendLong(msg, all);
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
    bot.sendMessage(msg, "Usage: /add &lt;name&gt; &lt;ip-or-mac&gt;");
    return;
  }
  String name = toString(args[1]);
  String target = toString(args[2]);
  const String fullMessage = "Device list is full (" + String(MAX_DEVICES) + " max). Use /remove to free a slot.";

  if (!core::isValidDeviceName(args[1])) {
    bot.sendMessage(msg, "Device names can't contain &lt; &gt; or &amp; characters, and can't be only digits.");
  } else if (target.indexOf(':') >= 0) {
    target.toUpperCase();
    if (!core::isValidMac(target.c_str())) {
      bot.sendMessage(msg, "Invalid MAC address. Expected format: AA:BB:CC:DD:EE:FF");
      return;
    }
    bot.sendMessage(msg, "Scanning for device with MAC " + target + "...");
    String foundIp;
    if (findIPByMAC(target, foundIp)) {
      bot.sendMessage(msg, saveDevice(name, foundIp, target) ? String("Added " + name + ": " + foundIp + " / " + target) : fullMessage);
    } else if (deviceExists(name)) {
      bot.sendMessage(msg, "Could not find that MAC on the network right now. The existing entry for " + name + " was left unchanged.");
    } else {
      // A machine that is off can't answer the scan, but /wol only needs the MAC.
      bot.sendMessage(msg, saveDevice(name, "", target)
                               ? String("Added " + name + " with MAC " + target + " only: it was not found on the network right now. /wol will work; /add it again while it is on so /ping has an IP.")
                               : fullMessage);
    }
  } else if (target.indexOf('.') >= 0) {
    IPAddress ip;
    if (!ip.fromString(target)) {
      bot.sendMessage(msg, "Invalid IP address.");
      return;
    }
    // Use the parsed address from here on, never the raw user text.
    target = ip.toString();
    arpSendRequest(ip);
    delay(300);
    feedWatchdog();
    String mac;
    if (arpLookup(ip, mac)) {
      bot.sendMessage(msg, saveDevice(name, target, mac) ? String("Added " + name + ": " + target + " / " + mac) : fullMessage);
    } else {
      bot.sendMessage(msg, "Could not resolve MAC address for that IP.");
    }
  } else {
    bot.sendMessage(msg, "Usage: /add &lt;name&gt; &lt;ip-or-mac&gt;");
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
    bot.sendMessage(msg, "Firmware built " __DATE__ " " __TIME__ " for " BOARD_NAME ".");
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
#if defined(ARDUINO_ARCH_ESP32)
  else if (cmd == "/scan") {
    int startOctet = 1;
    int endOctet = 50;
    if (!core::parseScanRange(text.substring(5).c_str(), startOctet, endOctet)) {
      bot.sendMessage(msg, "Usage: /scan [start] [end] - both between 1 and 254, start not above end");
    } else {
      bot.sendMessage(msg, "Scanning " + String(startOctet) + "-" + String(endOctet) + "...");
      sendLong(msg, scanNetwork(startOctet, endOctet));
    }
  }
  else if (cmd == "/add") {
    addCommand(msg, args);
  }
  else if (text == "/devices") {
    sendLong(msg, listDevices());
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
  else if (cmd == "/bind") {
    bindCommand(msg, args);
  }
  else if (cmd == "/unbind") {
    unbindCommand(msg, args);
  }
#else
  else if (text == "/hwtog") {

    if (digitalRead(PWpin)) {
      bot.sendMessage(msg, "Powering On the PC thrugh HW...");
    } else {
      bot.sendMessage(msg, "Powering Off the PC thrugh HW...");
    }

    delay(500);
    digitalWrite(HWpin, LOW);
    delay(500);
    digitalWrite(HWpin, HIGH);

    delay(3000);

    if (!digitalRead(PWpin)) {
      bot.sendMessage(msg, "PC is now Powerd on");
    } else {
      bot.sendMessage(msg, "PC is now Powerd off");
    }
  }
  else if (text == "/pwstat") {
    if (!digitalRead(PWpin)) {
      bot.sendMessage(msg, "The PC is Powerd on");
    } else {
      bot.sendMessage(msg, "The PC is Powerd off");
    }
  }
#endif
  else if (text == "/start") {
    String welcome = "Welcome to <b>PCman Bot</b>, " + htmlEscape(from_name) + ".\n";
    welcome += "This bot lets you remotely control your machines through an ESP.\n\n";
#if defined(ARDUINO_ARCH_ESP32)
    welcome += "<b>Power channels</b> (target = channel 1-5 or a bound device name; without one, the selected device)\n";
    welcome += "/pwstat [target] - Power state of one channel, or all\n";
    welcome += "/on [target] - Turn on\n";
    welcome += "/off [target] - Turn off\n";
    welcome += "/off -f &lt;target&gt; - Hard power-off: hold the power button for 5 seconds\n";
    welcome += "/tog [target] - Press the power button / flip the supply relay\n";
    welcome += "/bind &lt;name&gt; &lt;1-5&gt; - Attach a saved device to a channel\n";
    welcome += "/unbind &lt;name&gt; - Detach it\n\n";
    welcome += "<b>Network</b> (act on the selected device)\n";
    welcome += "/wol - Send a Wake-on-LAN packet\n";
    welcome += "/ping - Check whether it answers on the network\n\n";
    welcome += "<b>Device registry</b>\n";
    welcome += "/scan [start] [end] - Scan the network for devices (default 1-50)\n";
    welcome += "/add &lt;name&gt; &lt;ip-or-mac&gt; - Save a device by IP or MAC\n";
    welcome += "/devices - List saved devices\n";
    welcome += "/remove &lt;name&gt; - Delete a saved device\n";
    welcome += "/select &lt;name&gt; - Choose the device that commands without a target act on\n\n";
#else
    welcome += "<b>Power control</b>\n";
    welcome += "/wol - Send a Wake-on-LAN packet\n";
    welcome += "/hwtog - Toggle the PC's physical power switch\n";
    welcome += "/pwstat - Check the PC's power status\n";
    welcome += "/ping - Check the PC's network status\n\n";
#endif
    welcome += "<b>Diagnostics</b>\n";
    welcome += "/extip - Check the ESP's external IP\n";
    welcome += "/uptime - Check how long the bot has been running\n";
    welcome += "/version - Firmware build and board\n";
    welcome += "/alive - Check the bot status\n\n";
    welcome += "<b>ESP controls</b>\n";
    welcome += "/ledon / /ledoff - Toggle the onboard LED\n";
    welcome += "/ota - Enable OTA firmware update mode for 5 minutes\n";

    bot.sendMessage(msg, welcome);
  }
}
