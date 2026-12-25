// ============================================================================
//  EMOBOX - firmware update over Bluetooth (from the phone app)
//
//  The app sends the new firmware (.bin) in small packets on the OTA
//  characteristic. Each packet = 4-byte offset (little endian) + data.
//  The Bluetooth task only copies packets into a buffer; the main loop writes
//  them to the spare flash slot. Every 4 KB the robot answers {"t":"ota","ok":N}
//  (N = bytes safely in flash) and the app sends the next 4 KB. A lost packet
//  shows up as a gap: the robot ignores everything after it and answers with the
//  last good offset, so the app simply resends from there.
//
//  Safety:
//   - size checked against the spare slot, CRC-32 of the whole file checked,
//     and ESP-IDF verifies the image's own checksum/SHA-256 before it is used.
//   - the old firmware stays in the other slot. The new one must prove itself
//     (running 20 s with Bluetooth up) or the robot goes back to the old one:
//     by the bootloader's rollback, and also by a crash counter of our own.
// ============================================================================
#pragma once
#include <Arduino.h>
#include <Update.h>
#include <LittleFS.h>
#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/stream_buffer.h>

// CRC-32 (IEEE, same as zlib / the app)
inline uint32_t crc32Update(uint32_t crc, const uint8_t* d, size_t n) {
  crc = ~crc;
  while (n--) {
    crc ^= *d++;
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

class Ota {
 public:
  static const size_t   RX_BUF    = 8192;   // > one 4 KB window + a packet
  static const uint32_t ACK_EVERY = 4096;
  static const uint32_t IDLE_MS   = 30000;  // give up if the phone goes quiet this long

  enum State : uint8_t { IDLE, ACTIVE, DONE, FAILED };
  enum Kind : uint8_t { FIRMWARE, FILE_DATA };   // new firmware, or a file (clock background)

  // spare slot size in bytes (0 = this partition layout has no OTA slot)
  static uint32_t slotSize() {
    const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
    return p ? p->size : 0;
  }

  bool active() const { return state_ == ACTIVE; }
  State state() const { return state_; }
  uint32_t total() const { return total_; }
  uint32_t written() const { return written_; }
  uint8_t percent() const { return total_ ? (uint8_t)((uint64_t)written_ * 100 / total_) : 0; }
  const char* error() const { return err_; }

  Kind kind() const { return kind_; }

  bool begin(uint32_t size, uint32_t crc) {
    if (state_ == ACTIVE) abort("restarted");
    err_[0] = 0;
    kind_ = FIRMWARE;
    uint32_t slot = slotSize();
    if (!slot) return fail("no update slot: flash once by USB with Partition Scheme 'Default 4MB with spiffs'");
    if (size < 1024 || size > slot) return fail("file size does not fit the update slot");
    if (!prepare()) return false;
    if (!Update.begin(size)) return fail(Update.errorString());
    return start(size, crc);
  }

  // Receive a file into flash storage: written to tmpPath, renamed to path once
  // the size and CRC are right (so a broken transfer never replaces a good file).
  bool beginFile(const char* tmpPath, const char* path, uint32_t size, uint32_t crc) {
    if (state_ == ACTIVE) abort("restarted");
    err_[0] = 0;
    kind_ = FILE_DATA;
    strlcpy(tmp_, tmpPath, sizeof(tmp_)); strlcpy(path_, path, sizeof(path_));
    if (!prepare()) return false;
    LittleFS.remove(tmp_);
    file_ = LittleFS.open(tmp_, "w");
    if (!file_) return fail("could not create the file");
    return start(size, crc);
  }

 private:
  bool prepare() {
    if (!sb_) sb_ = xStreamBufferCreate(RX_BUF, 1);
    if (!sb_) return fail("out of memory");
    xStreamBufferReset(sb_);
    return true;
  }
  bool start(uint32_t size, uint32_t crc) {
    total_ = size; crcWant_ = crc; crc_ = 0; written_ = 0; rxOff_ = 0; lastAck_ = 0;
    gap_ = false; ackNow_ = false; gapAt_ = -1; lastGap_ = -1; gapAckedAt_ = 0xFFFFFFFFu; lastPkt_ = millis();
    state_ = ACTIVE;
    return true;
  }
 public:

  // Bluetooth task: keep it short, never touch flash here.
  void onPacket(const uint8_t* d, size_t n) {
    if (state_ != ACTIVE || n < 5) return;
    uint32_t off = (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16) | ((uint32_t)d[3] << 24);
    size_t len = n - 4;
    lastPkt_ = millis();
    if (off != rxOff_) {                          // duplicate (ignore) or gap (ask again)
      // one "resend from here" answer per stuck position is enough: the rest of
      // the window behind the hole would only produce stale duplicates
      if (off > rxOff_ && rxOff_ != gapAckedAt_) { if (gapAt_ < 0) gapAt_ = (int32_t)off; gap_ = true; }
      return;
    }
    if (rxOff_ + len > total_) { if (gapAt_ < 0) gapAt_ = (int32_t)off; gap_ = true; return; }
    size_t put = xStreamBufferSend(sb_, d + 4, len, 0);
    rxOff_ += put;
    if (put != len) { if (gapAt_ < 0) gapAt_ = (int32_t)off; gap_ = true; }   // buffer full: resend from rxOff
  }

  // Main loop: move received bytes into flash. Returns true when an answer
  // ({"t":"ota","ok":N}) should be sent to the phone.
  bool service() {
    if (state_ != ACTIVE) return false;
    uint8_t buf[512];
    size_t n;
    while ((n = xStreamBufferReceive(sb_, buf, sizeof(buf), 0)) > 0) {
      size_t w = kind_ == FIRMWARE ? Update.write(buf, n) : file_.write(buf, n);
      if (w != n) { abort(kind_ == FIRMWARE ? Update.errorString() : "storage full or write error"); return true; }
      crc_ = crc32Update(crc_, buf, n);
      written_ += n;
    }
    if ((int32_t)(millis() - lastPkt_) > (int32_t)IDLE_MS) { abort("phone stopped sending"); return true; }
    bool drained = written_ == rxOff_;
    // answer when: the app asked, a 4 KB step is done, the end is reached, or a gap
    // was seen (then the answer tells the app where to resend from)
    if (drained && (ackNow_ || gap_ || (written_ > lastAck_ &&
                                        (written_ - lastAck_ >= ACK_EVERY || written_ == total_)))) {
      // the offset that revealed a gap lets the app tell this answer from older ones
      lastGap_ = gap_ ? gapAt_ : -1;
      if (gap_) gapAckedAt_ = written_;
      gap_ = false; ackNow_ = false; gapAt_ = -1; lastAck_ = written_;
      return true;
    }
    return false;
  }
  void requestAck() { ackNow_ = true; }          // "ota_status": answer at the next drain
  int32_t lastGap() const { return lastGap_; }  // -1 = the last answer was not about a gap

  bool finish() {
    if (state_ != ACTIVE) return fail("no update running");
    if (written_ != total_) { abort("not all data received"); return false; }
    if (crc_ != crcWant_) { abort("checksum wrong - file damaged on the way"); return false; }
    if (kind_ == FILE_DATA) {
      file_.close();
      LittleFS.remove(path_);
      if (!LittleFS.rename(tmp_, path_)) { LittleFS.remove(tmp_); return fail("could not save the file"); }
    } else if (!Update.end(true)) { fail(Update.errorString()); Update.abort(); return false; }
    state_ = DONE;
    release();
    return true;
  }

  void abort(const char* why) {
    if (state_ == ACTIVE) {
      if (kind_ == FIRMWARE) Update.abort();
      else { file_.close(); LittleFS.remove(tmp_); }
    }
    fail(why);
  }

 private:
  bool fail(const char* why) {
    strlcpy(err_, why ? why : "error", sizeof(err_));
    state_ = FAILED;
    release();
    return false;
  }
  // The 8 KB buffer is kept (not freed) once made: the Bluetooth task may still be
  // inside onPacket() at the moment an update ends, so freeing it would be a race.
  void release() { if (sb_) xStreamBufferReset(sb_); }

  StreamBufferHandle_t sb_ = nullptr;
  volatile State    state_ = IDLE;
  volatile uint32_t rxOff_ = 0, lastPkt_ = 0;
  volatile bool     gap_ = false, ackNow_ = false;
  volatile int32_t  gapAt_ = -1;
  int32_t           lastGap_ = -1;
  uint32_t          gapAckedAt_ = 0xFFFFFFFFu;
  uint32_t total_ = 0, written_ = 0, lastAck_ = 0, crc_ = 0, crcWant_ = 0;
  char err_[96] = "";
  Kind kind_ = FIRMWARE;
  File file_;
  char tmp_[32] = "", path_[32] = "";
};
