#if defined(ESP_PLATFORM)

#include "CrixelEsp32Rmt.h"

#include <driver/rmt_encoder.h>
#include <driver/rmt_tx.h>
#include <esp_attr.h>
#include <esp_timer.h>
#include <soc/soc_caps.h>

namespace {
// RMT tick 50 ns (20 MHz). Datasheet: T0H 220-380 ns, T1H 580 ns-1 us, T0L/T1L 580 ns-1 us, period >= 1.25 us.
constexpr uint32_t RMT_HZ = 20000000;
constexpr uint16_t T0H = 6;    // 300 ns
constexpr uint16_t T0L = 19;   // 950 ns
constexpr uint16_t T1H = 13;   // 650 ns
constexpr uint16_t T1L = 13;   // 650 ns
constexpr int64_t RESET_US = 300;   // datasheet: >= 280 us

bool IRAM_ATTR onDone(rmt_channel_handle_t, const rmt_tx_done_event_data_t *, void *ctx) {
    *(volatile int64_t *)ctx = esp_timer_get_time();
    return false;
}
}  // namespace

CrixelEsp32Rmt::CrixelEsp32Rmt(int pin, uint8_t memBlocks) : _pin(pin), _blocks(memBlocks) {}

CrixelEsp32Rmt::~CrixelEsp32Rmt() {
    if (_chan) {
        rmt_tx_wait_all_done(_chan, -1);
        rmt_disable(_chan);
        rmt_del_channel(_chan);
    }
    if (_enc) rmt_del_encoder(_enc);
}

bool CrixelEsp32Rmt::begin() {
    if (_chan) return true;

    rmt_tx_channel_config_t cfg = {};
    cfg.gpio_num = (gpio_num_t)_pin;
    cfg.clk_src = RMT_CLK_SRC_DEFAULT;
    cfg.resolution_hz = RMT_HZ;
    cfg.trans_queue_depth = 2;
    // automatic: try all TX memory of the peripheral first, then fewer blocks
    uint8_t maxBlocks = _blocks ? _blocks : SOC_RMT_TX_CANDIDATES_PER_GROUP;
    uint8_t minBlocks = _blocks ? _blocks : 1;
    for (uint8_t b = maxBlocks; b >= minBlocks && b > 0; b--) {
        cfg.mem_block_symbols = (size_t)b * SOC_RMT_MEM_WORDS_PER_CHANNEL;
        if (rmt_new_tx_channel(&cfg, &_chan) == ESP_OK) {
            _used = b;
            break;
        }
        _chan = nullptr;
        if (_blocks) break;
        if (b > 4) b = 5;   // 8 -> 4 -> 2 -> 1: halve instead of single steps (loop subtracts one more)
        else if (b > 2) b = 3;
    }
    if (!_chan) return false;

    rmt_bytes_encoder_config_t enc = {};
    enc.bit0.level0 = 1;
    enc.bit0.duration0 = T0H;
    enc.bit0.level1 = 0;
    enc.bit0.duration1 = T0L;
    enc.bit1.level0 = 1;
    enc.bit1.duration0 = T1H;
    enc.bit1.level1 = 0;
    enc.bit1.duration1 = T1L;
    enc.flags.msb_first = 1;
    if (rmt_new_bytes_encoder(&enc, &_enc) != ESP_OK) {
        _enc = nullptr;
        return false;
    }

    rmt_tx_event_callbacks_t cbs = {};
    cbs.on_trans_done = onDone;
    if (rmt_tx_register_event_callbacks(_chan, &cbs, (void *)&_doneAt) != ESP_OK) return false;
    if (rmt_enable(_chan) != ESP_OK) return false;
    _doneAt = esp_timer_get_time();
    return true;
}

bool CrixelEsp32Rmt::write(const uint8_t *data, size_t len) {
    if (!_chan) return false;
    rmt_transmit_config_t tx = {};
    tx.loop_count = 0;
    tx.flags.eot_level = 0;
    _sentAt = esp_timer_get_time();
    if (rmt_transmit(_chan, _enc, data, len, &tx) != ESP_OK) return false;
    _busy = true;
    return true;
}

void CrixelEsp32Rmt::waitReady() {
    if (!_chan) return;
    if (_busy) {
        rmt_tx_wait_all_done(_chan, -1);
        _busy = false;
    }
    while (esp_timer_get_time() - _doneAt < RESET_US) {
    }
}

// Polling: uses the timestamp of the "done" interrupt instead of rmt_tx_wait_all_done(chan, 0), which
// logs an error on every call while the frame is still going out.
bool CrixelEsp32Rmt::ready() {
    if (!_chan) return false;
    int64_t done;
    do {   // 64-bit value written by the ISR: read until two reads agree
        done = _doneAt;
    } while (done != _doneAt);
    if (_busy) {
        if (done < _sentAt) return false;
        _busy = false;
    }
    return esp_timer_get_time() - done >= RESET_US;
}

#endif
