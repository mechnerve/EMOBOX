#pragma once
#include <Arduino.h>
extern std::map<std::string, std::vector<uint8_t>> g_nvs;
class Preferences {
 public:
  bool begin(const char* ns, bool ro = false) { ns_ = ns; if (ro) { for (auto& kv : g_nvs) if (kv.first.rfind(ns_ + ":", 0) == 0) return true; return false; } return true; }
  void end() {}
  void clear() { for (auto it = g_nvs.begin(); it != g_nvs.end();) it = it->first.rfind(ns_ + ":", 0) == 0 ? g_nvs.erase(it) : std::next(it); }
  template <class T> size_t put(const char* k, T v) { std::vector<uint8_t> b((uint8_t*)&v, (uint8_t*)&v + sizeof v); g_nvs[key(k)] = b; return sizeof v; }
  template <class T> T get(const char* k, T d) { auto it = g_nvs.find(key(k)); if (it == g_nvs.end()) return d; T v; memcpy(&v, it->second.data(), sizeof v); return v; }
  size_t putString(const char* k, const char* v) { g_nvs[key(k)] = std::vector<uint8_t>(v, v + strlen(v) + 1); return strlen(v); }
  String getString(const char* k, const char* d) { auto it = g_nvs.find(key(k)); return it == g_nvs.end() ? String(d) : String((const char*)it->second.data()); }
  size_t putUInt(const char* k, uint32_t v) { return put(k, v); }   uint32_t getUInt(const char* k, uint32_t d) { return get(k, d); }
  size_t putUChar(const char* k, uint8_t v) { return put(k, v); }   uint8_t getUChar(const char* k, uint8_t d) { return get(k, d); }
  size_t putBool(const char* k, bool v) { return put(k, v); }       bool getBool(const char* k, bool d) { return get(k, d); }
  size_t putShort(const char* k, int16_t v) { return put(k, v); }   int16_t getShort(const char* k, int16_t d) { return get(k, d); }
  size_t putBytes(const char* k, const void* v, size_t n) { g_nvs[key(k)] = std::vector<uint8_t>((const uint8_t*)v, (const uint8_t*)v + n); return n; }
  bool remove(const char* k) { return g_nvs.erase(key(k)) > 0; }
  size_t getBytesLength(const char* k) { auto it = g_nvs.find(key(k)); return it == g_nvs.end() ? 0 : it->second.size(); }
  size_t getBytes(const char* k, void* out, size_t n) { auto it = g_nvs.find(key(k)); if (it == g_nvs.end()) return 0; memcpy(out, it->second.data(), n); return n; }
 private:
  std::string key(const char* k) { return ns_ + ":" + k; }
  std::string ns_;
};
