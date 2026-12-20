// Output stage interface for Crixel. Implement this to port the library to another MCU.
#pragma once

#include <stddef.h>
#include <stdint.h>

class CrixelOutput {
public:
    virtual ~CrixelOutput() = default;

    virtual bool begin() = 0;

    // Start sending `len` bytes MSB first with WS2913 bit timing. May return before the data is out;
    // `data` stays unchanged until waitReady() has returned.
    virtual bool write(const uint8_t *data, size_t len) = 0;

    // Block until the previous write is complete and the line has been low for >= 280 us.
    virtual void waitReady() = 0;

    // Non-blocking version of waitReady().
    virtual bool ready() = 0;
};
