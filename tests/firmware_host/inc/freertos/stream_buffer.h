#pragma once
#include <Arduino.h>
#include <deque>
struct StreamBufSim { std::deque<uint8_t> q; size_t cap; };
typedef StreamBufSim* StreamBufferHandle_t;
inline StreamBufferHandle_t xStreamBufferCreate(size_t cap, size_t) { auto s = new StreamBufSim; s->cap = cap; return s; }
inline void xStreamBufferReset(StreamBufferHandle_t s) { s->q.clear(); }
inline void vStreamBufferDelete(StreamBufferHandle_t s) { delete s; }
inline size_t xStreamBufferSend(StreamBufferHandle_t s, const void* d, size_t n, int) {
  size_t room = s->cap - s->q.size(), k = n < room ? n : room; const uint8_t* b = (const uint8_t*)d; s->q.insert(s->q.end(), b, b + k); return k; }
inline size_t xStreamBufferReceive(StreamBufferHandle_t s, void* out, size_t n, int) {
  size_t k = n < s->q.size() ? n : s->q.size(); uint8_t* o = (uint8_t*)out; for (size_t i = 0; i < k; i++) { o[i] = s->q.front(); s->q.pop_front(); } return k; }
