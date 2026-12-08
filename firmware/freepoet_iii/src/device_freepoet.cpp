#include "freepoet_trellis.h"

#include <algorithm>
#include <string.h>

#include "pico/time.h"
#include "tusb.h"

extern "C" {
#include "device.h"
#include "device_ext.h"
#include "flash.h"
#include "serial.h"
#include "util.h"
}

extern uint8_t mode;
extern uint8_t g_usb_mode;

static FreePoetTrellis trellis;
static bool runScript = true;

static constexpr uint8_t GRID_EVENTS_MAX = 64;
static uint8_t gridEventCount = 0;
static struct {
    uint8_t x;
    uint8_t y;
    uint8_t z;
} gridEvents[GRID_EVENTS_MAX];

static void gridAddEvent(uint8_t x, uint8_t y, uint8_t z) {
    if (gridEventCount >= GRID_EVENTS_MAX) {
        return;
    }
    gridEvents[gridEventCount].x = x;
    gridEvents[gridEventCount].y = y;
    gridEvents[gridEventCount].z = z;
    gridEventCount++;
}

static void collectKeyEvents() {
    for (uint8_t key = 0; key < FreePoetTrellis::kLedCount; key++) {
        uint8_t x = key / FreePoetTrellis::kRows;
        uint8_t y = key % FreePoetTrellis::kRows;
        if (trellis.wasKeyPressed(key)) {
            gridAddEvent(x, y, 1);
        } else if (trellis.wasKeyReleased(key)) {
            gridAddEvent(x, y, 0);
        }
    }
}

extern "C" bool check_device_key() {
    for (uint8_t i = 0; i < 60; i++) {
        trellis.scanKeypadFast();
        if (trellis.isKeyPressed(0)) {
            return true;
        }
        sleep_ms(10);
    }
    return false;
}

static void showStatusRamp() {
    for (uint8_t x = 0; x < FreePoetTrellis::kCols; x++) {
        trellis.setGridLed(x, 0, x);
    }
    trellis.refresh();
}

static void modeCheck() {
    uint8_t saved = flash_read_mode();
    mode = (saved == 1) ? 1 : 0;
    runScript = true;

    if (!check_device_key()) {
        return;
    }

    if (mode == 1) {
        mode = 0;
        uint16_t held = 0;
        showStatusRamp();
        while (held < 256) {
            trellis.scanKeypadFast();
            if (!trellis.isKeyPressed(0)) {
                break;
            }
            trellis.setGridLed((held / 16) % FreePoetTrellis::kCols, 1, held % 16);
            trellis.refresh();
            sleep_ms(5);
            held++;
        }
        if (held >= 256) {
            runScript = false;
        }
    } else {
        mode = 1;
    }

    flash_write_mode(mode);
    g_usb_mode = mode;
}

static bool shouldEnterLedValueRgbMode() {
    const uint8_t topRight = 15 * FreePoetTrellis::kRows;
    const uint8_t bottomRight = 15 * FreePoetTrellis::kRows + 7;

    for (uint8_t i = 0; i < 15; i++) {
        trellis.scanKeypadFast();
        sleep_ms(5);
    }

    return trellis.isKeyPressed(topRight) && trellis.isKeyPressed(bottomRight);
}

static void showLedValueDemo() {
    trellis.setAllLedLevels(0);

    for (uint8_t col = 0; col < FreePoetTrellis::kCols; col++) {
        trellis.setGridRgb(col, 0, trellis.getLevelRed(col), trellis.getLevelGreen(col), trellis.getLevelBlue(col));
        trellis.setGridRgb(col, 1, 200, 0, 0);
        trellis.setGridRgb(col, 2, 60, 0, 0);
        trellis.setGridRgb(col, 3, 0, 200, 0);
        trellis.setGridRgb(col, 4, 0, 60, 0);
        trellis.setGridRgb(col, 5, 0, 0, 200);
        trellis.setGridRgb(col, 6, 0, 0, 60);

        uint8_t r = 0;
        uint8_t g = 0;
        uint8_t b = 0;
        if (col == trellis.getCurrentPresetIndex()) {
            r = 200;
            g = 200;
            b = 200;
        } else {
            FreePoetTrellis::getPresetColor(col, 8, &r, &g, &b);
            r /= 3;
            g /= 3;
            b /= 3;
        }
        trellis.setGridRgb(col, 7, r, g, b);
    }

    trellis.refresh();
}

static void adjustRgbValue(uint8_t level, int16_t redDelta, int16_t greenDelta, int16_t blueDelta) {
    if (level >= FreePoetTrellis::kCols) {
        return;
    }
    trellis.adjustLevelColor(level, redDelta, greenDelta, blueDelta);
}

static void runLedValueRgbMode() {
    static constexpr uint32_t RGB_ADJUST_INITIAL_DELAY_MS = 500;
    static constexpr uint32_t RGB_ADJUST_REPEAT_DELAY_MS = 50;
    static constexpr uint32_t CALIBRATION_SAVE_DELAY_MS = 600;

    bool rgbAdjustInitialDelayDone = false;
    bool rgbButtonsHeld = false;
    bool calibrationDirty = false;
    uint32_t rgbAdjustRepeatMs = to_ms_since_boot(get_absolute_time());
    uint32_t lastChangeMs = rgbAdjustRepeatMs;

    trellis.setIntensity(15);
    showLedValueDemo();

    while (true) {
        uint32_t now = to_ms_since_boot(get_absolute_time());

        if (trellis.scanKeypad()) {
            bool needsUpdate = false;
            rgbButtonsHeld = false;

            for (uint8_t col = 0; col < FreePoetTrellis::kCols; col++) {
                uint8_t keyIndex = col * FreePoetTrellis::kRows + 7;
                if (trellis.wasKeyPressed(keyIndex)) {
                    trellis.loadPreset(col);
                    calibrationDirty = true;
                    lastChangeMs = now;
                    needsUpdate = true;
                }
            }

            for (uint8_t col = 0; col < FreePoetTrellis::kCols; col++) {
                for (uint8_t row = 1; row <= 6; row++) {
                    uint8_t keyIndex = col * FreePoetTrellis::kRows + row;
                    bool shouldAdjust = false;

                    if (trellis.wasKeyPressed(keyIndex)) {
                        shouldAdjust = true;
                        rgbAdjustRepeatMs = now;
                        rgbAdjustInitialDelayDone = false;
                    }

                    if (trellis.isKeyPressed(keyIndex)) {
                        rgbButtonsHeld = true;

                        if (!rgbAdjustInitialDelayDone) {
                            if (now - rgbAdjustRepeatMs > RGB_ADJUST_INITIAL_DELAY_MS) {
                                rgbAdjustInitialDelayDone = true;
                                rgbAdjustRepeatMs = now;
                                shouldAdjust = true;
                            }
                        } else if (now - rgbAdjustRepeatMs > RGB_ADJUST_REPEAT_DELAY_MS) {
                            rgbAdjustRepeatMs = now;
                            shouldAdjust = true;
                        }
                    }

                    if (shouldAdjust) {
                        int16_t redDelta = 0;
                        int16_t greenDelta = 0;
                        int16_t blueDelta = 0;

                        switch (row) {
                        case 1: redDelta = 1; break;
                        case 2: redDelta = -1; break;
                        case 3: greenDelta = 1; break;
                        case 4: greenDelta = -1; break;
                        case 5: blueDelta = 1; break;
                        case 6: blueDelta = -1; break;
                        default: break;
                        }

                        adjustRgbValue(col, redDelta, greenDelta, blueDelta);
                        calibrationDirty = true;
                        lastChangeMs = now;
                        needsUpdate = true;
                    }
                }
            }

            if (!rgbButtonsHeld) {
                rgbAdjustInitialDelayDone = false;
            }

            if (needsUpdate) {
                showLedValueDemo();
            }
        }

        if (calibrationDirty && !rgbButtonsHeld && now - lastChangeMs > CALIBRATION_SAVE_DELAY_MS) {
            trellis.saveActivePreset();
            calibrationDirty = false;
        }

        sleep_ms(1);
    }
}

extern "C" void device_init() {
    trellis.begin();
    if (shouldEnterLedValueRgbMode()) {
        runLedValueRgbMode();
    }
    modeCheck();
    trellis.clear();

    if (mode == 0) {
        trellis.setGridLed(0, 0, 15);
        trellis.setGridLed(7, 0, 15);
        trellis.setGridLed(15, 0, 15);
    } else {
        trellis.setGridLed(0, 0, 15);
    }
    trellis.refresh();
    sleep_ms(100);
    trellis.clear();
}

extern "C" void device_task() {
    static uint8_t readIndex = 0;

    if (trellis.scanKeypad()) {
        collectKeyEvents();
    }

    while (gridEventCount > 0) {
        vm_handle_grid_key(gridEvents[readIndex].x, gridEvents[readIndex].y, gridEvents[readIndex].z);
        readIndex++;
        if (readIndex == gridEventCount) {
            gridEventCount = 0;
            readIndex = 0;
        }
    }

    if (trellis.isDirty()) {
        trellis.refresh();
    }
}

extern "C" void device_handle_serial(uint8_t *data, uint32_t len) {
    (void)data;
    (void)len;
}

extern "C" void device_led_set(int x, int y, int z, int rel) {
    if (x < 0 || x >= FreePoetTrellis::kCols || y < 0 || y >= FreePoetTrellis::kRows) {
        return;
    }
    int level = rel ? z + trellis.getGridLed((uint8_t)x, (uint8_t)y) : z;
    level = clamp(level, 0, 15);
    trellis.setGridLed((uint8_t)x, (uint8_t)y, (uint8_t)level);
}

extern "C" int device_led_get(int x, int y) {
    int xx = ((x % FreePoetTrellis::kCols) + FreePoetTrellis::kCols) % FreePoetTrellis::kCols;
    int yy = ((y % FreePoetTrellis::kRows) + FreePoetTrellis::kRows) % FreePoetTrellis::kRows;
    return trellis.getGridLed((uint8_t)xx, (uint8_t)yy);
}

extern "C" void device_led_all(int z, int rel) {
    if (rel) {
        for (uint8_t y = 0; y < FreePoetTrellis::kRows; y++) {
            for (uint8_t x = 0; x < FreePoetTrellis::kCols; x++) {
                int level = clamp(z + trellis.getGridLed(x, y), 0, 15);
                trellis.setGridLed(x, y, (uint8_t)level);
            }
        }
    } else {
        trellis.setAllLedLevels((uint8_t)clamp(z, 0, 15));
    }
}

extern "C" void device_intensity(int z) {
    trellis.setIntensity((uint8_t)clamp(z, 0, 15));
}

extern "C" void device_mark_dirty(void) {
    trellis.markDirty();
}

extern "C" int device_cols(void) {
    return FreePoetTrellis::kCols;
}

extern "C" int device_rows(void) {
    return FreePoetTrellis::kRows;
}

extern "C" void device_color_set(int r, int g, int b) {
    trellis.setGridColor((uint8_t)clamp(r, 0, 255), (uint8_t)clamp(g, 0, 255), (uint8_t)clamp(b, 0, 255));
}

static const char *deviceHelp =
    "grid\n"
    "  event_grid(x,y,z)  (alias: grid)\n"
    "  grid_led(x,y,z,rel)\n"
    "  grid_led_get(x,y)\n"
    "  grid_led_all(z,rel)\n"
    "  grid_intensity(z)\n"
    "  grid_color(r,g,b)\n"
    "  grid_refresh()\n"
    "  grid_size_x()\n"
    "  grid_size_y()\n";

extern "C" const char *device_help_txt() {
    return deviceHelp;
}

extern "C" const char *device_id() {
    return "freepoet grid";
}

extern "C" const char *device_version() {
    return "v260503-iii";
}

extern "C" const char *device_str1() {
    return "monome";
}

extern "C" const char *device_str2() {
    return mode ? "grid" : "iii grid";
}

bool device_run_script_enabled(void) {
    return runScript;
}

typedef enum {
    SYS_QUERY = 0x00,
    SYS_QUERY_ID = 0x01,
    SYS_WRITE_ID = 0x02,
    SYS_GET_OFFSET = 0x03,
    SYS_SET_OFFSET = 0x04,
    SYS_GET_SIZE = 0x05,
    SYS_SET_SIZE = 0x06,
    SYS_GET_ADDR = 0x07,
    SYS_SET_ADDR = 0x08,
    SYS_GET_VERSION = 0x0F,
    LED_OFF = 0x10,
    LED_ON = 0x11,
    LED_ALL_OFF = 0x12,
    LED_ALL_ON = 0x13,
    LED_MAP = 0x14,
    LED_ROW = 0x15,
    LED_COL = 0x16,
    LED_INTENSITY = 0x17,
    LED_LEVEL = 0x18,
    LED_LEVEL_ALL = 0x19,
    LED_LEVEL_MAP = 0x1A,
    LED_LEVEL_ROW = 0x1B,
    LED_LEVEL_COL = 0x1C,
    // RGB fork: full colour per key (outside the monome serial ranges, so
    // standard monome software never sends them). Colours are scaled by the
    // intensity (0x17) and the whole frame by the brightness limit.
    RGB_QUERY = 0xE0,    // [0xE0] -> [0xE0, version, requested mA hi, lo, limit mA hi, lo]
    LED_RGB = 0xE1,      // [0xE1, x, y, r, g, b]
    LED_RGB_MAP = 0xE2,  // [0xE2, x, y, 64 x (r, g, b)]: an 8x8 block, rows top down, x left to right
    LED_RGB_ALL = 0xE3   // [0xE3, r, g, b]
} Command;

static constexpr uint8_t RGB_PROTOCOL_VERSION = 1;

static uint8_t commandLength(uint8_t cmd) {
    switch (cmd) {
    case SYS_QUERY: return 1;
    case SYS_QUERY_ID: return 1;
    case SYS_WRITE_ID: return 33;
    case SYS_GET_OFFSET: return 1;
    case SYS_SET_OFFSET: return 4;
    case SYS_GET_SIZE: return 1;
    case SYS_SET_SIZE: return 3;
    case SYS_GET_ADDR: return 1;
    case SYS_SET_ADDR: return 3;
    case SYS_GET_VERSION: return 1;
    case LED_OFF: return 3;
    case LED_ON: return 3;
    case LED_ALL_OFF: return 1;
    case LED_ALL_ON: return 1;
    case LED_MAP: return 11;
    case LED_ROW: return 4;
    case LED_COL: return 4;
    case LED_INTENSITY: return 2;
    case LED_LEVEL: return 4;
    case LED_LEVEL_ALL: return 2;
    case LED_LEVEL_MAP: return 35;
    case LED_LEVEL_ROW: return 7;
    case LED_LEVEL_COL: return 7;
    case RGB_QUERY: return 1;
    case LED_RGB: return 6;
    case LED_RGB_MAP: return 3 + 64 * 3;
    case LED_RGB_ALL: return 4;
    default: return 0;
    }
}

// Reported for SYS_QUERY_ID and overwritable via SYS_WRITE_ID.
static char monomeDeviceId[32] = "FP-Grid";

static void writeCdc(const uint8_t *data, uint32_t len) {
    uint32_t written = 0;
    uint32_t guard = 0;
    while (written < len && guard < 10000) {
        uint32_t n = tud_cdc_n_write(0, data + written, len - written);
        written += n;
        tud_cdc_n_write_flush(0);
        if (n == 0) {
            tud_task();
            guard++;
        }
    }
}

static void parseMonomeCommand(const uint8_t *b) {
    switch (b[0]) {
    case SYS_QUERY: {
        uint8_t packet[3] = {0x00, 0x01, 0x02};
        writeCdc(packet, sizeof(packet));
        packet[1] = 0x02;
        writeCdc(packet, sizeof(packet));
        break;
    }
    case SYS_QUERY_ID: {
        uint8_t packet[33];
        memset(packet, 0, sizeof(packet));
        packet[0] = 0x01;
        memcpy(&packet[1], monomeDeviceId, sizeof(monomeDeviceId));
        writeCdc(packet, sizeof(packet));
        break;
    }
    case SYS_WRITE_ID:
        memcpy(monomeDeviceId, b + 1, sizeof(monomeDeviceId));
        break;
    case SYS_GET_OFFSET: {
        uint8_t packet[4] = {0x02, 0x01, 0, 0};
        writeCdc(packet, sizeof(packet));
        break;
    }
    case SYS_GET_SIZE: {
        uint8_t packet[3] = {0x03, FreePoetTrellis::kCols, FreePoetTrellis::kRows};
        writeCdc(packet, sizeof(packet));
        break;
    }
    // Consumed for framing only, no response — same as the pre-iii firmware.
    case SYS_SET_OFFSET:
    case SYS_SET_SIZE:
    case SYS_GET_ADDR:
    case SYS_SET_ADDR:
    case SYS_GET_VERSION:
        break;
    case LED_OFF:
        if (b[1] < FreePoetTrellis::kCols && b[2] < FreePoetTrellis::kRows) trellis.setGridLed(b[1], b[2], 0);
        break;
    case LED_ON:
        if (b[1] < FreePoetTrellis::kCols && b[2] < FreePoetTrellis::kRows) trellis.setGridLed(b[1], b[2], 15);
        break;
    case LED_ALL_OFF:
        trellis.setAllLedLevels(0);
        break;
    case LED_ALL_ON:
        trellis.setAllLedLevels(15);
        break;
    case LED_MAP: {
        uint8_t xoff = b[1] & 0x08;
        uint8_t yoff = b[2] & 0x08;
        if (yoff > 0) break;
        for (uint8_t y = 0; y < 8; y++) {
            for (uint8_t x = 0; x < 8; x++) {
                trellis.setGridLed(xoff + x, yoff + y, ((b[3 + y] >> x) & 1u) ? 15 : 0);
            }
        }
        break;
    }
    case LED_ROW: {
        uint8_t xoff = b[1] & 0x08;
        if (b[2] >= FreePoetTrellis::kRows) break;
        for (uint8_t x = 0; x < 8; x++) {
            trellis.setGridLed(xoff + x, b[2], ((b[3] >> x) & 1u) ? 15 : 0);
        }
        break;
    }
    case LED_COL: {
        if (b[1] >= FreePoetTrellis::kCols) break;
        uint8_t yoff = b[2] & 0x08;
        if (yoff > 0) break;
        for (uint8_t y = 0; y < 8; y++) {
            trellis.setGridLed(b[1], yoff + y, ((b[3] >> y) & 1u) ? 15 : 0);
        }
        break;
    }
    case LED_INTENSITY:
        trellis.setIntensity(std::min<uint8_t>(b[1], 15));
        break;
    case LED_LEVEL:
        if (b[1] < FreePoetTrellis::kCols && b[2] < FreePoetTrellis::kRows) trellis.setGridLed(b[1], b[2], b[3] & 0x0F);
        break;
    case LED_LEVEL_ALL:
        trellis.setAllLedLevels(b[1] & 0x0F);
        break;
    case LED_LEVEL_MAP: {
        uint8_t xoff = b[1] & 0x08;
        uint8_t yoff = b[2] & 0x08;
        if (yoff > 0) break;
        for (uint8_t y = 0; y < 8; y++) {
            for (uint8_t xx = 0; xx < 4; xx++) {
                uint8_t z = b[3 + xx + y * 4];
                trellis.setGridLed(xoff + xx * 2, y, z >> 4);
                trellis.setGridLed(xoff + xx * 2 + 1, y, z & 0x0F);
            }
        }
        break;
    }
    case LED_LEVEL_ROW: {
        uint8_t xoff = b[1] & 0x08;
        if (b[2] >= FreePoetTrellis::kRows) break;
        for (uint8_t xx = 0; xx < 4; xx++) {
            trellis.setGridLed(xoff + xx * 2, b[2], b[3 + xx] >> 4);
            trellis.setGridLed(xoff + xx * 2 + 1, b[2], b[3 + xx] & 0x0F);
        }
        break;
    }
    case LED_LEVEL_COL: {
        if (b[1] >= FreePoetTrellis::kCols) break;
        uint8_t yoff = b[2] & 0x08;
        if (yoff > 0) break;
        for (uint8_t yy = 0; yy < 4; yy++) {
            trellis.setGridLed(b[1], yy * 2, b[3 + yy] >> 4);
            trellis.setGridLed(b[1], yy * 2 + 1, b[3 + yy] & 0x0F);
        }
        break;
    }
    case RGB_QUERY: {
        const uint32_t requested = std::min<uint32_t>(trellis.requestedMilliamps(), 0xFFFF);
        const uint32_t limit = FreePoetTrellis::kLedBudgetMilliamps;
        uint8_t packet[6] = {RGB_QUERY, RGB_PROTOCOL_VERSION, (uint8_t)(requested >> 8), (uint8_t)requested,
                             (uint8_t)(limit >> 8), (uint8_t)limit};
        writeCdc(packet, sizeof(packet));
        break;
    }
    case LED_RGB:
        if (b[1] < FreePoetTrellis::kCols && b[2] < FreePoetTrellis::kRows) trellis.setGridRgb(b[1], b[2], b[3], b[4], b[5]);
        break;
    case LED_RGB_MAP: {
        uint8_t xoff = b[1] & 0x08;
        uint8_t yoff = b[2] & 0x08;
        if (yoff > 0) break;
        const uint8_t *c = b + 3;
        for (uint8_t y = 0; y < 8; y++) {
            for (uint8_t x = 0; x < 8; x++, c += 3) {
                trellis.setGridRgb(xoff + x, y, c[0], c[1], c[2]);
            }
        }
        break;
    }
    case LED_RGB_ALL:
        trellis.setAllRgb(b[1], b[2], b[3]);
        break;
    default:
        break;
    }
}

static void sendMonomeKey(uint8_t x, uint8_t y, uint8_t z) {
    uint8_t packet[3] = {(uint8_t)(z ? 0x21 : 0x20), x, y};
    writeCdc(packet, sizeof(packet));
}

static constexpr uint32_t MONOME_REFRESH_INTERVAL_US = 8000;
static constexpr uint32_t MONOME_RESYNC_INTERVAL_US = 500000;

extern "C" void device_monome_loop() {
    static uint8_t rx[256];
    uint16_t rxRead = 0;
    uint16_t rxWrite = 0;
    uint64_t lastRefreshUs = 0;

    trellis.clear();

    while (true) {
        tud_task();

        // Move any partially received command back to the front. Whenever a
        // command length does not divide the 64 byte CDC packet size (0x1A is
        // 35 bytes) rxRead never lands exactly on rxWrite, so without this the
        // write cursor only ever grows and reads stop once it reaches sizeof(rx).
        if (rxRead > 0) {
            rxWrite -= rxRead;
            if (rxWrite > 0) {
                memmove(rx, rx + rxRead, rxWrite);
            }
            rxRead = 0;
        }

        if (rxWrite < sizeof(rx) && tud_cdc_n_available(0)) {
            rxWrite += tud_cdc_n_read(0, rx + rxWrite, sizeof(rx) - rxWrite);
        }

        while (rxRead != rxWrite) {
            uint8_t cmdLen = commandLength(rx[rxRead]);
            if (cmdLen == 0) {
                // Unknown opcode: resync on the next byte instead of dropping
                // the complete commands queued behind it.
                rxRead++;
                continue;
            }
            if (cmdLen > (rxWrite - rxRead)) {
                break;
            }
            parseMonomeCommand(rx + rxRead);
            rxRead += cmdLen;
        }

        if (trellis.scanKeypad()) {
            for (uint8_t key = 0; key < FreePoetTrellis::kLedCount; key++) {
                uint8_t x = key / FreePoetTrellis::kRows;
                uint8_t y = key % FreePoetTrellis::kRows;
                if (trellis.wasKeyPressed(key)) {
                    sendMonomeKey(x, y, 1);
                } else if (trellis.wasKeyReleased(key)) {
                    sendMonomeKey(x, y, 0);
                }
            }
        }

        // Rate limit to the 8 ms cadence the pre-iii firmware used; at that
        // spacing the previous DMA frame has always drained, so refresh()
        // returns without blocking and cannot starve tud_task(). When idle,
        // re-send the frame every 500 ms so a pixel glitched by noise on the
        // LED chain self-heals instead of staying stuck until the next host
        // update.
        uint64_t now = time_us_64();
        if ((trellis.isDirty() && now - lastRefreshUs >= MONOME_REFRESH_INTERVAL_US) ||
            now - lastRefreshUs >= MONOME_RESYNC_INTERVAL_US) {
            trellis.refresh();
            lastRefreshUs = now;
        }
    }
}
