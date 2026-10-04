#pragma once

#include <WiFiClientSecure.h>
#include <AsyncTelegram2.h>

extern WiFiClientSecure secured_client;
extern AsyncTelegram2 bot;

void setupTelegramBot();
