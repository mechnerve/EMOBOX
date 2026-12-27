#pragma once
#include <Arduino.h>
extern std::vector<std::string> g_sent;     // every notify sent to the phone
extern int g_conns; extern std::string g_advName; extern bool g_advertising;
#include <map>
// per-link packet size and every raw packet the robot sent (handle, bytes)
extern std::vector<uint16_t> g_handles; extern std::map<uint16_t, uint16_t> g_mtu;
extern std::vector<std::pair<uint16_t, std::string>> g_rawFrames;
extern int g_mtuRequests; extern bool g_phoneAnswersMtu;
void g_deliver(uint16_t h, const std::string& frame);   // test side: what the phone app receives
inline int ble_gattc_exchange_mtu(uint16_t h, void*, void*) {       // robot asks the phone for bigger packets
  g_mtuRequests++; if (g_phoneAnswersMtu) g_mtu[h] = 247; return 0;
}
namespace NIMBLE_PROPERTY { enum : uint32_t { READ = 2, WRITE_NR = 4, WRITE = 8, NOTIFY = 16 }; }
struct NimBLEConnInfo { uint16_t h = 1; uint16_t getConnHandle() const { return h; } uint16_t getMTU() const { return g_mtu.count(h) ? g_mtu[h] : 23; } };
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
  // a notification carries at most (packet size - 3) bytes: longer values are cut, like on a real link
  bool notify(const uint8_t* d, size_t n, uint16_t h) {
    uint16_t mtu = g_mtu.count(h) ? g_mtu[h] : 23;
    std::string f((const char*)d, std::min(n, (size_t)(mtu - 3)));
    g_rawFrames.push_back({h, f}); g_deliver(h, f); return true;
  }
  bool notify() { for (auto h : g_handles) notify((const uint8_t*)value.data(), value.size(), h); return true; }
};
extern std::vector<NimBLECharacteristic*> g_chars;
class NimBLEService {
 public:
  NimBLECharacteristic* createCharacteristic(const char* u, uint32_t) { auto c = new NimBLECharacteristic; c->uuid = u; g_chars.push_back(c); return c; }
  bool start() { return true; }
};
class NimBLEServer;
struct NimBLEServerCallbacks { virtual ~NimBLEServerCallbacks() {} virtual void onConnect(NimBLEServer*, NimBLEConnInfo&) {} virtual void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) {} virtual void onMTUChange(uint16_t, NimBLEConnInfo&) {} };
class NimBLEServer {
 public:
  NimBLEServerCallbacks* cb = nullptr;
  void setCallbacks(NimBLEServerCallbacks* c, bool) { cb = c; }
  void advertiseOnDisconnect(bool) {}
  NimBLEService* createService(const char*) { return new NimBLEService; }
  uint8_t getConnectedCount() const { return g_conns; }
  std::vector<uint16_t> getPeerDevices() const { return g_handles; }
  uint16_t getPeerMTU(uint16_t h) const { return g_mtu.count(h) ? g_mtu[h] : 23; }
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
