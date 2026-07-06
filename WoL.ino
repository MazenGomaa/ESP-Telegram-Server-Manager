#if defined(ESP8266)
  #include <ESP8266WiFi.h>
  #include <ESPping.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
  #include <esp_task_wdt.h>
  #include <esp_arduino_version.h>
  #include "ping/ping_sock.h"
  #include "lwip/ip_addr.h"
  #include "lwip/ip4_addr.h"
#else
  #error "Unsupported board: this sketch supports ESP8266, ESP32 and ESP32-C3"
#endif

#include <WiFiClientSecure.h>
#include <AsyncTelegram2.h>
#include <WiFiUdp.h>
#include <WakeOnLan.h>
#include <ArduinoOTA.h>
#include <string>

#include "secrets.h"
#include "config.h"


const char* ssid = SECRET_SSID;
const char* password = SECRET_PASS;
unsigned long previousReset;
bool otaActive = false;
unsigned long otaWindowEnd = 0;


#if defined(ESP8266)
X509List cert(telegram_cert);
#endif
WiFiClientSecure secured_client;
AsyncTelegram2 bot(secured_client);
WiFiUDP UDP;
WakeOnLan WOL(UDP);

inline void feedWatchdog() {
#if defined(ESP8266)
  ESP.wdtFeed();
#elif defined(ARDUINO_ARCH_ESP32)
  esp_task_wdt_reset();
#endif
}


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
    otaActive = true;
    otaWindowEnd = millis() + OTA_WINDOW_MS;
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
    welcome += "<code>/wol</code> - Send a Wake-on-LAN packet\n";
    welcome += "<code>/hwtog</code> - Toggle the PC's physical power switch\n";
    welcome += "<code>/pwstat</code> - Check the PC's power status\n\n";
    welcome += "<b>Diagnostics</b>\n";
    welcome += "<code>/ping</code> - Check the PC's network status\n";
    welcome += "<code>/extip</code> - Check the ESP's external IP\n";
    welcome += "<code>/uptime</code> - Check how long the bot has been running\n";
    welcome += "<code>/alive</code> - Check the bot status\n\n";
    welcome += "<b>ESP controls</b>\n";
    welcome += "<code>/ledon</code> / <code>/ledoff</code> - Toggle the onboard LED\n";
    welcome += "<code>/ota</code> - Enable OTA firmware update mode for 5 minutes\n";

    bot.sendMessage(msg, welcome);
  }
}

void sendWOL() {
  digitalWrite(ledPin, LOW);
  WOL.sendMagicPacket(MAC_ADDR); // send WOL on default port (9)
  delay(300);
  digitalWrite(ledPin, HIGH);
}

String formatUptime() {
  unsigned long totalSeconds = millis() / 1000;
  unsigned long days = totalSeconds / 86400;
  unsigned long hours = (totalSeconds % 86400) / 3600;
  unsigned long minutes = (totalSeconds % 3600) / 60;
  unsigned long seconds = totalSeconds % 60;

  String result = "Uptime: ";
  result += String(days) + "d ";
  result += String(hours) + "h ";
  result += String(minutes) + "m ";
  result += String(seconds) + "s";
  return result;
}

#if defined(ARDUINO_ARCH_ESP32)
static volatile bool pingSessionDone = false;
static volatile uint32_t pingReplyCount = 0;

static void onPingSuccess(esp_ping_handle_t hdl, void *args) {
  pingReplyCount = pingReplyCount + 1;
}

static void onPingEnd(esp_ping_handle_t hdl, void *args) {
  pingSessionDone = true;
}
#endif

const String pingPc() {
#if defined(ESP8266)
    bool ret = Ping.ping(PC_IP);
#elif defined(ARDUINO_ARCH_ESP32)
    pingReplyCount = 0;
    pingSessionDone = false;

    ip_addr_t target_addr;
    IP_ADDR4(&target_addr, PC_IP[0], PC_IP[1], PC_IP[2], PC_IP[3]);

    esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
    config.target_addr = target_addr;
    config.count = 5;

    esp_ping_callbacks_t cbs = {
      .cb_args = nullptr,
      .on_ping_success = onPingSuccess,
      .on_ping_timeout = nullptr,
      .on_ping_end = onPingEnd
    };

    esp_ping_handle_t ping;
    esp_ping_new_session(&config, &cbs, &ping);
    esp_ping_start(ping);

    unsigned long pingStart = millis();
    while (!pingSessionDone && millis() - pingStart < 10000) {
      feedWatchdog();
      delay(50);
    }

    esp_ping_stop(ping);
    esp_ping_delete_session(ping);

    bool ret = pingReplyCount > 0;
#endif
    String message = "PC is ";
    if (ret) {
      message += "connected";
    } else {
      message += "not connected";
    }
    return message;
}




void setup() {
  pinMode(ledPin, OUTPUT); // initialize digital ledPin as an output.
  pinMode(HWpin, OUTPUT);
  pinMode(PWpin, INPUT);
  delay(10);
  digitalWrite(ledPin, LOW); // initialize pin as off (active LOW)
  digitalWrite(HWpin, HIGH); 
    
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

  Serial.begin(115200);         // Start the Serial communication to send messages to the computer

  configTime(0, 0, "pool.ntp.org");      // get UTC time via NTP
#if defined(ESP8266)
  secured_client.setTrustAnchors(&cert); // Add root certificate for api.telegram.org
#elif defined(ARDUINO_ARCH_ESP32)
  secured_client.setCACert(telegram_cert); // Add root certificate for api.telegram.org
#endif
  WiFi.begin(ssid, password);             // Connect to the network
 
  delay(1200);

  Serial.println();
  Serial.print("Connecting to ");
  Serial.print(ssid);

  while (WiFi.status() != WL_CONNECTED) { // Wait for the Wi-Fi to connect
    delay(500);
    Serial.print('.');
  }
  Serial.println(" OK");
  Serial.print("\nWiFi connected. IP address:\t");
  Serial.println(WiFi.localIP());

  WOL.calculateBroadcastAddress(WiFi.localIP(), WiFi.subnetMask());

  ArduinoOTA.setHostname("WoL-Bot");
  ArduinoOTA.onStart([]() {
    feedWatchdog();
    bot.sendTo(MY_ID, "OTA update starting...");
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    feedWatchdog();
  });
  ArduinoOTA.onEnd([]() {
    bot.sendTo(MY_ID, "OTA update complete, rebooting...");
  });
  ArduinoOTA.onError([](ota_error_t error) {
    bot.sendTo(MY_ID, "OTA update failed (error " + String(error) + ")");
  });
  ArduinoOTA.begin();

  bot.setTelegramToken(BOT_TOKEN);
  bot.setFormattingStyle(AsyncTelegram2::HTML);
  bot.setUpdateTime(BOT_MTBS);
  bot.begin();

  // Discard any messages sent while the bot was offline so they don't get
  // executed on startup - only messages sent after this point are handled.
  // AsyncTelegram2 polls asynchronously, so keep draining until 5 full
  // seconds pass with no message received (not just the first empty poll).
  bot.setUpdateTime(200);
  TBMessage flushMsg;
  unsigned long lastFlushMessageTime = millis();
  while (millis() - lastFlushMessageTime < 5000) {
    if (bot.getNewMessage(flushMsg)) {
      lastFlushMessageTime = millis();
    }
    feedWatchdog();
    delay(50);
  }
  bot.setUpdateTime(BOT_MTBS);

  digitalWrite(ledPin, HIGH); // turn the LED on
  bot.sendTo(MY_ID, "Bot is alive!");
  feedWatchdog();  //  watchdog timer feed
}


void loop() {
  if (otaActive) {
    ArduinoOTA.handle();
    if (millis() > otaWindowEnd) {
      otaActive = false;
    }
  }

  TBMessage msg;
  if (bot.getNewMessage(msg)) {
    handleNewMessage(msg);
  }

  if (millis() - previousReset > RESET_TIME) {
    ESP.restart();
  }

  delay(10);

  feedWatchdog();  // watchdog timer feed in main loop
}



String getExternalIP() {
  WiFiClient client;

  if (!client.connect("api.ipify.org", 80)) {
    return "Could not reach IP lookup service";
  }

  client.print(String("GET / HTTP/1.0\r\n") +
               "Host: api.ipify.org\r\n" +
               "User-Agent: ESP-WoL-Bot\r\n" +
               "Connection: close\r\n\r\n");

  unsigned long requestStart = millis();
  while (client.connected() && !client.available() && millis() - requestStart < 5000) {
    feedWatchdog();
    delay(10);
  }

  if (!client.available()) {
    client.stop();
    return "Could not reach IP lookup service";
  }

  bool headersEnded = false;
  String ip = "";
  unsigned long readStart = millis();
  while ((client.connected() || client.available()) && millis() - readStart < 5000) {
    if (client.available()) {
      String line = client.readStringUntil('\n');
      line.trim();
      if (!headersEnded) {
        if (line.length() == 0) headersEnded = true;
      } else {
        ip += line;
      }
    }
    feedWatchdog();
  }

  client.stop();

  ip.trim();
  if (ip.length() == 0) {
    return "Could not reach IP lookup service";
  }
  return ip;
}
