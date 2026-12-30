#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cctype>

constexpr size_t MAX_SETUP_BODY = 2048;
struct SetupBody {
  size_t received;
  size_t total;
  int error;
  char text[MAX_SETUP_BODY + 1];

  void begin(size_t length) {
    received = 0;
    total = length;
    error = !length || length > MAX_SETUP_BODY ? 413 : 0;
    text[0] = '\0';
  }

  void append(const uint8_t* data, size_t len, size_t index, size_t length) {
    if (error) return;
    if (length != total || index != received || index > total || len > total - index ||
        (len && std::memchr(data, '\0', len))) {
      error = 400;
      return;
    }
    if (len) std::memcpy(text + index, data, len);
    received += len;
    text[received] = '\0';
  }
};

inline bool validPassword(const char* value) {
  size_t length = std::strlen(value);
  if (!length || (length >= 8 && length <= 63)) return true;
  if (length != 64) return false;
  for (size_t i = 0; i < length; ++i) {
    if (!std::isxdigit(static_cast<unsigned char>(value[i]))) return false;
  }
  return true;
}

inline void formatClockTime(char (&text)[8], int hour, int minute) {
  std::snprintf(text, sizeof(text), "%02d:%02d%c", hour % 12 ? hour % 12 : 12,
                minute, hour >= 12 ? 'p' : 'a');
}
