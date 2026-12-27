// ============================================================================
//  EMOBOX - Bluetooth Low Energy link to the phone app (NimBLE-Arduino 2.x)
//  Phone writes JSON commands to CMD; robot sends JSON to the phone on STATE.
// ============================================================================
#pragma once
#include <Arduino.h>
#include <NimBLEDevice.h>
#if defined(CONFIG_NIMBLE_CPP_IDF)
#  include "host/ble_gatt.h"
#elif __has_include("nimble/nimble/host/include/host/ble_gatt.h")
#  include "nimble/nimble/host/include/host/ble_gatt.h"
#endif
#include "config.h"

class Link : public NimBLEServerCallbacks, public NimBLECharacteristicCallbacks {
 public:
  static const int MAX_MSG = 256;

  // Returns false if Bluetooth could not start (details go to Serial Monitor).
  bool begin(const char* deviceName) {
    const char* name = (deviceName && deviceName[0]) ? deviceName : "EMOBOX";
    queue_ = xQueueCreate(QUEUE_LEN, MAX_MSG);
    Serial.printf("[BLE] starting as \"%s\" (free memory %u bytes)\n", name, (unsigned)ESP.getFreeHeap());
    if (!NimBLEDevice::init(name)) { Serial.println("[BLE] init FAILED"); return false; }
    NimBLEDevice::setPower(9);                      // +9 dBm, strongest
    NimBLEDevice::setMTU(247);
    server_ = NimBLEDevice::createServer();
    server_->setCallbacks(this, false);   // false: don't delete us
    server_->advertiseOnDisconnect(true);

    NimBLEService* svc = server_->createService(BLE_SERVICE_UUID);
    cmd_ = svc->createCharacteristic(BLE_CMD_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    cmd_->setCallbacks(this);
    // firmware update data (see ota.h): write-without-response for speed, write also allowed
    ota_ = svc->createCharacteristic(BLE_OTA_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    ota_->setCallbacks(this);
    state_ = svc->createCharacteristic(BLE_STATE_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY);
    state_->setValue("{}");
    svc->start();

    // advertising packet: the app's service ID; scan reply: the robot's name
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->enableScanResponse(true);                  // must come before setName
    adv->addServiceUUID(BLE_SERVICE_UUID);
    adv->setName(name);
    if (!adv->start()) { Serial.println("[BLE] advertising FAILED"); return false; }
    Serial.printf("[BLE] advertising OK, address %s\n", NimBLEDevice::getAddress().toString().c_str());
    return true;
  }

  // The phone can hold two links at once: the app screen and the background
  // notification service (Android usually shares one radio link for both).
  bool connected() const { return conns_ > 0; }

  // Next command from the phone (called from loop). Returns false if none.
  bool poll(char* out) { return queue_ && xQueueReceive(queue_, out, 0) == pdTRUE; }

  // Sends one JSON message to every phone link. A notification can only carry
  // (packet size - 3) bytes, and some phones keep the 23-byte minimum, so a longer
  // message goes in pieces: 0x02 + part ... 0x03 + last part. The app joins them.
  // (Before 2.6.3 long messages were cut off, which on small-packet links broke even
  // the receipts and made the app say "move closer" with the phone right beside it.)
  void send(const char* json) {
    if (conns_ == 0 || !server_) return;
    size_t n = strlen(json);
    state_->setValue((const uint8_t*)json, n);
    for (uint16_t h : server_->getPeerDevices()) {
      uint16_t mtu = server_->getPeerMTU(h);
      size_t room = mtu > 23 ? mtu - 3 : 20;
      if (n <= room) { notifyRetry((const uint8_t*)json, n, h); continue; }
      uint8_t piece[MAX_MSG + 1];
      size_t step = min(room - 1, (size_t)MAX_MSG);
      for (size_t off = 0; off < n; off += step) {
        size_t k = min(step, n - off);
        piece[0] = (off + k >= n) ? 0x03 : 0x02;
        memcpy(piece + 1, json + off, k);
        if (!notifyRetry(piece, k + 1, h)) break;      // link gone: stop this one
      }
    }
  }

  // --- NimBLE callbacks (run in the Bluetooth task: keep them short) ---------
  void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override {
    conns_ = s->getConnectedCount();
    justConnected_ = true;
    s->updateConnParams(info.getConnHandle(), 12, 24, 0, 400);   // 15-30 ms interval
    // ask for big packets ourselves: some phones never do, and then every
    // notification is limited to 20 bytes
    ble_gattc_exchange_mtu(info.getConnHandle(), nullptr, nullptr);
    // keep advertising so a second client (e.g. the app after the background
    // service connected) can still find the robot
    if (conns_ < MAX_LINKS) NimBLEDevice::startAdvertising();
  }
  void onDisconnect(NimBLEServer* s, NimBLEConnInfo&, int) override {
    conns_ = s->getConnectedCount();   // NimBLE already removed the closed link
    justDisconnected_ = true;
  }

  void onMTUChange(uint16_t mtu, NimBLEConnInfo& info) override {
    mtuSeen_ = mtu;                                  // logged from loop (not from this task)
  }

  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo&) override {
    NimBLEAttValue v = c->getValue();
    if (c == ota_) { if (otaSink_) otaSink_(v.data(), v.length()); return; }
    char buf[MAX_MSG];
    size_t n = min((size_t)v.length(), (size_t)MAX_MSG - 1);
    memcpy(buf, v.data(), n);
    buf[n] = 0;
    if (xQueueSend(queue_, buf, 0) != pdTRUE) dropped_++;   // counted, reported in Serial Monitor
  }

  // Called once a second: if advertising ever stopped while there is room for
  // another phone link, start it again (so the robot never becomes invisible).
  void maintain() {
    if (!server_) return;
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    if (conns_ < MAX_LINKS && !adv->isAdvertising()) {
      if (NimBLEDevice::startAdvertising()) Serial.println("[BLE] advertising restarted");
    }
  }

  // where firmware-update packets go (called in the Bluetooth task)
  void setOtaSink(void (*fn)(const uint8_t*, size_t)) { otaSink_ = fn; }

  bool takeJustConnected() { bool j = justConnected_; justConnected_ = false; return j; }
  bool takeJustDisconnected() { bool j = justDisconnected_; justDisconnected_ = false; return j; }
  uint16_t takeMtu() { uint16_t m = mtuSeen_; mtuSeen_ = 0; return m; }
  uint32_t takeDropped() { uint32_t d = dropped_; dropped_ = 0; return d; }
  unsigned links() const { return conns_; }

 private:
  NimBLEServer*         server_ = nullptr;
  NimBLECharacteristic* cmd_ = nullptr;
  NimBLECharacteristic* state_ = nullptr;
  NimBLECharacteristic* ota_ = nullptr;
  void (*otaSink_)(const uint8_t*, size_t) = nullptr;
  QueueHandle_t         queue_ = nullptr;
  static const uint8_t  MAX_LINKS = 3;
  static const int      QUEUE_LEN = 20;            // a fast slider plus a notification never overflow it
  volatile uint16_t     mtuSeen_ = 0;
  volatile uint32_t     dropped_ = 0;

  // notify can fail for a moment when the Bluetooth buffers are full: try a few times
  bool notifyRetry(const uint8_t* d, size_t n, uint16_t h) {
    for (int i = 0; i < 4; i++) {
      if (state_->notify(d, n, h)) return true;
      delay(4);
    }
    return false;
  }
  volatile uint8_t      conns_ = 0;
  volatile bool         justConnected_ = false, justDisconnected_ = false;
};
