#include <cassert>
#include <cstddef>
#include <functional>
#include <iostream>
#include <string>
#include "../src/runtime_helpers.h"
#include "../src/device_config.h"
#include "../src/weather_data.h"

// Exercise the real animation/settings/image implementations with a fake OLED
// and controllable millis(), without connecting to a device.
unsigned long testMillis = 0;
unsigned long millis() { return testMillis; }
constexpr int OS_STATE_SETTINGS = 0, OS_STATE_ANIM = 3, OS_STATE_UPDATE = 7;
constexpr int SCREEN_WIDTH = 128, SCREEN_HEIGHT = 64;
int os_state = 0;
struct FakeDisplay {
  int frames = 0;
  int textSize = 2;
  int barWidth = 0;
  void clearDisplay() {}
  void drawBitmap(int, int, const uint8_t*, int, int, int) {}
  void display() { ++frames; }
  void setFont() {}
  void setTextSize(int size) { textSize = size; }
  void setTextColor(int) {}
  void setTextWrap(bool) {}
  void setCursor(int, int) {}
  void drawRect(int, int, int, int, int) {}
  void fillRect(int, int, int width, int, int) { barWidth = width; }
  template<typename T> void print(T) {}
} display;
struct FakeIP { const char* toString() { return "192.168.1.10"; } };
struct FakeWiFi { FakeIP localIP() { return {}; } } WiFi;
char setupPassword[9] = "abcd2345";
enum ota_error_t { OTA_AUTH_ERROR, OTA_RECEIVE_ERROR };
struct FakeOTA {
  bool listening = false;
  int configured = 0;
  std::string password;
  std::function<void()> start, end_;
  std::function<void(unsigned int, unsigned int)> progress;
  std::function<void(ota_error_t)> error;
  void setHostname(const char*) { ++configured; }
  void setPassword(const char* value) { password = value; }
  void onStart(std::function<void()> f) { start = f; }
  void onEnd(std::function<void()> f) { end_ = f; }
  void onProgress(std::function<void(unsigned int, unsigned int)> f) { progress = f; }
  void onError(std::function<void(ota_error_t)> f) { error = f; }
  void begin() { listening = true; }
  void end() { listening = false; }
  void handle() { assert(listening); }
} ArduinoOTA;
uint8_t frameA[1024] = {}, frameB[1024] = {};
const uint8_t* anim0[] = {frameA, frameB};
const uint8_t* anim1[] = {frameA, frameB};
const uint8_t* anim2[] = {frameA, frameB};
#define PROGMEM
#include "../src/images.h"
#include "../src/os_anim.h"
#include "../src/os_settings.h"
#include "../src/os_update.h"

void testSetupBody() {
  const std::string json = R"({"ssid":"Desk WiFi","password":"password123","apiKey":"abc123"})";
  for (size_t split = 1; split < json.size(); ++split) {
    SetupBody body;
    body.begin(json.size());
    body.append(reinterpret_cast<const uint8_t*>(json.data()), split, 0, json.size());
    body.append(reinterpret_cast<const uint8_t*>(json.data() + split), json.size() - split, split, json.size());
    assert(!body.error && body.received == json.size() && json == body.text);
  }
  SetupBody body;
  std::string maximum(MAX_SETUP_BODY, 'x');
  body.begin(maximum.size());
  for (size_t i = 0; i < maximum.size(); ++i)
    body.append(reinterpret_cast<const uint8_t*>(maximum.data() + i), 1, i, maximum.size());
  assert(!body.error && body.received == MAX_SETUP_BODY && body.text[MAX_SETUP_BODY] == '\0');
  body.begin(MAX_SETUP_BODY + 1);
  assert(body.error == 413);
  body.begin(0);
  assert(body.error == 413);
  body.begin(3);
  const uint8_t bytes[] = {'a', 'b', 'c', 'd'}; // Deliberately no terminator.
  body.append(bytes, 3, 0, 3);
  assert(!body.error && std::strcmp(body.text, "abc") == 0);
  body.append(bytes, 1, 3, 3);
  assert(body.error == 400);
  body.begin(3);
  body.append(bytes, 1, 1, 3);
  assert(body.error == 400);
  body.begin(3);
  body.append(bytes, 1, 0, 4);
  assert(body.error == 400);
  body.begin(3);
  const uint8_t nullBytes[] = {'a', 0, 'b'};
  body.append(nullBytes, 3, 0, 3);
  assert(body.error == 400);
  assert(validPassword(""));
  assert(!validPassword("short"));
  assert(validPassword("12345678"));
  assert(validPassword(std::string(63, 'x').c_str()));
  assert(validPassword(std::string(64, 'a').c_str()));
  assert(!validPassword(std::string(64, 'z').c_str()));
  assert(!validPassword(std::string(65, 'a').c_str()));
}

std::string fixture() {
  std::string day = R"({"dt":1792152000,"temp":{"day":71.6,"min":58.2,"max":79.1},"weather":[{"description":"light rain","icon":"10d"}]})";
  return R"({"current":{"temp":72.9,"feels_like":74.1,"weather":[{"description":"clear sky","icon":"01d"}]},"daily":[)" +
      day + "," + day + "," + day + "]}";
}

void testWeather() {
  WeatherForecast result;
  std::string valid = fixture();
  assert(parseWeather(valid.c_str(), result));
  assert(result.success && result.temp[0] == 73 && result.temp[1] == 72 && result.feels == 74);
  assert(result.low[1] == 58 && result.high[1] == 79);
  assert(std::strcmp(result.description[0], "clear sky") == 0);
  assert(result.date[2] == 1792152000);
  auto rejects = [&result](const std::string& payload) {
    unsigned char before[sizeof(result)];
    std::memcpy(before, &result, sizeof(result));
    assert(!parseWeather(payload.c_str(), result));
    assert(std::memcmp(before, &result, sizeof(result)) == 0); // Cached data survives failure.
  };
  WeatherForecast cold;
  std::string negative = valid;
  negative.replace(negative.find("72.9"), 4, "-5.6");
  assert(parseWeather(negative.c_str(), cold) && cold.temp[0] == -6);
  rejects("{}");
  rejects(R"({"cod":401,"message":"Invalid API key"})");
  rejects("not json");
  rejects(valid.substr(0, valid.size() - 1));
  rejects(valid + " trailing garbage");
  auto malformed = [&valid](const char* from, const char* to) {
    std::string changed = valid;
    size_t pos = changed.find(from);
    assert(pos != std::string::npos);
    changed.replace(pos, std::strlen(from), to);
    return changed;
  };
  rejects(malformed("72.9", "\"72.9\""));
  rejects(malformed("72.9", "1e999"));
  rejects(malformed("72.9", "500"));
  rejects(malformed("1792152000", "null"));
  rejects(malformed("1792152000", "1792152000.5"));
  rejects(malformed("58.2", "99"));
  rejects(malformed("\"clear sky\"", "null"));
  rejects(malformed("\"01d\"", "\"\""));
  rejects(malformed("\"01d\"", "\"oversized\""));
  std::string longDescription(128, 'x');
  rejects(malformed("clear sky", longDescription.c_str()));
  cJSON* shortDaily = cJSON_Parse(valid.c_str());
  cJSON_DeleteItemFromArray(cJSON_GetObjectItem(shortDaily, "daily"), 2);
  char* text = cJSON_PrintUnformatted(shortDaily);
  rejects(text);
  cJSON_free(text);
  cJSON_Delete(shortDaily);
}

void testScreens() {
  char timeText[8];
  formatClockTime(timeText, 0, 5);
  assert(std::strcmp(timeText, "12:05a") == 0);
  formatClockTime(timeText, 12, 0);
  assert(std::strcmp(timeText, "12:00p") == 0);
  formatClockTime(timeText, 13, 9);
  assert(std::strcmp(timeText, "01:09p") == 0);
  formatClockTime(timeText, 23, 59);
  assert(std::strcmp(timeText, "11:59p") == 0);

  AnimationScreen animation;
  display.frames = 0;
  testMillis = 0;
  animation.play(0, 50, 2);
  assert(display.frames == 1 && !animation.tick());
  testMillis = 49;
  assert(!animation.tick() && display.frames == 1);
  testMillis = 50;
  assert(!animation.tick() && display.frames == 2);
  testMillis = 100;
  assert(!animation.tick() && display.frames == 3);
  testMillis = 150;
  assert(!animation.tick() && display.frames == 4);
  testMillis = 200;
  assert(animation.tick() && display.frames == 4);
  testMillis = 0xfffffff0UL;
  animation.play(0, 50, 1);
  testMillis += 50; // Unsigned wraparound, as on the ESP32.
  assert(!animation.tick());
  os_state = OS_STATE_SETTINGS;
  testMillis += 500;
  assert(!animation.tick()); // Interrupted animations cannot overwrite settings.

  SettingsScreen settings;
  display.textSize = 2;
  settings.open();
  assert(display.textSize == 1 && settings.getSelectPosition() == SettingsScreen::EXIT);
  settings.selectNext();
  assert(settings.getSelectPosition() == SettingsScreen::SETUP);
  settings.selectNext();
  assert(settings.getSelectPosition() == SettingsScreen::UPDATE);
  settings.selectNext();
  assert(settings.getSelectPosition() == SettingsScreen::RESET_WIFI);
  testMillis += 29999;
  assert(!settings.timedOut());
  settings.selectNext(); // Any press restarts the idle timer.
  testMillis += 29999;
  assert(!settings.timedOut());
  testMillis += 1;
  assert(settings.timedOut());
  os_state = OS_STATE_ANIM;
  assert(!settings.timedOut()); // Other screens are never interrupted.
}

void testUpdateScreen() {
  UpdateScreen update;
  os_state = OS_STATE_SETTINGS;
  assert(!update.tick() && !ArduinoOTA.listening); // Closed until opened from the menu.
  testMillis = 1000;
  update.open();
  assert(os_state == OS_STATE_UPDATE && ArduinoOTA.listening && ArduinoOTA.password == setupPassword);
  testMillis += 200000;
  ArduinoOTA.error(OTA_AUTH_ERROR); // Password guesses must not keep the window open.
  testMillis += 99999;
  assert(!update.tick());
  testMillis += 1;
  assert(update.tick());
  update.close();
  assert(!ArduinoOTA.listening);

  update.open();
  assert(ArduinoOTA.configured == 1);
  ArduinoOTA.start();
  display.frames = 0;
  for (unsigned int done = 0; done <= 1400000; done += 1400) ArduinoOTA.progress(done, 1400000);
  assert(display.frames == 21 && display.barWidth == 124); // One draw per 5 percent.
  ArduinoOTA.start(); // A retry starts again from zero.
  ArduinoOTA.progress(0, 1400000);
  assert(display.barWidth == 0);
  testMillis += 299999;
  ArduinoOTA.error(OTA_RECEIVE_ERROR); // An interrupted transfer gets time to retry.
  testMillis += 299999;
  assert(!update.tick());
  update.close();
}

void testDeviceConfig() {
  for (const char* good : {"0", "40.7128", "-74.0060", "90", "-90"}) assert(validCoordinate(good, 90));
  for (const char* bad : {"", "-", ".", "90.01", "-91", "1e1", "0x10", "nan", "1.2.3", "1-2", "40,7", "1&appid=x",
                          "40.71280000000000"}) assert(!validCoordinate(bad, 90));
  for (const char* good : {"UTC0", "PKT-5", "IST-5:30", "NZST-12NZDT,M9.5.0,M4.1.0/3", LEGACY_TIMEZONE})
    assert(validTimezone(good));
  for (const char* bad : {"", "EST", "UT0", "America/New_York", "<+08>-8", "UTC0;x", "UTC 0"}) assert(!validTimezone(bad));
  assert(!validTimezone(("UTC0" + std::string(60, '0')).c_str()));

  DeviceConfigV1 old = {};
  old.version = 1;
  copyText(old.ssid, "Desk WiFi");
  copyText(old.password, "password123");
  copyText(old.apiKey, "abc123");
  DeviceConfig config;
  assert(std::strcmp(config.timezone, "UTC0") == 0);
  assert(decodeConfig(&old, sizeof(old), config)); // Upgrades keep credentials and the old time zone.
  assert(config.version == 3 && config.units == 'F' && std::strcmp(config.ssid, "Desk WiFi") == 0 &&
         std::strcmp(config.password, "password123") == 0 && std::strcmp(config.apiKey, "abc123") == 0 &&
         std::strcmp(config.timezone, LEGACY_TIMEZONE) == 0 && !config.latitude[0]);
  copyText(config.latitude, "40.7128");
  copyText(config.longitude, "-74.0060");
  DeviceConfig loaded;
  assert(decodeConfig(&config, sizeof(config), loaded) && std::memcmp(&config, &loaded, sizeof(config)) == 0);

  DeviceConfigV2 second = {};
  second.version = 2;
  copyText(second.ssid, "Desk WiFi");
  copyText(second.password, "password123");
  copyText(second.apiKey, "abc123");
  copyText(second.latitude, "40.7128");
  copyText(second.longitude, "-74.0060");
  copyText(second.timezone, "PKT-5");
  // Bytes after the last field can hold anything in flash; units must not use them.
  unsigned char raw[sizeof(second)];
  std::memcpy(raw, &second, sizeof(second));
  std::memset(raw + offsetof(DeviceConfigV2, timezone) + sizeof(second.timezone), 'C',
              sizeof(second) - offsetof(DeviceConfigV2, timezone) - sizeof(second.timezone));
  DeviceConfig upgraded;
  assert(decodeConfig(raw, sizeof(raw), upgraded));
  assert(upgraded.version == 3 && upgraded.units == 'F' && std::strcmp(upgraded.ssid, "Desk WiFi") == 0 &&
         std::strcmp(upgraded.password, "password123") == 0 && std::strcmp(upgraded.apiKey, "abc123") == 0 &&
         std::strcmp(upgraded.latitude, "40.7128") == 0 && std::strcmp(upgraded.longitude, "-74.0060") == 0 &&
         std::strcmp(upgraded.timezone, "PKT-5") == 0);

  DeviceConfig bad = config;
  bad.units = 'K';
  assert(!decodeConfig(&bad, sizeof(bad), loaded));
  bad = config;
  bad.version = 4;
  assert(!decodeConfig(&bad, sizeof(bad), loaded));
  bad = config;
  std::memset(bad.timezone, 'x', sizeof(bad.timezone));
  assert(!decodeConfig(&bad, sizeof(bad), loaded));
  old.version = 2;
  assert(!decodeConfig(&old, sizeof(old), loaded));
  assert(!decodeConfig(&config, sizeof(config) - 1, loaded) && !decodeConfig(&config, 0, loaded));
  assert(std::memcmp(&config, &loaded, sizeof(config)) == 0);

  DeviceConfig incoming;
  incoming.timezone[0] = '\0';
  incoming.units = '\0';
  config.units = 'C';
  keepSavedValues(incoming, config);
  assert(std::memcmp(&incoming, &config, sizeof(config)) == 0);
  DeviceConfig changed;
  copyText(changed.ssid, "Open Cafe");
  copyText(changed.latitude, "51.5");
  copyText(changed.longitude, "-0.12");
  copyText(changed.timezone, "GMT0BST,M3.5.0/1,M10.5.0");
  changed.units = 'F';
  keepSavedValues(changed, config);
  assert(changed.units == 'F');
  assert(!changed.password[0]); // A new open network must not inherit the old password.
  assert(std::strcmp(changed.latitude, "51.5") == 0 && std::strcmp(changed.apiKey, "abc123") == 0 &&
         std::strcmp(changed.timezone, "GMT0BST,M3.5.0/1,M10.5.0") == 0);
}

int main() {
  testSetupBody();
  testWeather();
  testScreens();
  testDeviceConfig();
  testUpdateScreen();
  std::cout << "PASS: setup fragmentation/bounds, weather validation/cache, clock, animation, settings, saved config, wireless update\n";
}
