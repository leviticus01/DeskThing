#pragma once

class SettingsScreen {
public:
  enum Item { SETUP, UPDATE, RESET_WIFI, RESTART, EXIT, ITEM_COUNT };

  void open() {
    os_state = OS_STATE_SETTINGS;
    selectPosition = EXIT;
    lastActivity = millis();
    draw();
  }

  void selectNext() {
    selectPosition = (selectPosition + 1) % ITEM_COUNT;
    lastActivity = millis();
    draw();
  }

  int getSelectPosition() { return selectPosition; }

  // True once the menu has been left untouched, so it cannot stay open forever.
  bool timedOut() {
    return os_state == OS_STATE_SETTINGS && millis() - lastActivity >= IDLE_TIMEOUT;
  }

private:
  static constexpr unsigned long IDLE_TIMEOUT = 30000;

  void draw() {
    static const char* const labels[ITEM_COUNT] = {"Setup", "Update", "Reset WiFi", "Restart", "Exit"};
    display.clearDisplay();
    display.setFont();
    display.setTextSize(1);
    display.setTextColor(1);
    display.setTextWrap(false);
    display.setCursor(8, 0);
    display.print("Current IP Address:");
    display.setCursor(26, 9);
    display.print(WiFi.localIP().toString());
    for (int i = 0; i < ITEM_COUNT; ++i) {
      const int x = (SCREEN_WIDTH - static_cast<int>(strlen(labels[i])) * 6) / 2;
      const int y = 20 + i * 9;
      display.setCursor(x, y);
      display.print(labels[i]);
      if (i == selectPosition) display.drawBitmap(x - 12, y + 1, image_arrow_right_bits, 7, 5, 1);
    }
    display.display();
  }

  int selectPosition = EXIT;
  unsigned long lastActivity = 0;
};
