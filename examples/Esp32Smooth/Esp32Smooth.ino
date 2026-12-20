// Crixel - Esp32Smooth
// The pattern used in the crixel lamp firmware for perfectly even motion on an ESP32:
//   - frames are rendered by their own FreeRTOS task, clocked by esp_timer (microsecond accurate), so WiFi,
//     a web server or serial traffic in loop() cannot delay a frame
//   - one recursive mutex guards the strip and the shared state
//   - values that arrive in jumps (here: serial commands) glide smoothly (CrixelGlide)
//   - settings are written to flash only after waitIdle(): flash access stalls the RMT refill interrupt and
//     would corrupt a frame that is still on its way out
//   - the render task always yields one tick, so a mode that computes too long lowers the frame rate instead
//     of locking out WiFi and OTA
//
// Serial commands (115200): "b 40" brightness in %, "k 3000" colour temperature in K, "s" save.
//
// Wiring: GPIO 21 -> 100-330 ohm -> DIN, 10 kOhm DIN -> GND, common GND, pixels on their own supply.

#include <Crixel.h>
#include <Preferences.h>
#include <esp_timer.h>

#define DATA_PIN 21
#define NUM_PIXELS 60
#define FRAME_HZ 120   // 60 pixels take 3.9 ms on the wire, so up to about 250 Hz is possible

Crixel strip(NUM_PIXELS, DATA_PIN, CRIXEL_STAR);
Preferences prefs;

SemaphoreHandle_t lock;
struct Guard {
    Guard() { xSemaphoreTakeRecursive(lock, portMAX_DELAY); }
    ~Guard() { xSemaphoreGiveRecursive(lock); }
};

CrixelGlide brightness(150, 30);   // percent, perceived; 150 ms time constant
CrixelGlide kelvin(400, 4000);
TaskHandle_t renderTask;
uint32_t frames = 0, maxGapUs = 0, lastFrameUs = 0;

void renderFrame() {
    uint32_t now = millis();
    float b = brightness.updateAt(now), k = kelvin.updateAt(now);
    float t = now / 1000.0f;
    for (uint16_t i = 0; i < NUM_PIXELS; i++) {
        // a slow wave so the smoothness is visible
        float wave = 0.85f + 0.15f * sinf(6.2831853f * (i / (float)NUM_PIXELS - t / 8.0f));
        strip.setWhiteLinear(i, k, powf(b / 100.0f * wave, strip.gamma()));
    }
    strip.show();
    uint32_t us = micros();
    if (lastFrameUs && us - lastFrameUs > maxGapUs) maxGapUs = us - lastFrameUs;
    lastFrameUs = us;
    frames++;
}

void renderLoop(void *) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        {
            Guard g;
            renderFrame();
        }
        vTaskDelay(1);   // always leave a tick to loop() on this core
    }
}

void onTimer(void *) { xTaskNotifyGive(renderTask); }   // esp_timer task context

void setup() {
    lock = xSemaphoreCreateRecursiveMutex();
    strip.begin();   // first: black frame
    strip.setMaxCurrent(2000);
    Serial.begin(115200);

    prefs.begin("crixel-demo", false);
    if (prefs.isKey("b")) brightness.jump(prefs.getFloat("b", 30));
    if (prefs.isKey("k")) kelvin.jump(prefs.getFloat("k", 4000));

    xTaskCreatePinnedToCore(renderLoop, "render", 4096, nullptr, 10, &renderTask, ARDUINO_RUNNING_CORE);
    esp_timer_create_args_t args = {};
    args.callback = onTimer;
    args.name = "render";
    esp_timer_handle_t timer;
    esp_timer_create(&args, &timer);
    esp_timer_start_periodic(timer, 1000000 / FRAME_HZ);
}

void loop() {
    static String line;
    while (Serial.available()) {
        char c = Serial.read();
        if (c != '\n' && c != '\r') {
            line += c;
            continue;
        }
        line.trim();
        if (line.startsWith("b ")) {
            Guard g;
            brightness.set(constrain(line.substring(2).toFloat(), 0.0f, 100.0f));
        } else if (line.startsWith("k ")) {
            Guard g;
            kelvin.set(constrain(line.substring(2).toFloat(), 2700.0f, 6500.0f));
        } else if (line == "s") {
            Guard g;           // no new frame starts ...
            strip.waitIdle();  // ... and the last one is out: now the flash may be written
            prefs.putFloat("b", brightness.target());
            prefs.putFloat("k", kelvin.target());
            Serial.println("saved");
        }
        line = "";
    }

    static uint32_t lastReport = 0;
    if (millis() - lastReport >= 2000) {
        Guard g;
        Serial.printf("%.0f fps, max gap %.1f ms, %.0f mA, brightness %.1f %%, %.0f K\n", frames * 1000.0f / (millis() - lastReport),
                      maxGapUs / 1000.0f, strip.estimatedCurrent(), brightness.value(), kelvin.value());
        frames = maxGapUs = 0;
        lastReport = millis();
    }
}
