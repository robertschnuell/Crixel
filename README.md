# Crixel

Arduino library for **WS2913** pixels, written for the crixel CRI90 white-light pixels (WS2913 + three Cree J
Series 2835 LEDs: 6500 K, 2700 K, 4000 K) but usable with any WS2913 chain.

It works like Adafruit NeoPixel or FastLED, plus what the WS2913 can do on top:

- **16 bit linear per channel** (65536 steps): set raw values, linear light as float, or percent through a gamma curve
- **hardware current word**: 32 steps from 0.57 to 17.36 mA per output, for the whole chain
- **1, 2 or 3 channels per pixel**, outputs can be tied together (filament / driver boards: all three = about 52 mA)
- **white by colour temperature**, mixed in mired between the two LEDs that bracket it (`setWhite(i, 4000, 50)`)
- **supply current estimate and limit**, including the current a frame would have needed without the limit
- **smooth light helpers**: time based fades, glides, crossfades without a brightness dip, ring geometry
- non-blocking `show()`: several chains on different pins run in parallel

Platform: **ESP32** with Arduino core 3.x (RMT peripheral). The core is platform independent and also compiles
for AVR (Uno, Mega) and Teensy; output stages for those are planned. Until then you can write your own
`CrixelOutput` (see below).

## Installation

- **PlatformIO**: `lib_deps = https://github.com/robertschnuell/Crixel.git` (or a local path with `symlink://`).
- **Arduino IDE**: download the repository as ZIP and use *Sketch > Include Library > Add .ZIP Library*, or clone it
  into `~/Documents/Arduino/libraries/Crixel`. Needs the esp32 board package 3.0 or newer.

## Quick start

```cpp
#include <Crixel.h>

Crixel strip(16, 21, CRIXEL_STAR);   // 16 pixels on GPIO 21, three channels

void setup() {
    strip.begin();                  // also sends a black frame
}

void loop() {
    strip.setPercent(0, CRIXEL_WARM, 30);   // pixel 0, 2700 K, 30 % (perceived)
    strip.setRaw(1, CRIXEL_COLD, 12);       // pixel 1, 6500 K, raw 12 of 65535
    strip.setWhite(2, 3500, 80);            // pixel 2, 3500 K mixed, 80 %
    strip.show();
    delay(20);
}
```

## Wiring

| ESP32 | Pixel / chain |
|---|---|
| GPIO (e.g. 21) through 100-330 ohm | DIN of the first pixel |
| 10 kOhm from DIN to GND | keeps the line low while the ESP32 boots, otherwise the first pixels may flash |
| GND | GND (common with the LED supply) |
| - | 5 V from a supply sized for the LEDs: up to 3 x 17.36 mA per pixel plus 0.8 mA per chip |

3.3 V logic is enough (datasheet: VIH = 0.55 x VDD). `begin()` sends a black frame right away; the pull-down
covers the boot time before your sketch runs.

## Layouts

A layout says which logical channel drives which WS2913 output (OUTR, OUTG, OUTB). Outputs on the same channel
switch together and their currents add up.

| Layout | `out` | Channels | Boards |
|---|---|---|---|
| `CRIXEL_3CH` = `CRIXEL_STAR` = `CRIXEL_STACK` | `{0, 1, 2}` | 0 = 6500 K, 1 = 2700 K, 2 = 4000 K | star, stack, matrix, sticks, ring |
| `CRIXEL_2CH` | `{0, 1, -1}` | 0 = OUTR, 1 = OUTG, OUTB off | two LEDs |
| `CRIXEL_1CH` = `CRIXEL_FILAMENT` = `CRIXEL_DRIVER` | `{0, 0, 0}` | 0 = all three, about 52 mA | filament, driver |
| custom | e.g. `{0, 0, 1}` | 0 on two outputs (35 mA), 1 on one | |

```cpp
constexpr CrixelLayout WARM_BOOST = {{0, 0, 1}, {2700, 6500, 0}};   // out[], cct[] per channel
Crixel strip(8, 17, WARM_BOOST);
```

Channel names for the crixel boards: `CRIXEL_COLD` (0), `CRIXEL_WARM` (1), `CRIXEL_NEUTRAL` (2). A layout applies
to the whole chain (the current word is the same for every pixel anyway).

## API

| Area | Functions |
|---|---|
| Chain | `begin()`, `show()`, `canShow()`, `waitIdle()`, `numPixels()`, `numChannels()`, `updateLength(n)`, `clear()` |
| Raw 16 bit (linear) | `setRaw(i, ch, v)`, `setPixelRaw(i, c0, c1, c2)`, `getRaw(i, ch)`, `fillRaw(ch, v, first, count)` |
| Linear light (float 0..1) | `setLinear(i, ch, v)`, `setPixelLinear(i, c0, c1, c2)`, `getLinear(i, ch)` |
| Percent (gamma) | `setPercent(i, ch, p)`, `setPixelPercent(i, p0, p1, p2)`, `getPercent(i, ch)`, `fillPercent(ch, p, first, count)` |
| White | `setWhite(i, kelvin, p)`, `setWhiteLinear(i, kelvin, v)`, `fillWhite(kelvin, p, first, count)`, `setWhiteSweep(i, position, p, overlap)`, `setChannelCCT(ch, k)`, `minCCT()`, `maxCCT()` |
| Scaling | `setGamma(g)` (default 2.2; 1.0 = linear), `setBrightness(p)`, `setBrightnessRaw(v)`, `setChannelScale(ch, f)` |
| Hardware current | `setCurrent(mA)`, `setCurrent(ch, mA)`, `setCurrentStep(step)`, `setCurrentStep(ch, step)`, `currentStep(ch)`, `channelCurrent(ch)`, `stepCurrent(step)`, `currentWord()`, `setAutoCurrent(on)`, `activeCurrentStep(ch)` |
| Supply | `setMaxCurrent(mA)`, `estimatedCurrent()`, `requestedCurrent()` (without the limit) |

Notes:

- `fill...(..., first, count)`: `count = 0` means up to the end.
- A percent value above 0 always gives at least raw 1, so the finest steps stay reachable.
- Brightness, channel scale and the current limit are applied in `show()`; the stored values stay unchanged.
- `setCurrent(ch, mA)`: mA = current of the logical channel at 100 %, summed over its outputs. The highest step
  not above the value is used; the return value is the actual current.
- `setWhite()` interpolates in mired between the two channels that bracket the target, at a constant sum. Outside
  the range only the warmest or coldest LED is lit. Layouts without CCT information (1CH) set all channels.
- `setMaxCurrent()` uses the current table of the datasheet plus 0.8 mA quiescent current per chip; the chip's
  tolerance is +-9 % (15.5 to 18.5 mA at step 31).
- Two ways to dim: `setCurrent()` (analog, all 16 PWM bits stay available) and the PWM values. For very dark,
  calm settings combine both.
- `updateLength()` with fewer pixels switches the ones that drop out off first.
- `setWhiteSweep()` is for slow sweeps: position 0 = warmest LED, 1 = coldest. `setWhite()` mixes two LEDs at a time,
  which shows as a kink at 4000 K; the sweep overlaps all three. It is an effect, not a calibrated colour temperature.
- `setAutoCurrent(true)` (experimental, off by default) picks the smallest current step per output that reaches its
  brightest pixel in every frame and raises the PWM values to match. The light stays the same, the PWM duty cycle
  gets higher. Small jumps are possible when the step changes, because the steps have a tolerance.

## Smooth light

16 bit only pay off if fades are computed finely and in the right space. Perceived brightness is roughly linear
in (linear light)^(1/gamma), so the helpers interpolate there unless told otherwise.

```cpp
CrixelFade fade;                                   // time based, independent of the frame rate
fade.start(0, 65535, 3000, CRIXEL_EASE);           // raw 0 -> 65535 in 3 s; CRIXEL_LINEAR / _PERCEPTUAL / _EASE / _EASE_SOFT
strip.fillRaw(CRIXEL_WARM, fade.value());
fade.retarget(1000, 2000);                         // continue from where it is now, no jump

CrixelWhiteFade white;                             // brightness and colour temperature together
white.start(0, 2700, 80, 5000, 10000);             // 0 % at 2700 K -> 80 % at 5000 K in 10 s
strip.setWhite(0, white.kelvin(), white.percent());

CrixelGlide level(150);                            // values arriving in jumps become a smooth movement
level.set(sliderPercent);                          // somewhere (web, serial, sensor)
strip.fillPercent(CRIXEL_WARM, level.update());    // every frame

float a[3], b[3], out[3];                          // linear light per channel
crixelBlend(a, b, out, 3, w);                      // crossfade: brightness perceptual, colour separate

CrixelRing ring(60, 15, true);                     // position 0 at pixel 15, running against the chain
float d = ring.distance(ring.position(i), head);   // shortest distance around the ring
```

`crixelBlend()` interpolates the brightness (sum of the channels) perceptually and the channel ratio (colour
temperature) separately: a crossfade between two whites does not dip in the middle, and a fade from black takes
the colour of the target from the start. Each helper has an `...At(nowMs, ...)` variant for explicit times.

## ESP32 notes

These come from running a 60-pixel ring with WiFi, a web server and OTA updates:

- **RMT memory**: by default the output takes as many RMT memory blocks as are free (all 8 on the classic ESP32).
  Fewer refill interrupts keep the bit timing intact under WiFi load; a 60-pixel frame needed all 8. With several
  chains give each a fixed number: `CrixelEsp32Rmt out(pin, 4); Crixel strip(n, out);`
- **Flash writes**: writing the flash (Preferences / NVS, OTA, SPIFFS) stalls the caches of both cores and with
  them the RMT refill interrupt. A frame that is on its way out at that moment arrives corrupted. Call
  `strip.waitIdle()` before writing, and make sure no new frame starts during the write (see `Esp32Smooth`).
- **Even motion**: render from your own FreeRTOS task, clocked by `esp_timer`, not from `loop()`. A 60-pixel frame
  takes 3.9 ms on the wire, so up to about 250 frames per second are possible; 100-120 Hz look perfectly smooth.
- **Leave time to loop()**: if the render task never blocks, WiFi, the web server and OTA starve. Yield at least
  one tick per frame; a mode that computes too long then only lowers the frame rate.
- **Float, not double**: the ESP32 FPU only does single precision; `double` math in the render path is emulated
  and many times slower. Some ESP32 modules are rated for 160 MHz only (e.g. ESP32-D0WDQ6), so measure.

## Other platforms

The core (`Crixel.cpp`, `CrixelFx.cpp`) has no platform dependency and compiles for Arduino Uno, Mega and
Teensy 4.1. What is missing there is an output stage. Implement `CrixelOutput`:

```cpp
class MyOutput : public CrixelOutput {
public:
    bool begin() override;                              // set up the pin / peripheral
    bool write(const uint8_t *data, size_t len) override;   // send len bytes MSB first, WS2913 timing
    void waitReady() override;                          // until sent and the line was low >= 280 us
    bool ready() override;                              // non-blocking waitReady()
};

MyOutput out;
Crixel strip(30, out, CRIXEL_STAR);
```

WS2913 timing: T0H 220-380 ns, T1H 580 ns-1 us, T0L / T1L 580 ns-1 us, bit period >= 1.25 us, reset >= 280 us low.
Note that the usual 800 kHz NeoPixel bit-banging code keeps the line low for only about 450 ns, too short for
the WS2913. RAM: about 12 bytes per pixel (values plus the frame buffer).

## Examples

| Sketch | Shows |
|---|---|
| `Basic` | percent, pixel by pixel, the smallest 16-bit steps |
| `SinglePixel` | one crixel-star: each LED faded with `CrixelFade`, colour temperature sweep, deep dimming |
| `WhiteSequence` | a slow sequence for one pixel: LEDs in one by one, soft sweep warm to cold, out again |
| `Strip` | a crixel stick (16 pixels): soft spot over a colour temperature gradient, time based |
| `Ring` | a 60-pixel ring: `CrixelRing`, two comets in opposite directions, `crixelBlend` crossfades, current limit |
| `Filament` | `CRIXEL_FILAMENT`, `setCurrent(45)`, calm breathing |
| `WhiteTemperature` | colour temperature gradient 2700-6500 K, channel balancing |
| `Layouts` | 2CH and a custom layout with tied outputs, two chains in parallel |
| `PowerLimit` | 8x8 matrix limited to 1.5 A, current word versus PWM |
| `Esp32Smooth` | render task clocked by `esp_timer`, mutex, `CrixelGlide`, saving settings safely with `waitIdle()` |

## Protocol

WS2913 datasheet V1.3 with SET tied to VDD (16-bit mode): a 16-bit current word `IR4..0 IG4..0 IB4..0 1` once per
frame (every chip passes it on), then 48 bits per pixel (OUTR, OUTG, OUTB, 16 bits each, MSB first), then at
least 280 us low. Bit timing on the ESP32 RMT: 0 = 300 / 950 ns, 1 = 650 / 650 ns.

## Development

```sh
pio test -e native          # unit tests of the core on the host (frame format, layouts, current, white, limit, fx)
tools/build_examples.sh     # compiles every example for esp32dev, must build without warnings
```

## Status

Version 0.4.0. Running on hardware with ESP32 DevKits and an ESP32-D0WDQ6: single crixel pixels and a 60-pixel
ring (bit timing, current word, fades and limits checked through telemetry; flicker and colour judged by eye).
The examples are compiled, not all of them have run on hardware yet. New in 0.4.0 and covered by unit tests only:
`updateLength()` switching pixels off, `setWhiteSweep()`, `CrixelWhiteFade`, `setAutoCurrent()`.

## License

MIT, see [LICENSE](LICENSE).
