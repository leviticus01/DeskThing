#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <cjson/cJSON.h>

struct WeatherForecast {
  bool success = false;
  int temp[3] = {};
  int low[3] = {};
  int high[3] = {};
  uint32_t date[3] = {};
  int feels = 0;
  char description[3][128] = {};
  char icon[3][8] = {};
  char error[64] = {};
};

// Validate into a temporary snapshot so partial/error responses cannot replace
// the last good forecast. This parser is shared with the native regression tests.
inline bool parseWeather(const char* payload, WeatherForecast& result) {
  std::unique_ptr<cJSON, decltype(&cJSON_Delete)> json(
      cJSON_ParseWithOpts(payload, nullptr, true), cJSON_Delete);
  auto field = [](const cJSON* object, const char* name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
  };
  auto number = [](const cJSON* value, double minimum, double maximum) {
    return cJSON_IsNumber(value) && std::isfinite(value->valuedouble) &&
           value->valuedouble >= minimum && value->valuedouble <= maximum;
  };
  auto weatherEntry = [&field](const cJSON* value, char* description, char* icon) {
    if (!cJSON_IsArray(value) || cJSON_GetArraySize(value) < 1) return false;
    const cJSON* entry = cJSON_GetArrayItem(value, 0);
    const cJSON* desc = field(entry, "description");
    const cJSON* code = field(entry, "icon");
    if (!cJSON_IsObject(entry) || !cJSON_IsString(desc) || !cJSON_IsString(code)) return false;
    size_t descLen = std::strlen(desc->valuestring);
    size_t codeLen = std::strlen(code->valuestring);
    if (!descLen || descLen >= 128 || !codeLen || codeLen >= 8) return false;
    std::memcpy(description, desc->valuestring, descLen + 1);
    std::memcpy(icon, code->valuestring, codeLen + 1);
    return true;
  };
  if (!cJSON_IsObject(json.get())) return false;
  const cJSON* daily = field(json.get(), "daily");
  const cJSON* current = field(json.get(), "current");
  if (!cJSON_IsArray(daily) || cJSON_GetArraySize(daily) < 3 || !cJSON_IsObject(current)) return false;
  WeatherForecast candidate;
  for (int i = 0; i < 3; ++i) {
    const cJSON* day = cJSON_GetArrayItem(daily, i);
    const cJSON* temp = field(day, "temp");
    const cJSON* date = field(day, "dt");
    const cJSON* daytime = field(temp, "day");
    const cJSON* low = field(temp, "min");
    const cJSON* high = field(temp, "max");
    if (!cJSON_IsObject(day) || !cJSON_IsObject(temp) ||
        !number(date, 1704067200, 4294967295.0) || std::floor(date->valuedouble) != date->valuedouble ||
        !number(daytime, -200, 200) || !number(low, -200, 200) || !number(high, -200, 200) ||
        low->valuedouble > high->valuedouble ||
        !weatherEntry(field(day, "weather"), candidate.description[i], candidate.icon[i])) return false;
    candidate.date[i] = static_cast<uint32_t>(date->valuedouble);
    candidate.temp[i] = static_cast<int>(std::lround(daytime->valuedouble));
    candidate.low[i] = static_cast<int>(std::lround(low->valuedouble));
    candidate.high[i] = static_cast<int>(std::lround(high->valuedouble));
  }
  const cJSON* temp = field(current, "temp");
  const cJSON* feels = field(current, "feels_like");
  if (!number(temp, -200, 200) || !number(feels, -250, 250) ||
      !weatherEntry(field(current, "weather"), candidate.description[0], candidate.icon[0])) return false;
  candidate.temp[0] = static_cast<int>(std::lround(temp->valuedouble));
  candidate.feels = static_cast<int>(std::lround(feels->valuedouble));
  candidate.success = true;
  result = candidate;
  return true;
}
