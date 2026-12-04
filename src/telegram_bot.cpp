#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ARDUINO_ARCH_ESP32)
  #include <WiFi.h>
#endif

#include "telegram_bot.h"
#include "watchdog.h"
#include "secrets.h"
#include "config.h"

#if defined(ESP8266)
X509List cert(telegram_cert);
#endif
static WiFiClientSecure secured_client;
AsyncTelegram2 bot(secured_client);

void setupTelegramBot() {
  configTime(0, 0, "pool.ntp.org");      // get UTC time via NTP
#if defined(ESP8266)
  secured_client.setTrustAnchors(&cert); // Add root certificate for api.telegram.org
  // The default 16 KB receive buffer leaves the ESP8266 with ~6 KB of heap,
  // and sends then stall and fail. Telegram accepts the TLS max fragment
  // length extension, which BearSSL requests when its buffer is smaller.
  // See docs/platform-notes.md.
  secured_client.setBufferSizes(TELEGRAM_TLS_RX_BYTES, TELEGRAM_TLS_TX_BYTES);
#elif defined(ARDUINO_ARCH_ESP32)
  secured_client.setCACert(telegram_cert); // Add root certificate for api.telegram.org
  // Bound how long a (re)connect can block; see WDT_RUN_TIMEOUT_S in config.h.
  secured_client.setTimeout(TELEGRAM_IO_TIMEOUT_MS);
  secured_client.setHandshakeTimeout(TELEGRAM_HANDSHAKE_TIMEOUT_S);
#endif

  bot.setTelegramToken(BOT_TOKEN);
  bot.setFormattingStyle(AsyncTelegram2::HTML);
  bot.setUpdateTime(BOT_MTBS);
  // begin() is a blocking TLS connect plus a reply wait; it can take longer
  // than the run-time watchdog, which is why setup() runs under the boot one.
  feedWatchdog();
  unsigned long beginStart = millis();
  bool beginOk = bot.begin();
  Serial.print(beginOk ? "Telegram connected in " : "Telegram connect FAILED after ");
  Serial.print(millis() - beginStart);
  Serial.println(" ms");
  feedWatchdog();

  // Discard any messages sent while the bot was offline so they don't get
  // executed on startup - only messages sent after this point are handled.
  // AsyncTelegram2 polls asynchronously, so keep draining until 5 full
  // seconds pass with no message received (not just the first empty poll).
  // Anyone can message the bot, so the drain also has an overall limit.
  bot.setUpdateTime(200);
  TBMessage flushMsg;
  unsigned long flushStart = millis();
  unsigned long lastFlushMessageTime = flushStart;
  while (millis() - lastFlushMessageTime < BOOT_DRAIN_QUIET_MS && millis() - flushStart < BOOT_DRAIN_MAX_MS) {
    if (bot.getNewMessage(flushMsg)) {
      lastFlushMessageTime = millis();
    }
    feedWatchdog();
    delay(50);
  }
  bot.setUpdateTime(BOT_MTBS);

  bot.sendTo(MY_ID, "Bot is alive!");
}
