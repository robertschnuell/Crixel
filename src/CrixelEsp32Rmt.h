// ESP32 output stage for Crixel: RMT peripheral with the IDF bytes encoder (ESP-IDF 5 / Arduino core 3.x).
// Build-tested on the classic ESP32 (esp32dev); other variants with RMT TX (S2, S3, C3, C6, H2) use the same
// IDF API but are untested. Each instance uses one RMT TX channel (ESP32: 8 channels / 8 memory blocks).
#pragma once

#if defined(ESP_PLATFORM)

#include "CrixelOutput.h"

struct rmt_channel_t;
struct rmt_encoder_t;

class CrixelEsp32Rmt : public CrixelOutput {
public:
    // memBlocks: RMT memory blocks for this channel (ESP32: 1..8 of 8, S3: 1..4). More blocks = fewer refill
    // interrupts = more robust with WiFi load (a 60-pixel frame with WiFi needed 8 on the classic ESP32).
    // 0 (default) = automatic: as many as are free, starting with all of them. With several strips give each
    // a fixed number (e.g. 2 x 4), otherwise the first one takes all the memory.
    explicit CrixelEsp32Rmt(int pin, uint8_t memBlocks = 0);
    uint8_t memBlocks() const { return _used; }   // blocks actually in use after begin()
    ~CrixelEsp32Rmt() override;

    bool begin() override;
    bool write(const uint8_t *data, size_t len) override;
    void waitReady() override;
    bool ready() override;

    int pin() const { return _pin; }

private:
    int _pin;
    uint8_t _blocks;
    uint8_t _used = 0;
    rmt_channel_t *_chan = nullptr;
    rmt_encoder_t *_enc = nullptr;
    bool _busy = false;
    int64_t _sentAt = 0;            // start of the last write()
    volatile int64_t _doneAt = 0;   // set from the RMT "transmission done" interrupt
};

#endif
