# Changelog

## 0.3.0 (2026-12-20)

- `CrixelFade`: time based fade of a 16-bit value, curves linear / perceptual / ease, retarget without a jump
- `CrixelGlide`: exponential smoothing towards a target (sliders, network values)
- `crixelBlend()`: crossfade between two pixels, brightness perceptual and colour separate (no dip)
- `crixelInterpolate()`, `crixelSmooth()`
- `CrixelRing`: positions, distances, origin and direction on a ring
- `Crixel::setLinear()`, `setPixelLinear()`, `getLinear()`, `setWhiteLinear()` for float effects
- `Crixel::waitIdle()`: wait for the frame in flight, e.g. before flash writes on the ESP32
- `begin()` sends a black frame right away
- ESP32: RMT memory blocks are chosen automatically (as many as are free) unless given
- examples `SinglePixel`, `Strip`, `Ring`, `Esp32Smooth`; all examples on GPIO 21
- documentation in English, MIT license

## 0.2.0

- `requestedCurrent()`: current a frame would need without the limit
- ESP32: `canShow()` no longer logs "flush timeout" while a frame is going out

## 0.1.0

- first version: raw / percent / white, layouts with tied outputs, current word, current limit, ESP32 RMT output
