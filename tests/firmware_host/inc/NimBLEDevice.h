#pragma once
#include <Arduino.h>
extern std::vector<std::string> g_sent;     // every notify sent to the phone
extern int g_conns; extern std::string g_advName; extern bool g_advertising;
namespace NIMBLE_PROPERTY { enum : uint32_t { READ = 2, WRITE_NR = 4, WRITE = 8, NOTIFY = 16 }; }
struct NimBLEConnInfo { uint16_t getConnHandle() const { return 1; } };
struct NimBLEAttValue { std::string v; const uint8_t* data() const { return (const uint8_t*)v.data(); } size_t length() const { return v.size(); } };
class NimBLECharacteristic;
struct NimBLECharacteristicCallbacks { virtual ~NimBLECharacteristicCallbacks() {} virtual void onWrite(NimBLECharacteristic*, NimBLEConnInfo&) {} };
class NimBLECharacteristic {
 public:
  std::string uuid; std::string value; NimBLECharacteristicCallbacks* cb = nullptr;
  void setCallbacks(NimBLECharacteristicCallbacks* c) { cb = c; }
  void setValue(const char* s) { value = s; }
  void setValue(const uint8_t* d, size_t n) { value.assign((const char*)d, n); }
  NimBLEAttValue getValue() const { return {value}; }
  bool notify() { if (g_conns > 0) g_sent.push_back(value); return true; }
};
extern std::vector<NimBLECharacteristic*> g_chars;
class NimBLEService {
 public:
  NimBLECharacteristic* createCharacteristic(const char* u, uint32_t) { auto c = new NimBLECharacteristic; c->uuid = u; g_chars.push_back(c); return c; }
  bool start() { return true; }
};
class NimBLEServer;
struct NimBLEServerCallbacks { virtual ~NimBLEServerCallbacks() {} virtual void onConnect(NimBLEServer*, NimBLEConnInfo&) {} virtual void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) {} };
class NimBLEServer {
 public:
  NimBLEServerCallbacks* cb = nullptr;
  void setCallbacks(NimBLEServerCallbacks* c, bool) { cb = c; }
  void advertiseOnDisconnect(bool) {}
  NimBLEService* createService(const char*) { return new NimBLEService; }
  uint8_t getConnectedCount() const { return g_conns; }
  void updateConnParams(uint16_t, uint16_t, uint16_t, uint16_t, uint16_t) {}
};
extern NimBLEServer* g_server;
class NimBLEAdvertising {
 public:
  bool scanResp = false;
  void enableScanResponse(bool e) { scanResp = e; }
  bool addServiceUUID(const char*) { return true; }
  bool setName(const std::string& n) { g_advName = n; return true; }
  bool start() { g_advertising = true; return true; }
  bool isAdvertising() { return g_advertising; }
};
struct NimBLEAddress { std::string toString() const { return "aa:bb:cc:dd:ee:ff"; } };
struct NimBLEDevice {
  static bool init(const std::string&) { return true; }
  static bool setPower(int) { return true; }
  static bool setMTU(uint16_t) { return true; }
  static NimBLEServer* createServer() { return g_server = new NimBLEServer; }
  static NimBLEAdvertising* getAdvertising() { static NimBLEAdvertising a; return &a; }
  static bool startAdvertising() { g_advertising = true; return true; }
  static NimBLEAddress getAddress() { return {}; }
};
