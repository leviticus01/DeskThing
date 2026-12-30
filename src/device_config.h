#pragma once
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Layout written by the first firmware versions. Those always used US Eastern.
constexpr char LEGACY_TIMEZONE[] = "EST5EDT,M3.2.0/2,M11.1.0/2";
struct DeviceConfigV1 {
  uint32_t version;
  char ssid[33];
  char password[65];
  char apiKey[129];
};

// Stored in flash as raw bytes. Changing this layout requires a new version
// number and a migration in decodeConfig().
struct DeviceConfig {
  uint32_t version = 2;
  char ssid[33] = {};
  char password[65] = {};
  char apiKey[129] = {};
  char latitude[16] = {};
  char longitude[16] = {};
  char timezone[64] = "UTC0";
};
static_assert(sizeof(DeviceConfigV1) != sizeof(DeviceConfig), "Stored versions are told apart by size");

template <size_t N>
void copyText(char (&destination)[N], const char* source) {
  std::snprintf(destination, N, "%s", source);
}

template <size_t N>
bool isTerminated(const char (&text)[N]) {
  return std::memchr(text, '\0', N) != nullptr;
}

// Accept plain decimals only: the text is placed directly in the request URL.
inline bool validCoordinate(const char* value, double limit) {
  size_t length = std::strlen(value);
  if (!length || length >= sizeof(DeviceConfig::latitude) || std::strspn(value, "0123456789.-") != length) return false;
  char* end = nullptr;
  double number = std::strtod(value, &end);
  return end != value && *end == '\0' && std::fabs(number) <= limit;
}

// Basic shape check for a POSIX TZ string such as "UTC0" or
// "EST5EDT,M3.2.0/2,M11.1.0/2". The C library silently uses UTC for bad input.
inline bool validTimezone(const char* value) {
  size_t length = std::strlen(value);
  if (length >= sizeof(DeviceConfig::timezone)) return false;
  size_t i = 0;
  while (std::isalpha(static_cast<unsigned char>(value[i]))) ++i;
  if (i < 3 || i > 10) return false;
  if (value[i] == '+' || value[i] == '-') ++i;
  if (!std::isdigit(static_cast<unsigned char>(value[i]))) return false;
  for (; i < length; ++i) {
    if (!std::isalnum(static_cast<unsigned char>(value[i])) && !std::strchr("+-:,./", value[i])) return false;
  }
  return true;
}

// Decode a stored blob of either version. Leaves result unchanged on failure.
inline bool decodeConfig(const void* data, size_t size, DeviceConfig& result) {
  if (size == sizeof(DeviceConfig)) {
    DeviceConfig stored;
    std::memcpy(&stored, data, size);
    if (stored.version != 2 || !isTerminated(stored.ssid) || !isTerminated(stored.password) ||
        !isTerminated(stored.apiKey) || !isTerminated(stored.latitude) ||
        !isTerminated(stored.longitude) || !isTerminated(stored.timezone)) return false;
    result = stored;
    return true;
  }
  if (size == sizeof(DeviceConfigV1)) {
    DeviceConfigV1 stored;
    std::memcpy(&stored, data, size);
    if (stored.version != 1 || !isTerminated(stored.ssid) || !isTerminated(stored.password) ||
        !isTerminated(stored.apiKey)) return false;
    DeviceConfig migrated;
    copyText(migrated.ssid, stored.ssid);
    copyText(migrated.password, stored.password);
    copyText(migrated.apiKey, stored.apiKey);
    copyText(migrated.timezone, LEGACY_TIMEZONE);
    result = migrated;
    return true;
  }
  return false;
}

// Blank setup fields keep their saved values. A new SSID always brings its own
// password, because a blank password there means an open network.
inline void keepSavedValues(DeviceConfig& incoming, const DeviceConfig& saved) {
  if (!incoming.ssid[0]) {
    copyText(incoming.ssid, saved.ssid);
    copyText(incoming.password, saved.password);
  }
  if (!incoming.apiKey[0]) copyText(incoming.apiKey, saved.apiKey);
  if (!incoming.latitude[0] || !incoming.longitude[0]) {
    copyText(incoming.latitude, saved.latitude);
    copyText(incoming.longitude, saved.longitude);
  }
  if (!incoming.timezone[0]) copyText(incoming.timezone, saved.timezone);
}
