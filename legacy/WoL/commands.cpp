#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include "commands.h"
#include "telegram_bot.h"
#include "send_wol.h"
#include "ping.h"
#include "external_ip.h"
#include "uptime.h"
#include "ota.h"
#include "watchdog.h"
#include "secrets.h"
#include "config.h"

#if defined(ARDUINO_ARCH_ESP32)
#include "devices.h"
#include "arp.h"
#include "scan.h"

// Messages are parsed as HTML, so free-form user text must be escaped before
// being echoed back or Telegram rejects the whole message.
static String htmlEscape(const String &in) {
  String out = in;
  out.replace("&", "&amp;");
  out.replace("<", "&lt;");
  out.replace(">", "&gt;");
  return out;
}

static bool isValidMac(const String &mac) {
  if (mac.length() != 17) return false;
  for (int i = 0; i < 17; i++) {
    if (i % 3 == 2) {
      if (mac[i] != ':') return false;
    } else if (!isxdigit(mac[i])) {
      return false;
    }
  }
  return true;
}
#endif

void handleNewMessage(TBMessage &msg) {

  Serial.print("handleNewMessage from ");
  Serial.println((long)msg.sender.id);

  if (msg.sender.id != MY_ID) return;

  String text = msg.text;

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
      bot.sendMessage(msg, "WoL Packet sent!");
    }
#endif
  }
  else if (text == "/alive") {
    bot.sendMessage(msg, "yuuup!");
  }
  else if (text == "/ping") {
    bot.sendMessage(msg, "Pinging PC....");
#if defined(ESP8266)
    bot.sendMessage(msg, pingPc(PC_IP));
#elif defined(ARDUINO_ARCH_ESP32)
    String ipStr;
    if (!getSelectedDeviceIP(ipStr)) {
      bot.sendMessage(msg, "No device selected. Use /select &lt;name&gt; first.");
    } else {
      IPAddress ip;
      ip.fromString(ipStr);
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
  else if (text == "/scan" || text.startsWith("/scan ")) {
    int startOctet = 1;
    int endOctet = 50;
    if (text.length() > 6) {
      String args = text.substring(6);
      args.trim();
      int spaceIdx = args.indexOf(' ');
      if (spaceIdx > 0) {
        startOctet = args.substring(0, spaceIdx).toInt();
        endOctet = args.substring(spaceIdx + 1).toInt();
      }
    }
    if (startOctet < 1 || endOctet > 254 || startOctet > endOctet) {
      bot.sendMessage(msg, "Usage: /scan [start] [end] - both between 1 and 254, start not above end");
    } else {
      bot.sendMessage(msg, "Scanning " + String(startOctet) + "-" + String(endOctet) + "...");
      bot.sendMessage(msg, scanNetwork(startOctet, endOctet));
    }
  }
  else if (text == "/add" || text.startsWith("/add ")) {
    String args = text.substring(5);
    args.trim();
    int spaceIdx = args.indexOf(' ');
    if (spaceIdx < 0) {
      bot.sendMessage(msg, "Usage: /add &lt;name&gt; &lt;ip-or-mac&gt;");
    } else {
      String name = args.substring(0, spaceIdx);
      String target = args.substring(spaceIdx + 1);
      target.trim();

      if (name.indexOf('<') >= 0 || name.indexOf('>') >= 0 || name.indexOf('&') >= 0) {
        bot.sendMessage(msg, "Device names can't contain &lt; &gt; or &amp; characters.");
      } else if (target.indexOf(':') >= 0) {
        target.toUpperCase();
        if (!isValidMac(target)) {
          bot.sendMessage(msg, "Invalid MAC address. Expected format: AA:BB:CC:DD:EE:FF");
        } else {
          bot.sendMessage(msg, "Scanning for device with MAC " + target + "...");
          String foundIp;
          if (findIPByMAC(target, foundIp)) {
            if (saveDevice(name, foundIp, target)) {
              bot.sendMessage(msg, "Added " + name + ": " + foundIp + " / " + target);
            } else {
              bot.sendMessage(msg, "Device list is full (" + String(MAX_DEVICES) + " max). Use /remove to free a slot.");
            }
          } else {
            bot.sendMessage(msg, "Could not find a device with that MAC address.");
          }
        }
      } else if (target.indexOf('.') >= 0) {
        IPAddress ip;
        if (!ip.fromString(target)) {
          bot.sendMessage(msg, "Invalid IP address.");
        } else {
          // Use the parsed address from here on, never the raw user text.
          target = ip.toString();
          arpSendRequest(ip);
          delay(300);
          feedWatchdog();
          String mac;
          if (arpLookup(ip, mac)) {
            if (saveDevice(name, target, mac)) {
              bot.sendMessage(msg, "Added " + name + ": " + target + " / " + mac);
            } else {
              bot.sendMessage(msg, "Device list is full (" + String(MAX_DEVICES) + " max). Use /remove to free a slot.");
            }
          } else {
            bot.sendMessage(msg, "Could not resolve MAC address for that IP.");
          }
        }
      } else {
        bot.sendMessage(msg, "Usage: /add &lt;name&gt; &lt;ip-or-mac&gt;");
      }
    }
  }
  else if (text == "/devices") {
    bot.sendMessage(msg, listDevices());
  }
  else if (text == "/remove" || text.startsWith("/remove ")) {
    String name = text.substring(8);
    name.trim();
    if (name == "") {
      bot.sendMessage(msg, "Usage: /remove &lt;name&gt;");
    } else if (removeDevice(name)) {
      bot.sendMessage(msg, "Removed device: " + name);
    } else {
      bot.sendMessage(msg, "No saved device named '" + htmlEscape(name) + "'.");
    }
  }
  else if (text == "/select" || text.startsWith("/select ")) {
    String name = text.substring(8);
    name.trim();
    if (name == "") {
      bot.sendMessage(msg, "Usage: /select &lt;name&gt;");
    } else if (selectDevice(name)) {
      bot.sendMessage(msg, "Selected device: " + name);
    } else {
      bot.sendMessage(msg, "No saved device named '" + htmlEscape(name) + "'.");
    }
  }
#endif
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
  else if (text == "/start") {
    String welcome = "Welcome to <b>PCman Bot</b>, " + from_name + ".\n";
    welcome += "This bot lets you remotely control your computer through an ESP.\n\n";
    welcome += "<b>Power control</b>\n";
    welcome += "/wol - Send a Wake-on-LAN packet\n";
    welcome += "/hwtog - Toggle the PC's physical power switch\n";
    welcome += "/pwstat - Check the PC's power status\n\n";
    welcome += "<b>Diagnostics</b>\n";
    welcome += "/ping - Check the PC's network status\n";
    welcome += "/extip - Check the ESP's external IP\n";
    welcome += "/uptime - Check how long the bot has been running\n";
    welcome += "/alive - Check the bot status\n\n";
#if defined(ARDUINO_ARCH_ESP32)
    welcome += "<b>Device registry</b>\n";
    welcome += "/scan [start] [end] - Scan the network for devices (default 1-50)\n";
    welcome += "/add &lt;name&gt; &lt;ip-or-mac&gt; - Save a device by IP or MAC\n";
    welcome += "/devices - List saved devices\n";
    welcome += "/remove &lt;name&gt; - Delete a saved device\n";
    welcome += "/select &lt;name&gt; - Choose which device /wol and /ping target\n\n";
#endif
    welcome += "<b>ESP controls</b>\n";
    welcome += "/ledon / /ledoff - Toggle the onboard LED\n";
    welcome += "/ota - Enable OTA firmware update mode for 5 minutes\n";

    bot.sendMessage(msg, welcome);
  }
}
