#pragma once
// Libraries
#include <Arduino.h>
#include <WiFi.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ESPAsyncWebServer.h>
#include <OneButton.h>
#include <Arduino_JSON.h>
#include <Preferences.h>
#include <ArduinoOTA.h>
#include <esp_ota_ops.h>
#include <time.h>
#include <atomic>
#include <esp_http_client.h>
#include <sdkconfig.h>
// Arduino ships a different esp_crt_bundle.h with the same filename. Use the
// IDF entry point and its configured full root bundle, without that collision.
extern "C" esp_err_t esp_crt_bundle_attach(void* conf);
#if !CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
#error "A trusted certificate bundle is required for weather HTTPS"
#endif
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

// cJSON's parser keeps a global error location; serialize parsing across tasks.
SemaphoreHandle_t jsonMutex = nullptr;

// Extra Headers
#include "pgmspace.h"
#include "device_config.h"
#include "html_settings.h"

// Fonts
#include "FreeMonoBoldOblique12pt7b.h"
#include "FreeMonoBoldOblique18pt7b.h"

// Definitions
#define SCREEN_WIDTH 128  // OLED display width, in pixels
#define SCREEN_HEIGHT 64  // OLED display height, in pixels
#define BUTTON_PIN 20     // Button Connected to GPIO20 (D7)
#define OLED_RESET -1  // Reset pin # (or -1 if sharing Arduino reset pin)
#define API_CALL_DELAY 300000 // This amount of time must elapse between API calls

// OS States
#define OS_STATE_SETTINGS 0
#define OS_STATE_WEATHER 1
#define OS_STATE_CLOCK 2
#define OS_STATE_ANIM 3
#define OS_STATE_SETUP 4
#define OS_STATE_CONNECTING 5
#define OS_STATE_RESTARTING 6
#define OS_STATE_UPDATE 7

// Initialize OS state and selection
int os_state = OS_STATE_CONNECTING;

// Preferences (saves between flashes)
Preferences preferences;

// Saved settings. Only the loop task writes these after startup.
DeviceConfig deviceConfig;
std::atomic<bool> isWiFiConfigured{false}; // Also read by the web server task.
constexpr char SETUP_SSID[] = "DeskThing_Setup";
char setupPassword[9] = {}; // Random per device; see loadSetupPassword().

// Cycling through screens time
unsigned long previousScreenTime = 0;
unsigned long screenTime = 10000; // How long to stay on the current screen in ms

// Set up web server
AsyncWebServer server(80);

// Declaration for an SSD1306 display connected to I2C (SDA, SCL pins)
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// Set up button press library (for long/short press detection)
OneButton button(BUTTON_PIN, false);  // Active-high; existing external resistor wiring.

// Extra Files
#include <images.h>      // Images
#include <anims.h> // Animations
#include <os_settings.h> // Settings menu class
#include <os_weather.h>  // Weather class
#include <os_clock.h> // Clock class
#include <os_anim.h> // Animation class
#include <os_update.h> // Wireless update class


// Screen classes
WeatherScreen weather;
SettingsScreen settings;
ClockScreen clockScreen;
AnimationScreen animScreen;
UpdateScreen updateScreen;
