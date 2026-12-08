#include "freepoet_trellis.h"

#include <algorithm>
#include <string.h>

#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/flash.h"
#include "ws2812.pio.h"

extern "C" {
#include "flash.h"
}

const uint8_t FreePoetTrellis::PRESET_VALUES_RED[FreePoetTrellis::kNumPresets][16] = {
    {0, 4, 12, 24, 36, 48, 60, 72, 84, 118, 140, 160, 182, 206, 230, 255},
    {0, 12, 24, 36, 52, 64, 76, 88, 100, 118, 140, 160, 182, 206, 230, 254},
    {0, 8, 20, 36, 52, 68, 84, 100, 116, 140, 164, 188, 210, 230, 245, 255},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 8, 20, 36, 52, 68, 84, 100, 116, 140, 164, 188, 210, 230, 245, 255},
    {0, 6, 16, 28, 42, 56, 70, 84, 98, 120, 142, 164, 186, 208, 230, 255},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 12, 28, 44, 62, 80, 98, 116, 134, 158, 182, 206, 226, 242, 252, 255},
    {0, 10, 24, 40, 58, 76, 94, 112, 130, 154, 178, 200, 220, 238, 250, 255},
    {0, 4, 10, 18, 26, 34, 42, 50, 58, 72, 86, 100, 114, 130, 145, 160},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 12, 28, 46, 66, 86, 106, 126, 146, 170, 194, 218, 236, 248, 255, 255},
    {0, 6, 14, 24, 36, 48, 60, 72, 84, 102, 120, 140, 160, 182, 205, 230},
    {0, 12, 28, 46, 66, 86, 106, 126, 146, 170, 194, 218, 236, 248, 255, 255},
    {0, 4, 10, 18, 28, 38, 48, 58, 68, 84, 100, 118, 138, 160, 185, 210}
};

const uint8_t FreePoetTrellis::PRESET_VALUES_GREEN[FreePoetTrellis::kNumPresets][16] = {
    {0, 4, 12, 24, 36, 48, 60, 72, 84, 118, 140, 160, 182, 206, 230, 255},
    {0, 6, 12, 18, 26, 32, 38, 44, 50, 59, 70, 80, 91, 103, 115, 127},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 8, 20, 36, 52, 68, 84, 100, 116, 140, 164, 188, 210, 230, 245, 255},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 8, 18, 32, 46, 60, 74, 88, 102, 124, 146, 168, 188, 206, 222, 235},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 8, 20, 36, 52, 68, 84, 100, 116, 140, 164, 188, 210, 230, 245, 255},
    {0, 4, 10, 18, 26, 34, 42, 50, 58, 70, 82, 94, 104, 112, 118, 120},
    {0, 2, 6, 12, 18, 24, 30, 36, 42, 52, 62, 72, 82, 92, 100, 105},
    {0, 10, 24, 42, 60, 78, 96, 114, 132, 158, 184, 210, 232, 248, 255, 255},
    {0, 6, 14, 26, 38, 50, 62, 74, 86, 104, 122, 142, 162, 184, 206, 230},
    {0, 4, 10, 18, 28, 38, 48, 58, 68, 82, 96, 110, 122, 132, 140, 145},
    {0, 4, 10, 18, 28, 38, 48, 58, 68, 84, 100, 118, 138, 160, 185, 210},
    {0, 5, 12, 20, 30, 40, 50, 60, 70, 84, 98, 112, 124, 134, 142, 147},
    {0, 6, 16, 28, 42, 56, 70, 84, 98, 120, 142, 166, 190, 216, 240, 255}
};

const uint8_t FreePoetTrellis::PRESET_VALUES_BLUE[FreePoetTrellis::kNumPresets][16] = {
    {0, 4, 12, 24, 36, 48, 60, 72, 84, 118, 140, 160, 182, 206, 230, 255},
    {0, 0, 0, 0, 6, 6, 6, 6, 6, 10, 11, 14, 20, 21, 24, 24},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 8, 20, 36, 52, 68, 84, 100, 116, 140, 164, 188, 210, 230, 245, 255},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 8, 20, 36, 52, 68, 84, 100, 116, 140, 164, 188, 210, 230, 245, 255},
    {0, 8, 20, 36, 52, 68, 84, 100, 116, 140, 164, 188, 210, 230, 245, 255},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 6, 16, 28, 42, 56, 70, 84, 98, 120, 142, 164, 186, 208, 230, 255},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 6, 16, 28, 42, 56, 70, 84, 98, 120, 142, 166, 190, 216, 240, 255},
    {0, 3, 8, 14, 22, 30, 38, 46, 54, 66, 78, 90, 100, 108, 114, 118},
    {0, 8, 20, 36, 52, 68, 84, 100, 116, 140, 164, 188, 210, 230, 245, 255},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 8, 20, 36, 52, 68, 84, 100, 116, 140, 164, 188, 210, 230, 245, 255}
};

struct __attribute__((packed)) CalibrationRecord {
    uint8_t magic[4];
    uint8_t currentPresetIndex;
    uint8_t red[16];
    uint8_t green[16];
    uint8_t blue[16];
};

static_assert(sizeof(CalibrationRecord) <= FLASH_PAGE_SIZE, "Calibration record must fit in one flash page");

static bool isValidCalibrationRecord(const CalibrationRecord &record) {
    return record.magic[0] == 'G' && record.magic[1] == 'R' && record.magic[2] == 'I' && record.magic[3] == 'D';
}

static uint8_t clampChannel(int16_t value) {
    if (value < 0) {
        return 0;
    }
    if (value > 255) {
        return 255;
    }
    return (uint8_t)value;
}

bool FreePoetTrellis::begin() {
    pioOffset = pio_add_program(pio, &ws2812_program);
    ws2812_program_init(pio, sm, pioOffset, LED_PIN, 800000, false);

    // Feed the strip by DMA. A 128 LED frame takes ~3.84 ms on the wire and
    // the joined TX FIFO only buffers ~240 us; feeding it from the CPU means
    // any interrupt (USB CDC traffic in particular) that stalls the put loop
    // for more than the latch threshold makes the strip latch a torn frame,
    // leaving random LEDs stuck at their previous level. DMA is paced by the
    // state machine's DREQ and is immune to interrupt latency.
    dmaChannel = dma_claim_unused_channel(true);
    dma_channel_config dmaCfg = dma_channel_get_default_config(dmaChannel);
    channel_config_set_transfer_data_size(&dmaCfg, DMA_SIZE_32);
    channel_config_set_read_increment(&dmaCfg, true);
    channel_config_set_write_increment(&dmaCfg, false);
    channel_config_set_dreq(&dmaCfg, pio_get_dreq(pio, sm, true));
    dma_channel_configure(dmaChannel, &dmaCfg, &pio->txf[sm], nullptr, kLedCount, false);

    loadCalibration();

    spi_init(spiPort, SPI_BAUD);
    gpio_set_function(SPI_RX_PIN, GPIO_FUNC_SPI);
    gpio_set_function(SPI_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(SPI_TX_PIN, GPIO_FUNC_SPI);
    gpio_pull_up(SPI_RX_PIN);

    gpio_init(KEYPAD_LATCH_PIN);
    gpio_set_dir(KEYPAD_LATCH_PIN, GPIO_OUT);
    gpio_put(KEYPAD_LATCH_PIN, 1);

    clear();
    scanKeypadFast();
    memcpy(previousFilteredState, filteredState, sizeof(filteredState));
    return true;
}

bool FreePoetTrellis::scanKeypad() {
    uint64_t now = time_us_64();
    if (now - lastScanUs < SCAN_INTERVAL_US) {
        return false;
    }
    scanKeypadFast();
    lastScanUs = now;
    return true;
}

void FreePoetTrellis::scanKeypadFast() {
    memcpy(previousFilteredState, filteredState, sizeof(filteredState));

    gpio_put(KEYPAD_LATCH_PIN, 0);
    sleep_us(1);
    gpio_put(KEYPAD_LATCH_PIN, 1);
    sleep_us(1);

    uint8_t raw[sizeof(currentState)] = {0};
    spi_read_blocking(spiPort, 0x00, raw, sizeof(raw));
    for (size_t i = 0; i < sizeof(currentState); i++) {
        currentState[i] = (uint8_t)~raw[i];
    }

    for (uint8_t key = 0; key < kLedCount; key++) {
        uint8_t byteIndex = key / 8;
        uint8_t bitIndex = key % 8;
        bool rawPressed = (currentState[byteIndex] & (1u << bitIndex)) != 0;
        bool filteredPressed = (filteredState[byteIndex] & (1u << bitIndex)) != 0;

        if (rawPressed == filteredPressed) {
            debounceCounter[key] = 0;
        } else if (++debounceCounter[key] >= debounceThreshold) {
            if (rawPressed) {
                filteredState[byteIndex] |= (uint8_t)(1u << bitIndex);
            } else {
                filteredState[byteIndex] &= (uint8_t)~(1u << bitIndex);
            }
            debounceCounter[key] = 0;
        }
    }

    for (size_t i = 0; i < sizeof(filteredState); i++) {
        keyPressed[i] = filteredState[i] & (uint8_t)~previousFilteredState[i];
        keyReleased[i] = previousFilteredState[i] & (uint8_t)~filteredState[i];
    }
}

bool FreePoetTrellis::isKeyPressed(uint8_t keyIndex) const {
    return readKeyBit(filteredState, keyIndex);
}

bool FreePoetTrellis::wasKeyPressed(uint8_t keyIndex) const {
    return readKeyBit(keyPressed, keyIndex);
}

bool FreePoetTrellis::wasKeyReleased(uint8_t keyIndex) const {
    return readKeyBit(keyReleased, keyIndex);
}

void FreePoetTrellis::setGridLed(uint8_t x, uint8_t y, uint8_t level) {
    if (x >= kCols || y >= kRows) {
        return;
    }
    uint8_t capped = std::min<uint8_t>(level, 15);
    uint16_t index = gridIndex(x, y);
    if (ledLevels[index] == capped && !ledIsRgb[index]) {
        return;
    }
    ledLevels[index] = capped;
    ledIsRgb[index] = false;  // a level replaces the key's own colour
    updatePhysicalColor(x, y);
    dirty = true;
}

void FreePoetTrellis::setGridRgb(uint8_t x, uint8_t y, uint8_t r, uint8_t g, uint8_t b) {
    if (x >= kCols || y >= kRows) {
        return;
    }
    uint16_t index = gridIndex(x, y);
    if (ledIsRgb[index] && ledRgb[index][0] == r && ledRgb[index][1] == g && ledRgb[index][2] == b) {
        return;
    }
    ledRgb[index][0] = r;
    ledRgb[index][1] = g;
    ledRgb[index][2] = b;
    ledIsRgb[index] = true;
    updatePhysicalColor(x, y);
    dirty = true;
}

void FreePoetTrellis::setAllRgb(uint8_t r, uint8_t g, uint8_t b) {
    for (uint16_t i = 0; i < kLedCount; i++) {
        ledRgb[i][0] = r;
        ledRgb[i][1] = g;
        ledRgb[i][2] = b;
        ledIsRgb[i] = true;
    }
    updateAllPhysicalColors();
    dirty = true;
}

uint32_t FreePoetTrellis::requestedMilliamps() const {
    return lastRequestedSum * kChannelMilliamps / 255u;
}

uint32_t FreePoetTrellis::sentMilliamps() const {
    return lastSentSum * kChannelMilliamps / 255u;
}

void FreePoetTrellis::setAllLedLevels(uint8_t level) {
    uint8_t capped = std::min<uint8_t>(level, 15);
    memset(ledLevels, capped, sizeof(ledLevels));
    memset(ledIsRgb, 0, sizeof(ledIsRgb));
    updateAllPhysicalColors();
    dirty = true;
}

void FreePoetTrellis::setIntensity(uint8_t level) {
    intensity = std::min<uint8_t>(level, 15);
    updateAllPhysicalColors();
    dirty = true;
}

void FreePoetTrellis::setGridColor(uint8_t r, uint8_t g, uint8_t b) {
    customRed = r;
    customGreen = g;
    customBlue = b;
    customColor = true;
    updateAllPhysicalColors();
    dirty = true;
}

uint8_t FreePoetTrellis::getGridLed(uint8_t x, uint8_t y) const {
    return ledLevels[gridIndex(x % kCols, y % kRows)];
}

uint8_t FreePoetTrellis::getLevelRed(uint8_t level) const {
    return ledValuesRed[std::min<uint8_t>(level, 15)];
}

uint8_t FreePoetTrellis::getLevelGreen(uint8_t level) const {
    return ledValuesGreen[std::min<uint8_t>(level, 15)];
}

uint8_t FreePoetTrellis::getLevelBlue(uint8_t level) const {
    return ledValuesBlue[std::min<uint8_t>(level, 15)];
}

uint8_t FreePoetTrellis::getCurrentPresetIndex() const {
    return currentPresetIndex;
}

void FreePoetTrellis::adjustLevelColor(uint8_t level, int16_t redDelta, int16_t greenDelta, int16_t blueDelta) {
    uint8_t capped = std::min<uint8_t>(level, 15);
    ledValuesRed[capped] = clampChannel((int16_t)ledValuesRed[capped] + redDelta);
    ledValuesGreen[capped] = clampChannel((int16_t)ledValuesGreen[capped] + greenDelta);
    ledValuesBlue[capped] = clampChannel((int16_t)ledValuesBlue[capped] + blueDelta);
    customColor = false;
    updateAllPhysicalColors();
    dirty = true;
}

void FreePoetTrellis::loadCalibration() {
    CalibrationRecord record = {};
    if (flash_read_calibration((uint8_t *)&record, sizeof(record)) && isValidCalibrationRecord(record)) {
        currentPresetIndex = record.currentPresetIndex < kNumPresets ? record.currentPresetIndex : kDefaultPresetIndex;
        memcpy(ledValuesRed, record.red, sizeof(ledValuesRed));
        memcpy(ledValuesGreen, record.green, sizeof(ledValuesGreen));
        memcpy(ledValuesBlue, record.blue, sizeof(ledValuesBlue));
        customColor = false;
        updateAllPhysicalColors();
        dirty = true;
        return;
    }

    loadPreset(kDefaultPresetIndex);
    saveCalibration();
}

void FreePoetTrellis::saveCalibration() {
    CalibrationRecord record = {};
    record.magic[0] = 'G';
    record.magic[1] = 'R';
    record.magic[2] = 'I';
    record.magic[3] = 'D';
    record.currentPresetIndex = currentPresetIndex;
    memcpy(record.red, ledValuesRed, sizeof(record.red));
    memcpy(record.green, ledValuesGreen, sizeof(record.green));
    memcpy(record.blue, ledValuesBlue, sizeof(record.blue));
    flash_write_calibration((const uint8_t *)&record, sizeof(record));
}

void FreePoetTrellis::resetCalibration() {
    loadPreset(kDefaultPresetIndex);
}

void FreePoetTrellis::loadPreset(uint8_t presetIndex) {
    if (presetIndex >= kNumPresets) {
        presetIndex = kDefaultPresetIndex;
    }

    currentPresetIndex = presetIndex;
    memcpy(ledValuesRed, PRESET_VALUES_RED[presetIndex], sizeof(ledValuesRed));
    memcpy(ledValuesGreen, PRESET_VALUES_GREEN[presetIndex], sizeof(ledValuesGreen));
    memcpy(ledValuesBlue, PRESET_VALUES_BLUE[presetIndex], sizeof(ledValuesBlue));
    customColor = false;
    updateAllPhysicalColors();
    dirty = true;
}

void FreePoetTrellis::saveActivePreset() {
    saveCalibration();
}

void FreePoetTrellis::getPresetColor(uint8_t presetIndex, uint8_t level, uint8_t *r, uint8_t *g, uint8_t *b) {
    uint8_t preset = presetIndex < kNumPresets ? presetIndex : kDefaultPresetIndex;
    uint8_t capped = std::min<uint8_t>(level, 15);
    if (r) *r = PRESET_VALUES_RED[preset][capped];
    if (g) *g = PRESET_VALUES_GREEN[preset][capped];
    if (b) *b = PRESET_VALUES_BLUE[preset][capped];
}

void FreePoetTrellis::clear() {
    memset(ledLevels, 0, sizeof(ledLevels));
    memset(ledIsRgb, 0, sizeof(ledIsRgb));
    memset(physicalColors, 0, sizeof(physicalColors));
    dirty = true;
    refresh();
}

void FreePoetTrellis::refresh() {
    // Let the previous frame drain completely: DMA done, FIFO empty, the
    // word in the shift register clocked out (~30 us), then the SK6812
    // reset-low gap so two frames can never blend into one.
    dma_channel_wait_for_finish_blocking(dmaChannel);
    while (!pio_sm_is_tx_fifo_empty(pio, sm)) {
        tight_loop_contents();
    }
    sleep_us(120);

    // Whole-frame brightness limit: estimate the LED current from the
    // channel values about to be sent and dim the whole frame to the budget.
    uint32_t sum = 0;
    for (uint16_t i = 0; i < kLedCount; i++) {
        const uint32_t c = physicalColors[i];
        sum += ((c >> 16u) & 0xFFu) + ((c >> 8u) & 0xFFu) + (c & 0xFFu);
    }
    static constexpr uint32_t kBudgetSum = kLedBudgetMilliamps * 255u / kChannelMilliamps;
    lastRequestedSum = sum;
    if (sum <= kBudgetSum) {
        for (uint16_t i = 0; i < kLedCount; i++) {
            frameBuffer[i] = physicalColors[i] << 8u;
        }
        lastSentSum = sum;
    } else {
        const uint32_t scale = (kBudgetSum << 16u) / sum;  // < 65536
        uint32_t sent = 0;
        for (uint16_t i = 0; i < kLedCount; i++) {
            const uint32_t c = physicalColors[i];
            const uint32_t g = (((c >> 16u) & 0xFFu) * scale) >> 16u;
            const uint32_t r = (((c >> 8u) & 0xFFu) * scale) >> 16u;
            const uint32_t b = ((c & 0xFFu) * scale) >> 16u;
            sent += g + r + b;
            frameBuffer[i] = ((g << 16u) | (r << 8u) | b) << 8u;
        }
        lastSentSum = sent;
    }
    dma_channel_set_read_addr(dmaChannel, frameBuffer, true);
    dirty = false;
}

bool FreePoetTrellis::isDirty() const {
    return dirty;
}

void FreePoetTrellis::markDirty() {
    dirty = true;
}

uint32_t FreePoetTrellis::levelToGrb(uint8_t level) const {
    uint8_t capped = std::min<uint8_t>(level, 15);
    uint8_t r;
    uint8_t g;
    uint8_t b;

    if (customColor) {
        uint16_t scale = std::min<uint16_t>((uint16_t)GAMMA_16[capped] * 2u, 255u);
        r = (uint8_t)(((uint16_t)customRed * scale) / 255u);
        g = (uint8_t)(((uint16_t)customGreen * scale) / 255u);
        b = (uint8_t)(((uint16_t)customBlue * scale) / 255u);
    } else {
        r = ledValuesRed[capped];
        g = ledValuesGreen[capped];
        b = ledValuesBlue[capped];
    }

    return rgbToGrb(r, g, b);
}

uint32_t FreePoetTrellis::rgbToGrb(uint8_t r, uint8_t g, uint8_t b) const {
    r = applyIntensity(r);
    g = applyIntensity(g);
    b = applyIntensity(b);
    return ((uint32_t)g << 16u) | ((uint32_t)r << 8u) | b;
}

uint8_t FreePoetTrellis::applyIntensity(uint8_t value) const {
    return (uint8_t)(((uint16_t)value * (uint16_t)(intensity + 1u)) / 16u);
}

uint16_t FreePoetTrellis::gridIndex(uint8_t x, uint8_t y) {
    return (uint16_t)y * kCols + x;
}

uint16_t FreePoetTrellis::physicalIndex(uint8_t x, uint8_t y) {
    return (uint16_t)x * kRows + y;
}

void FreePoetTrellis::updatePhysicalColor(uint8_t x, uint8_t y) {
    const uint16_t index = gridIndex(x, y);
    physicalColors[physicalIndex(x, y)] = ledIsRgb[index] ? rgbToGrb(ledRgb[index][0], ledRgb[index][1], ledRgb[index][2])
                                                          : levelToGrb(ledLevels[index]);
}

void FreePoetTrellis::updateAllPhysicalColors() {
    for (uint8_t y = 0; y < kRows; y++) {
        for (uint8_t x = 0; x < kCols; x++) {
            updatePhysicalColor(x, y);
        }
    }
}

bool FreePoetTrellis::readKeyBit(const uint8_t *state, uint8_t keyIndex) const {
    if (keyIndex >= kLedCount) {
        return false;
    }
    return (state[keyIndex / 8] & (1u << (keyIndex % 8))) != 0;
}
