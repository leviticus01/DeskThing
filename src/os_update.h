#pragma once

// Accepts firmware over WiFi, but only while this screen is open. Opening it
// takes a button press, so nobody can send an update unnoticed.
class UpdateScreen {
public:
  void open() {
    if (!configured) configure();
    os_state = OS_STATE_UPDATE;
    opened = millis();
    status = "Ready";
    ArduinoOTA.begin();
    draw();
  }

  void close() { ArduinoOTA.end(); }

  // Returns true once the window has expired. A transfer blocks inside
  // handle(), which is safe here: nothing else needs to run during an update.
  bool tick() {
    if (os_state != OS_STATE_UPDATE) return false;
    ArduinoOTA.handle();
    return millis() - opened >= WINDOW;
  }

private:
  static constexpr unsigned long WINDOW = 300000;

  void configure() {
    configured = true;
    ArduinoOTA.setHostname("deskthing");
    ArduinoOTA.setPassword(setupPassword);
    ArduinoOTA.onStart([this]() { shownPercent = -1; });
    ArduinoOTA.onProgress([this](unsigned int done, unsigned int total) {
      const int percent = total ? static_cast<int>(done * 100ULL / total) : 0;
      if (shownPercent >= 0 && percent < shownPercent + 5) return; // Drawing slows the transfer.
      shownPercent = percent;
      drawProgress("Updating...", percent);
    });
    ArduinoOTA.onEnd([this]() { drawProgress("Done. Restarting...", 100); });
    ArduinoOTA.onError([this](ota_error_t error) {
      if (error == OTA_AUTH_ERROR) {
        status = "Wrong password"; // Must not extend the window.
      } else {
        status = "Failed. Try again.";
        opened = millis();
      }
      draw();
    });
  }

  void prepare() {
    display.clearDisplay();
    display.setFont();
    display.setTextSize(1);
    display.setTextColor(1);
    display.setTextWrap(false);
  }

  void draw() {
    prepare();
    display.setCursor(0, 0);
    display.print("Wireless update");
    display.setCursor(0, 14);
    display.print("IP: ");
    display.print(WiFi.localIP().toString());
    display.setCursor(0, 25);
    display.print("Pass: ");
    display.print(setupPassword);
    display.setCursor(0, 39);
    display.print(status);
    display.setCursor(0, 55);
    display.print("Click: cancel");
    display.display();
  }

  void drawProgress(const char* title, int percent) {
    prepare();
    display.setCursor(0, 8);
    display.print(title);
    display.drawRect(0, 24, SCREEN_WIDTH, 12, 1);
    display.fillRect(2, 26, (SCREEN_WIDTH - 4) * percent / 100, 8, 1);
    display.setCursor(0, 46);
    display.print("Do not unplug");
    display.display();
  }

  bool configured = false;
  int shownPercent = -1;
  unsigned long opened = 0;
  const char* status = "";
};
