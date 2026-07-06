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
#include "secrets.h"
#include "config.h"

void handleNewMessage(TBMessage &msg) {

  Serial.print("handleNewMessage from ");
  Serial.println((long)msg.sender.id);

  if (msg.sender.id != MY_ID) return;

  String text = msg.text;

  String from_name = msg.sender.firstName;
  if (from_name == "") from_name = "Guest";

  if (text == "/wol") {
    sendWOL();
    bot.sendMessage(msg, "WoL Packet sent!");
  }
  else if (text == "/alive") {
    bot.sendMessage(msg, "yuuup!");
  }
  else if (text == "/ping") {
    bot.sendMessage(msg, "Pinging PC....");
    bot.sendMessage(msg, pingPc());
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
    welcome += "<b>ESP controls</b>\n";
    welcome += "/ledon / /ledoff - Toggle the onboard LED\n";
    welcome += "/ota - Enable OTA firmware update mode for 5 minutes\n";

    bot.sendMessage(msg, welcome);
  }
}
