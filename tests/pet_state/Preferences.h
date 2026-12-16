#pragma once
#include <map>
#include <string>
#include <vector>
#include <cstring>
#include <cstdint>
class Preferences {
public:
  static std::map<std::string, int> data;
  static int writes;

#ifdef ARDUINO_ARCH_ESP32
  inline static std::vector<unsigned char> blob;
  size_t getBytesLength(const char*) { return blob.size(); }
  size_t getBytes(const char*, void* out, size_t n) {
    if (blob.size() != n) return 0;
    memcpy(out, blob.data(), n); return n;
  }
  size_t putBytes(const char*, const void* in, size_t n) {
    const auto* bytes = static_cast<const unsigned char*>(in);
    blob.assign(bytes, bytes+n); ++writes; return n;
  }
#endif
  // HighScores checks begin(); tests can make NVS unreadable.
  static bool& failBegin() { static bool fail = false; return fail; }
  bool begin(const char*, bool) { return !failBegin(); }
  void end() {}
  uint16_t getUShort(const char* key, uint16_t fallback) { return uint16_t(getInt(key, fallback)); }
  size_t putUShort(const char* key, uint16_t value) { putInt(key, value); return sizeof(uint16_t); }
  int getInt(const char* key, int fallback) { auto it = data.find(key); return it == data.end() ? fallback : it->second; }
  bool getBool(const char* key, bool fallback) { return getInt(key, fallback) != 0; }
  static bool& failWrites() { static bool fail = false; return fail; }
  size_t putInt(const char* key, int value) {
    if (failWrites()) return 0;
    data[key] = value;
    ++writes;
    return sizeof(value);
  }
  void putBool(const char* key, bool value) { putInt(key, value); }
};
