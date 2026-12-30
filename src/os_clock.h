#pragma once
#include "runtime_helpers.h"

class ClockScreen {
public:
  void open() {
    os_state = OS_STATE_CLOCK;
    lastDraw = millis();
    time_t now = time(nullptr);
    display.clearDisplay();
    display.setFont();
    display.setTextColor(1);
    display.setTextWrap(false);
    display.setTextSize(1);
    if (now < 1704067200) { // Wait for a real SNTP time before displaying a date.
      display.setCursor(10, 24);
      display.print("Waiting for time");
      display.setCursor(10, 36);
      display.print(WiFi.status() == WL_CONNECTED ? "Syncing via NTP..." : "WiFi offline");
    } else {
      struct tm local;
      localtime_r(&now, &local);
      char timeText[8];
      formatClockTime(timeText, local.tm_hour, local.tm_min);
      char dayText[16];
      char dateText[16];
      strftime(dayText, sizeof(dayText), "%A", &local);
      strftime(dateText, sizeof(dateText), "%b %d", &local);
      display.setFont(&FreeMonoBoldOblique18pt7b);
      display.setCursor(0, 22);
      display.print(timeText);
      display.setFont(&FreeMonoBoldOblique12pt7b);
      display.setCursor(2, 40);
      display.print(dayText);
      display.setCursor(3, 60);
      display.print(dateText);
    }
    display.display();
  }

  void tick() {
    if (os_state == OS_STATE_CLOCK && millis() - lastDraw >= 1000) open();
  }
private:
  unsigned long lastDraw = 0;
};
