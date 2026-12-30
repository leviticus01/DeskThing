#include <header.h>
#include "runtime_helpers.h"

QueueHandle_t setupQueue;
std::atomic<bool> setupPending{false};
bool setupStarted = false;
bool hadConnection = false;
unsigned long lastWiFiAttempt = 0;
unsigned long retryDelay = 30000;
unsigned long restartStarted = 0;
bool restarting = false;
// Setup opened by a failed connection closes by itself once WiFi returns.
// Setup opened by the user, or by a missing network, waits for the user.
bool setupRequested = false;
unsigned long lastResumeCheck = 0;
unsigned long connectedSince = 0;
bool firmwareConfirmed = false;

void displaySetupScreen();
void startSetup(bool requested);

void messageScreen(const char* first, const char* second) {
  display.clearDisplay();
  display.setFont();
  display.setTextSize(1);
  display.setTextColor(1);
  display.setTextWrap(false);
  display.setCursor(0, 18);
  display.print(first);
  display.setCursor(0, 32);
  display.print(second);
  display.display();
}

// Tell the Arduino core not to approve new firmware at boot. Until
// confirmFirmware() runs, any restart returns to the previous version.
extern "C" bool verifyRollbackLater() { return true; }

void confirmFirmware() {
  if (firmwareConfirmed) return;
  firmwareConfirmed = true;
  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
      state == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();
    Serial.println("New firmware confirmed");
  }
}

void scheduleRestart(const char* reason) {
  confirmFirmware(); // The user got this far, so do not roll back on this restart.
  os_state = OS_STATE_RESTARTING;
  messageScreen(reason, "Restarting...");
  restartStarted = millis();
  restarting = true;
}

void showWeather() {
  weather.open();
  screenTime = 10000;
  previousScreenTime = millis();
}

void leaveSetup() {
  server.end();
  WiFi.softAPdisconnect(true);
  setupStarted = false;
  setupRequested = false;
  showWeather();
}

// Each device keeps its own random setup password, shown only on the OLED.
void loadSetupPassword() {
  constexpr char alphabet[] = "abcdefghjkmnpqrstuvwxyz23456789"; // No look-alikes.
  constexpr size_t length = sizeof(setupPassword) - 1;
  Preferences saved;
  const bool opened = saved.begin("credentials", false);
  String stored = opened ? saved.getString("setupPass", "") : "";
  if (stored.length() != length) {
    stored = "";
    for (size_t i = 0; i < length; ++i) stored += alphabet[esp_random() % (sizeof(alphabet) - 1)];
    if (opened) saved.putString("setupPass", stored);
  }
  if (opened) saved.end();
  copyText(setupPassword, stored.c_str());
}

void shortPress() {
  if (os_state == OS_STATE_SETTINGS) settings.selectNext();
  if (os_state == OS_STATE_SETUP && WiFi.status() == WL_CONNECTED && !setupPending.load()) {
    leaveSetup();
  }
  if (os_state == OS_STATE_UPDATE) {
    updateScreen.close();
    showWeather();
  }
}

void longPress() {
  switch (os_state) {
    case OS_STATE_WEATHER:
    case OS_STATE_CLOCK:
    case OS_STATE_ANIM:
      settings.open();
      break;
    case OS_STATE_CONNECTING:
      startSetup(true);
      break;
    case OS_STATE_SETTINGS:
      switch (settings.getSelectPosition()) {
        case SettingsScreen::SETUP:
          startSetup(true);
          break;
        case SettingsScreen::UPDATE:
          if (WiFi.status() == WL_CONNECTED) {
            confirmFirmware();
            updateScreen.open();
          } else {
            messageScreen("WiFi offline.", "Cannot update now.");
          }
          break;
        case SettingsScreen::RESTART:
          scheduleRestart("Restart requested.");
          break;
        case SettingsScreen::EXIT:
          showWeather();
          break;
        case SettingsScreen::RESET_WIFI: {
          // Only an explicit reset clears WiFi. Retain all other settings.
          Preferences saved;
          if (!saved.begin("credentials", false)) {
            messageScreen("Reset failed.", "Try again after reboot");
            break;
          }
          DeviceConfig cleared = deviceConfig;
          memset(cleared.ssid, 0, sizeof(cleared.ssid));
          memset(cleared.password, 0, sizeof(cleared.password));
          bool ok = saved.putBytes("config", &cleared, sizeof(cleared)) == sizeof(cleared);
          if (ok) {
            saved.remove("ssid");
            saved.remove("password");
            saved.remove("apiKey");
          }
          saved.end();
          if (!ok) {
            messageScreen("Reset failed.", "Try again after reboot");
            break;
          }
          deviceConfig = cleared;
          isWiFiConfigured = false;
          WiFi.disconnect(false, false);
          startSetup(true);
          break;
        }
      }
      break;
    default:
      break;
  }
}

void configureServer() {
  server.on("/", AsyncWebRequestMethod::HTTP_GET, [](AsyncWebServerRequest* request) {
    request->send(200, "text/html", html_settings);
  });
  server.on("/upload", AsyncWebRequestMethod::HTTP_POST, [](AsyncWebServerRequest* request) {
    auto* body = static_cast<SetupBody*>(request->_tempObject);
    if (!body) {
      request->send(400, "text/plain", "Missing request body or insufficient memory.");
      return;
    }
    if (body->error || body->received != body->total) {
      request->send(body->error ? body->error : 400, "text/plain", "Invalid or oversized request body.");
      return;
    }
    if (strstr(body->text, "\\u0000")) {
      request->send(400, "text/plain", "Null characters are not allowed.");
      return;
    }
    if (!jsonMutex) {
      request->send(503, "text/plain", "Setup is unavailable. Restart the device.");
      return;
    }
    xSemaphoreTake(jsonMutex, portMAX_DELAY);
    JSONVar parsed = JSON.parse(body->text);
    xSemaphoreGive(jsonMutex);
    if (JSON.typeof(parsed) != "object") {
      request->send(400, "text/plain", "Expected a JSON object.");
      return;
    }
    // Missing fields count as blank, which keeps the saved value.
    bool allText = true;
    auto field = [&parsed, &allText](const char* name) {
      if (!parsed.hasOwnProperty(name)) return String();
      JSONVar value = parsed[name];
      if (JSON.typeof(value) != "string") {
        allText = false;
        return String();
      }
      return String(static_cast<const char*>(value));
    };
    String newSSID = field("ssid");
    String newPassword = field("password");
    String newKey = field("apiKey");
    String newLatitude = field("latitude");
    String newLongitude = field("longitude");
    String newTimezone = field("timezone");
    String newUnits = field("units");
    newKey.trim();
    newLatitude.trim();
    newLongitude.trim();
    newTimezone.trim();
    if (!allText) {
      request->send(400, "text/plain", "All settings must be text.");
      return;
    }
    if (newSSID.isEmpty() && (!isWiFiConfigured.load() || !newPassword.isEmpty())) {
      request->send(400, "text/plain", "Enter the WiFi network name.");
      return;
    }
    if (newSSID.length() > 32 || !validPassword(newPassword.c_str()) || newKey.length() > 128) {
      request->send(400, "text/plain", "Check SSID (up to 32 bytes), WiFi password, and API key (up to 128 bytes).");
      return;
    }
    for (size_t i = 0; i < newKey.length(); ++i) {
      if (!isalnum(static_cast<unsigned char>(newKey[i]))) {
        request->send(400, "text/plain", "API key must contain only letters and numbers.");
        return;
      }
    }
    if ((!newLatitude.isEmpty() || !newLongitude.isEmpty()) &&
        (!validCoordinate(newLatitude.c_str(), 90) || !validCoordinate(newLongitude.c_str(), 180))) {
      request->send(400, "text/plain", "Enter both latitude (-90 to 90) and longitude (-180 to 180) as decimals.");
      return;
    }
    if (!newTimezone.isEmpty() && !validTimezone(newTimezone.c_str())) {
      request->send(400, "text/plain", "Time zone must be a POSIX TZ string such as UTC0 or PKT-5.");
      return;
    }
    if (!newUnits.isEmpty() && newUnits != "F" && newUnits != "C") {
      request->send(400, "text/plain", "Temperature units must be F or C.");
      return;
    }
    if (setupPending.exchange(true)) {
      request->send(409, "text/plain", "A setup request is already being processed.");
      return;
    }
    DeviceConfig config;
    copyText(config.ssid, newSSID.c_str());
    copyText(config.password, newPassword.c_str());
    copyText(config.apiKey, newKey.c_str());
    copyText(config.latitude, newLatitude.c_str());
    copyText(config.longitude, newLongitude.c_str());
    copyText(config.timezone, newTimezone.c_str());
    config.units = newUnits.isEmpty() ? '\0' : newUnits[0];
    if (!setupQueue || xQueueSend(setupQueue, &config, 0) != pdTRUE) {
      setupPending = false;
      request->send(503, "text/plain", "Setup is unavailable. Please retry.");
      return;
    }
    request->send(202, "text/plain", "Settings accepted. The device will save them and restart shortly.");
  }, nullptr, [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
    if (index == 0 && !request->_tempObject) {
      // The server frees _tempObject when the request ends, including disconnects.
      auto* body = static_cast<SetupBody*>(calloc(1, sizeof(SetupBody)));
      request->_tempObject = body;
      if (!body) return;
      body->begin(total);
    }
    auto* body = static_cast<SetupBody*>(request->_tempObject);
    if (body) body->append(data, len, index, total);
  });
}

void displaySetupScreen() {
  display.clearDisplay();
  display.setFont();
  display.setTextSize(1);
  display.setTextColor(1);
  display.setTextWrap(false);
  display.setCursor(0, 0);
  display.print("WiFi setup");
  display.setCursor(0, 10);
  display.print("SSID:");
  display.print(SETUP_SSID);
  display.setCursor(0, 20);
  display.print("Pass:");
  display.print(setupPassword);
  display.setCursor(0, 32);
  display.print("Browse to:");
  display.setCursor(0, 42);
  display.print(WiFi.softAPIP());
  if (WiFi.status() == WL_CONNECTED) {
    display.setCursor(0, 54);
    display.print("Click: resume online");
  }
  display.display();
}

void startSetup(bool requested) {
  os_state = OS_STATE_SETUP;
  setupRequested = requested;
  if (!setupStarted) {
    WiFi.mode(WIFI_AP_STA);
    if (!WiFi.softAP(SETUP_SSID, setupPassword)) {
      messageScreen("Setup AP failed.", "Restart to retry.");
      return;
    }
    server.begin();
    setupStarted = true;
  }
  displaySetupScreen();
}

void setup() {
  Serial.begin(115200);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("SSD1306 allocation failed");
    for (;;) delay(1000);
  }
  display.setRotation(2);
  pinMode(BUTTON_PIN, INPUT); // Preserve the existing external-resistor wiring.
  button.attachClick(shortPress);
  button.attachLongPressStart(longPress);
  setupQueue = xQueueCreate(1, sizeof(DeviceConfig));
  jsonMutex = xSemaphoreCreateMutex();
  configureServer(); // Register handlers before listening.

  uint8_t stored[sizeof(DeviceConfig)];
  preferences.begin("credentials", true);
  const size_t storedSize = preferences.getBytesLength("config");
  if (!storedSize || storedSize > sizeof(stored) ||
      preferences.getBytes("config", stored, sizeof(stored)) != storedSize ||
      !decodeConfig(stored, storedSize, deviceConfig)) {
    // Oldest format: separate keys. Rewritten when the user next saves settings.
    copyText(deviceConfig.ssid, preferences.getString("ssid", "").c_str());
    copyText(deviceConfig.password, preferences.getString("password", "").c_str());
    copyText(deviceConfig.apiKey, preferences.getString("apiKey", "").c_str());
    if (deviceConfig.ssid[0]) copyText(deviceConfig.timezone, LEGACY_TIMEZONE);
  }
  preferences.end();
  isWiFiConfigured = deviceConfig.ssid[0] != '\0';
  WiFi.mode(WIFI_STA);
  loadSetupPassword(); // After WiFi starts, so esp_random() has a true entropy source.
  configTzTime(deviceConfig.timezone, "time.nist.gov", "pool.ntp.org");
  randomSeed(esp_random());
  if (isWiFiConfigured) {
    messageScreen("WiFi connecting...", "Hold button: setup");
    WiFi.begin(deviceConfig.ssid, deviceConfig.password);
    lastWiFiAttempt = millis();
  } else {
    startSetup(true);
  }
}

void loop() {
  button.tick();
  DeviceConfig incoming;
  if (!restarting && setupQueue && xQueueReceive(setupQueue, &incoming, 0) == pdTRUE) {
    keepSavedValues(incoming, deviceConfig);
    Preferences saved;
    bool opened = saved.begin("credentials", false);
    bool ok = opened && saved.putBytes("config", &incoming, sizeof(incoming)) == sizeof(incoming);
    if (ok) {
      // Remove obsolete plaintext copies only after the replacement is saved.
      saved.remove("ssid");
      saved.remove("password");
      saved.remove("apiKey");
    }
    if (opened) saved.end();
    if (ok) {
      scheduleRestart("Settings saved.");
    } else {
      setupPending = false;
      messageScreen("Saving failed.", "Retry setup in browser");
    }
  }
  if (restarting) {
    if (millis() - restartStarted >= 5000) ESP.restart();
    return;
  }

  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && !hadConnection) {
    connectedSince = millis();
    retryDelay = 30000;
    if (os_state == OS_STATE_CONNECTING) {
      weather.open();
      previousScreenTime = millis();
    }
    if (os_state == OS_STATE_SETUP) displaySetupScreen();
  }
  if (!connected && hadConnection && os_state == OS_STATE_SETUP) displaySetupScreen();
  hadConnection = connected;
  if (isWiFiConfigured && !connected && millis() - lastWiFiAttempt >= retryDelay) {
    // Recovery retains saved credentials. Setup remains available during retries.
    if (os_state == OS_STATE_CONNECTING) startSetup(false);
    WiFi.disconnect(false, false);
    WiFi.begin(deviceConfig.ssid, deviceConfig.password);
    lastWiFiAttempt = millis();
    retryDelay = retryDelay < 150000 ? retryDelay * 2 : 300000;
  }

  if (os_state == OS_STATE_SETUP && connected && !setupRequested && !setupPending.load() &&
      millis() - lastResumeCheck >= 1000) {
    lastResumeCheck = millis();
    // Do not close setup while someone is joined to it.
    if (WiFi.softAPgetStationNum() == 0) leaveSetup();
  }
  if (settings.timedOut()) showWeather();
  if (updateScreen.tick()) {
    updateScreen.close();
    showWeather();
  }
  // Staying online proves that a further wireless update is possible.
  if (connected && millis() - connectedSince >= 10000) confirmFirmware();

  weather.tick();
  clockScreen.tick();
  if (animScreen.tick()) {
    clockScreen.open();
    previousScreenTime = millis();
    screenTime = 10000;
  }
  if (millis() - previousScreenTime >= screenTime) {
    previousScreenTime = millis();
    switch (os_state) {
      case OS_STATE_WEATHER:
        screenTime = 10000;
        if (weather.getSelectPosition() == 0) animScreen.play(random(0, 3), 50, 3);
        else clockScreen.open();
        break;
      case OS_STATE_CLOCK:
        weather.selectNext();
        screenTime = weather.getSelectPosition() > 0 ? 5000 : 10000;
        break;
      default:
        break;
    }
  }
  if (os_state == OS_STATE_WEATHER) weather.scrollTextTick();
  delay(1); // Yield to network tasks without delaying input polling.
}
