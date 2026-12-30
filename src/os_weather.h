#pragma once
#include "weather_data.h"

class WeatherScreen {
  public:
    void open();
    void selectNext();
    void scrollTextTick();
    void tick();
    int getSelectPosition();

  private:
    void drawScreen();
    void getData();
    void incrementSelectPosition();
    void loadIcon();
    using Forecast = WeatherForecast;
    struct Response {
      String body;
      bool oversized = false;
    };
    static esp_err_t receiveHTTP(esp_http_client_event_t* event);
    static void worker(void* context);
    Forecast fetch();
    QueueHandle_t results = nullptr;
    TaskHandle_t fetchTask = nullptr;
    bool pending = false;
    bool attempted = false;
    bool hasData = false;
    bool stale = false;
    unsigned long lastAttempt = 0;
    unsigned long lastSuccess = 0;
    unsigned long lastScroll = 0;
    size_t scrollPos = 0;
    String status = "Waiting for weather";
    int weather_tempForecast[3]; // Array for temps 0 = today, 1 = tomorrow, 2 = next day
    String weather_description[3]; // Array for descriptions 0 = today, 1 = tomorrow, 2 = next day
    String weather_iconForecast[3]; // Array for icons 0 = today, 1 = tomorrow, 2 = next day
    int weather_lowForecast[3]; // Array for lows 0 = today, 1 = tomorrow, 2 = next day
    int weather_highForecast[3]; // Array for highs 0 = today, 1 = tomorrow, 2 = next day
    int weather_feelCurrent;
    uint32_t weather_dateTime[3]; // Array for date time stuff
    int selectPosition = 0;
};

void WeatherScreen::open() {
  os_state = OS_STATE_WEATHER;
  selectPosition = 0;

  // get the weather data
  getData();

  // Draw the weather screen
  drawScreen();

}

void WeatherScreen::selectNext() {
  incrementSelectPosition();
  getData();
  drawScreen();
}

int WeatherScreen::getSelectPosition() {
  return selectPosition;
}

void WeatherScreen::drawScreen() {
  os_state = OS_STATE_WEATHER;
  
  display.clearDisplay();
  display.setFont();
  display.setTextSize(1);
  display.setTextColor(1);
  display.setTextWrap(false);
  scrollPos = 0;
  lastScroll = millis() - 200;
  if (!hasData) {
    display.setCursor(0, 18);
    display.print("Weather unavailable");
    display.setCursor(0, 32);
    display.print(status);
    display.display();
    return;
  }

  // Show current temperature
  display.setTextColor(1);
  display.setTextSize(2);
  display.setTextWrap(false);

  display.setCursor(0, 0);
  display.print(String(weather_tempForecast[selectPosition]) + deviceConfig.units);

  // High temperature
  display.setCursor(12, 30);
  display.print(String(weather_highForecast[selectPosition]) + deviceConfig.units);
  display.drawBitmap(3, 35, image_weather_high, 7, 4, 1);
  
  // Low temperature
  display.setCursor(72,30);
  display.print(String(weather_lowForecast[selectPosition]) + deviceConfig.units);
  display.drawBitmap(63, 35, image_weather_low, 7, 4, 1);

  display.setTextColor(1);
  display.setTextSize(2);
  display.setTextWrap(false);
  display.setCursor(0, 15);
  if (selectPosition == 0) {
    display.print("Feels " + String(weather_feelCurrent) + deviceConfig.units);
  } else if (selectPosition == 1) {
    display.print("Tomorrow");
  } else {
    const time_t day = weather_dateTime[selectPosition];
    struct tm local;
    localtime_r(&day, &local);
    char dayText[16];
    strftime(dayText, sizeof(dayText), "%A", &local);
    display.print(dayText);
  }

  loadIcon();
  if (stale || WiFi.status() != WL_CONNECTED) {
    display.setTextSize(1);
    display.setCursor(90, 0);
    display.print("STALE");
  }
  display.display();

}

void WeatherScreen::getData() {
  if (pending) return;
  if (!jsonMutex) {
    status = "Weather memory error";
    return;
  }
  if (!deviceConfig.apiKey[0]) {
    status = "Set API key in setup";
    return;
  }
  if (!deviceConfig.latitude[0] || !deviceConfig.longitude[0]) {
    status = "Set location in setup";
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    status = "WiFi offline";
    return;
  }
  if (time(nullptr) < 1704067200) {
    status = "Waiting for time"; // TLS certificate dates require synchronized time.
    return;
  }
  const unsigned long interval = stale || !hasData ? 30000 : API_CALL_DELAY;
  if (attempted && millis() - lastAttempt < interval) return;
  if (!results) results = xQueueCreate(1, sizeof(Forecast));
  if (!results || (!fetchTask && xTaskCreate(worker, "weather", 12288, this, 1, &fetchTask) != pdPASS)) {
    status = "Weather memory error";
    attempted = true;
    lastAttempt = millis();
    return;
  }
  pending = true;
  attempted = true;
  lastAttempt = millis();
  status = "Loading weather...";
  xTaskNotifyGive(fetchTask);
}

void WeatherScreen::tick() {
  Forecast update;
  if (pending && xQueueReceive(results, &update, 0) == pdTRUE) {
    pending = false;
    if (update.success) {
      for (int i = 0; i < 3; ++i) {
        weather_tempForecast[i] = update.temp[i];
        weather_lowForecast[i] = update.low[i];
        weather_highForecast[i] = update.high[i];
        weather_dateTime[i] = update.date[i];
        weather_description[i] = update.description[i];
        weather_iconForecast[i] = update.icon[i];
      }
      weather_feelCurrent = update.feels;
      hasData = true;
      stale = false;
      lastSuccess = millis();
      status = "";
    } else {
      stale = true;
      status = update.error;
      Serial.println(status); // Never log URLs containing the API key.
    }
    if (os_state == OS_STATE_WEATHER) drawScreen();
  }
  if (os_state == OS_STATE_WEATHER) {
    // A failure never advances lastSuccess or replaces a valid forecast.
    String previousStatus = status;
    if (!hasData || stale || millis() - lastSuccess >= API_CALL_DELAY) getData();
    if (!hasData && previousStatus != status) drawScreen();
  }
}

void WeatherScreen::worker(void* context) {
  auto* screen = static_cast<WeatherScreen*>(context);
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    Forecast result = screen->fetch();
    xQueueOverwrite(screen->results, &result);
  }
}

esp_err_t WeatherScreen::receiveHTTP(esp_http_client_event_t* event) {
  if (event->event_id != HTTP_EVENT_ON_DATA) return ESP_OK;
  auto* response = static_cast<Response*>(event->user_data);
  constexpr size_t maxResponse = 32768;
  if (event->data_len < 0 || static_cast<size_t>(event->data_len) > maxResponse - response->body.length()) {
    response->oversized = true;
    return ESP_FAIL;
  }
  if (!response->body.concat(static_cast<const char*>(event->data), event->data_len)) {
    response->oversized = true;
    return ESP_FAIL;
  }
  return ESP_OK;
}

WeatherScreen::Forecast WeatherScreen::fetch() {
  Forecast result;
  Response response;
  const String url = String("https://api.openweathermap.org/data/3.0/onecall?lat=") + deviceConfig.latitude +
      "&lon=" + deviceConfig.longitude + "&exclude=hourly,minutely,alerts&units=" +
      (deviceConfig.units == 'C' ? "metric" : "imperial") + "&appid=" + deviceConfig.apiKey;
  esp_http_client_config_t config = {};
  config.url = url.c_str();
  config.timeout_ms = 8000;
  config.disable_auto_redirect = true;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.event_handler = receiveHTTP;
  config.user_data = &response;
  esp_http_client_handle_t client = esp_http_client_init(&config);
  if (!client) {
    strlcpy(result.error, "Weather memory error", sizeof(result.error));
    return result;
  }
  const esp_err_t error = esp_http_client_perform(client);
  const int code = esp_http_client_get_status_code(client);
  esp_http_client_cleanup(client);
  if (error != ESP_OK || response.oversized) {
    strlcpy(result.error, "Weather request failed", sizeof(result.error));
    return result;
  }
  if (code != 200) {
    snprintf(result.error, sizeof(result.error), "Weather HTTP %d", code);
    return result;
  }
  xSemaphoreTake(jsonMutex, portMAX_DELAY);
  bool valid = parseWeather(response.body.c_str(), result);
  xSemaphoreGive(jsonMutex);
  if (!valid) {
    strlcpy(result.error, "Invalid weather data", sizeof(result.error));
    return result;
  }
  result.success = true;
  return result;
}

void WeatherScreen::loadIcon() {
  if (weather_iconForecast[selectPosition] == "01d" || weather_iconForecast[selectPosition] == "01n") {
    display.drawBitmap(50, 0, image_weather_sun, 15, 16, 1);
  } else if (weather_iconForecast[selectPosition] == "02d" || weather_iconForecast[selectPosition] == "02n") {
    display.drawBitmap(50, 0, image_weather_sunClouds, 17, 16, 1);
  } else if (weather_iconForecast[selectPosition] == "03d" || weather_iconForecast[selectPosition] == "03n") {
    display.drawBitmap(50, 0, image_weather_lightClouds, 17, 9, 1);
  } else if (weather_iconForecast[selectPosition] == "04d" || weather_iconForecast[selectPosition] == "04n") {
    display.drawBitmap(50, 0, image_weather_clouds, 22, 11, 1);
  } else if (weather_iconForecast[selectPosition] == "09d" || weather_iconForecast[selectPosition] == "09n") {
    display.drawBitmap(50, 0, image_weather_lightRain, 17, 16, 1);
  } else if (weather_iconForecast[selectPosition] == "10d" || weather_iconForecast[selectPosition] == "10n") {
    display.drawBitmap(50, 0, image_weather_rain, 17, 16, 1);
  } else if (weather_iconForecast[selectPosition] == "11d" || weather_iconForecast[selectPosition] == "11n") {
    display.drawBitmap(50, 0, image_weather_storm, 17, 16, 1);
  } else if (weather_iconForecast[selectPosition] == "13d" || weather_iconForecast[selectPosition] == "13n") {
    display.drawBitmap(50, 0, image_weather_snow, 15, 16, 1);
  } else if (weather_iconForecast[selectPosition] == "50d" || weather_iconForecast[selectPosition] == "50n") {
    display.drawBitmap(50, 0, image_weather_mist, 17, 13, 1);
  } else {
    display.drawBitmap(50, 0, image_weather_unknown, 15, 16, 1);
  }
}

void WeatherScreen::incrementSelectPosition() {
  selectPosition++;
  if (selectPosition >= 3) { // Max of 3 selectable items on screen
    selectPosition = 0;
  }
}

void WeatherScreen::scrollTextTick() {
  if (os_state != OS_STATE_WEATHER || !hasData || millis() - lastScroll < 200) return;
  lastScroll = millis();
  String text = weather_description[selectPosition];
  if (text.length()) text.setCharAt(0, toupper(static_cast<unsigned char>(text.charAt(0))));
  constexpr size_t visible = 10; // 10 characters at 12 pixels each fit a 128-pixel screen.
  if (text.length() > visible) {
    String cycle = text + "   ";
    String repeated = cycle + cycle;
    text = repeated.substring(scrollPos, scrollPos + visible);
    scrollPos = (scrollPos + 1) % cycle.length();
  }
  display.fillRect(0, 46, 128, 18, 0);
  display.setFont();
  display.setTextSize(2);
  display.setTextColor(1);
  display.setTextWrap(false);
  display.setCursor(0, 46);
  display.print(text);
  display.display();
}
