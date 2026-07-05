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
#include <string>

#include "secrets.h"
#include "config.h"


const char* ssid = SECRET_SSID;
const char* password = SECRET_PASS;
unsigned long previousReset;
unsigned long bot_lasttime;          // last time messages' scan has been done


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


void handleNewMessages(int numNewMessages){
  
  Serial.print("handleNewMessages ");
  Serial.println(numNewMessages);

  for (int i = 0; i < numNewMessages; i++)
  {
    Serial.println(bot.messages[i].from_id);
    if (bot.messages[i].from_id != MY_ID) continue;

    String chat_id = bot.messages[i].chat_id;
    String text = bot.messages[i].text;

    String from_name = bot.messages[i].from_name;
    if (from_name == "") from_name = "Guest";

    if (text == "/wol") {
      sendWOL();
      bot.sendMessage(chat_id, "WoL Packet sent!", "");
    } 
    else if (text == "/alive") {
      bot.sendMessage(chat_id, "yuuup!", "");
    } 
    else if (text == "/ping") {
      bot.sendMessage(chat_id, "Pinging PC....", "");
      bot.sendMessage(chat_id, pingPc(), "");
    } 
    else if (text == "/ledon") {
      digitalWrite(ledPin, LOW); // turn the LED on
      bot.sendMessage(chat_id, "Led is ON", "");
    } 
    else if (text == "/ledoff") {
      digitalWrite(ledPin, HIGH); // turn the LED off
      bot.sendMessage(chat_id, "Led is OFF", "");
    }
    else if (text == "/hwtog") {

      if(digitalRead(PWpin)){     
        bot.sendMessage(chat_id, "Powering On the PC thrugh HW...", "");
      }else{
        bot.sendMessage(chat_id, "Powering Off the PC thrugh HW...", "");
      }

      delay(500);
      digitalWrite(HWpin, LOW); 
      delay(500);
      digitalWrite(HWpin, HIGH); 

      delay(3000);

      if(!digitalRead(PWpin)){     
        bot.sendMessage(chat_id, "PC is now Powerd on", "");
      }else{
        bot.sendMessage(chat_id, "PC is now Powerd off", "");
      }
    }
    else if (text == "/pwstat") {
      if(!digitalRead(PWpin)){     
        bot.sendMessage(chat_id, "The PC is Powerd on", "");
      }else{
        bot.sendMessage(chat_id, "The PC is Powerd off", "");
      }
    } 
    else if (text == "/start") {
      String welcome = "Welcome to **PCman Bot**, " + from_name + ".\n";
      welcome += "This bot allows you to remotely control your computer using an ESP.\n\n";
      welcome += "Here are the available commands:\n";
      welcome += "/wol : Send a WOL Packet\n";
      welcome += "/alive : Check the bot status\n";
      welcome += "/ledon : Switch the Led ON\n";
      welcome += "/ledoff : Switch the Led OFF\n";
      welcome += "/pwstat : Check the PC's Power status\n";
      welcome += "/ping : Check the PC's network status\n";
      welcome += "/hwtog : Toggle the PC's HW power switch\n";

      bot.sendMessage(chat_id, welcome, "Markdown");
    }
  }
}

void sendWOL() {
  digitalWrite(ledPin, LOW);
  WOL.sendMagicPacket(MAC_ADDR); // send WOL on default port (9)
  delay(300);
  digitalWrite(ledPin, HIGH);
}

#if defined(ARDUINO_ARCH_ESP32)
static volatile bool pingSessionDone = false;
static volatile uint32_t pingReplyCount = 0;

static void onPingSuccess(esp_ping_handle_t hdl, void *args) {
  pingReplyCount++;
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
  if (millis() - bot_lasttime > BOT_MTBS) {
    int numNewMessages = bot.getUpdates(bot.last_message_received + 1);

    while (numNewMessages) {
      Serial.println("got response");
      handleNewMessages(numNewMessages);
      numNewMessages = bot.getUpdates(bot.last_message_received + 1);
    }
    bot_lasttime = millis();
  }

  if (millis() - previousReset > RESET_TIME) {
    ESP.restart();
  }

  delay(10);

  feedWatchdog();  // watchdog timer feed in main loop
}



// String getExternalIP() {
//   WiFiClientSecure client;
//   client.setInsecure(); // Use this if you don't want to verify the certificate
  
//   const char* host = "api.ipify.org";
//   const int httpsPort = 443;
  
//   if (!client.connect(host, httpsPort)) {
//     Serial.println("Connection to api.ipify.org failed");
//     return "Connection failed";
//   }
  
//   client.print(String("GET / HTTP/1.1\r\n") +
//                "Host: " + host + "\r\n" + 
//                "User-Agent: ESP8266\r\n" + 
//                "Connection: close\r\n\r\n");
  
//   while (client.connected() && !client.available()) {
//     delay(10);
//   }
  
//   String line;
//   while (client.available()) {
//     line = client.readStringUntil('\r');
//   }
  
//   int index = line.indexOf('\n');
//   if (index > 0) {
//     line = line.substring(index + 1);
//   }
  
//   return line;
// }
