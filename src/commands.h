#pragma once

#include <AsyncTelegram2.h>

void handleNewMessage(TBMessage &msg);
// Tells the owner a message arrived too late to be run.
void refuseStaleMessage(TBMessage &msg, long ageS);
