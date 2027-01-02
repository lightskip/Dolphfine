// Plays the little sounds. The files are made by sounds/make_sounds.py and
// turned into sound_data.h by tools/pack_sounds.py.
#include "sound.h"
#include "sound_data.h"
#include <Wire.h>
#include <driver/i2s_std.h>

constexpr uint8_t QUIET = 0xA7, LOUD = 0xB7;   // 0xBF = full, every 2 steps down = 1 dB quieter
static volatile uint8_t volume = QUIET;

static i2s_chan_handle_t out = nullptr, ear = nullptr;
static SemaphoreHandle_t gate = nullptr;                // nobody plays while the microphone gets switched
static volatile float steady = 0;
static void send(const void* b, size_t n) { size_t w; xSemaphoreTake(gate, portMAX_DELAY); if (out) i2s_channel_write(out, b, n, &w, 200); xSemaphoreGive(gate); }
static QueueHandle_t wish = nullptr;
static volatile bool on = false;
static volatile int deep = 1;
void soundDeep(bool v) { deep = v ? 2 : 1; }

// A sound from the PC belongs to whoever took it out of here last, and that one frees it.
static uint8_t* volatile own = nullptr; static portMUX_TYPE ownMux = portMUX_INITIALIZER_UNLOCKED;
static uint8_t* swapOwn(uint8_t* now) { portENTER_CRITICAL(&ownMux); uint8_t* was = own; own = now; portEXIT_CRITICAL(&ownMux); return was; }
constexpr uint8_t OWN = 100;

static void player(void*) {
    // Sounds are stored at 16 kHz mono, the chip runs at 48 kHz stereo: every step becomes 3 pairs.
    static int16_t b[160 * 3 * 2];
    uint8_t s;
    while (true) {
        if (!xQueueReceive(wish, &s, steady > 0 ? 0 : portMAX_DELAY)) {
            static float at = 0;
            for (int k = 0; k < 480; k++) { b[k * 2] = b[k * 2 + 1] = sinf(at) * 9000; at += 6.2831853f * steady / 48000; if (at > 6.2831853f) at -= 6.2831853f; }
            send(b, sizeof b); continue;
        }
    again:
        uint8_t* mine = s == OWN ? swapOwn(nullptr) : nullptr; const uint8_t* data = mine ? mine + 4 : SOUND_DATA;
        if (!mine && s >= SOUND_COUNT) continue;        // only woken up for a tone
        int at = mine ? 0 : SOUND_START[s], n = mine ? *(uint32_t*)mine * 2 : SOUND_START[s + 1] - at, last = 0, now = 0, size = 0;      // 4 bits say how far the next step goes (IMA ADPCM)
        const int slow = deep;                          // ORCUS: every step lasts longer, so the same sounds come out lower
        for (int i = 0; i < n && on; i += 160 / slow) {
            int m = min(160 / slow, n - i);
            for (int k = 0; k < m; k++, at++) {
                int code = data[at >> 1] >> (at & 1) * 4 & 15, step = SOUND_STEP[size], up = step >> 3;
                if (code & 4) up += step; if (code & 2) up += step >> 1; if (code & 1) up += step >> 2;
                now = constrain(code & 8 ? now - up : now + up, -32768, 32767); size = constrain(size + (code & 4 ? ((code & 3) + 1) * 2 : -1), 0, 88);
                for (int j = 1, all = 3 * slow; j <= all; j++) b[(k * all + j - 1) * 2] = b[(k * all + j - 1) * 2 + 1] = last + (now - last) * j / all;
                last = now;
            }
            send(b, m * 12 * slow);
            if (xQueueReceive(wish, &s, 0)) { free(mine); goto again; }
        }
        free(mine);
    }
}

// Opens the sound chip (ES8311). Values from M5Stack's own M5Unified library (MIT).
static bool open(bool listen) {
    if (out) { i2s_channel_disable(out); i2s_del_channel(out); out = nullptr; }
    if (ear) { i2s_channel_disable(ear); i2s_del_channel(ear); ear = nullptr; }
    i2s_chan_config_t c = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    c.dma_desc_num = 3; c.dma_frame_num = 240;          // only 15 ms waiting in line, so sounds feel instant
    c.auto_clear = true;                                // silence when nothing plays
    if (i2s_new_channel(&c, &out, listen ? &ear : nullptr)) return false;
    i2s_std_config_t s = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(48000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = GPIO_NUM_41, .ws = GPIO_NUM_43, .dout = GPIO_NUM_42, .din = listen ? GPIO_NUM_46 : I2S_GPIO_UNUSED, .invert_flags = {}},
    };
    if (i2s_channel_init_std_mode(out, &s) || (ear && i2s_channel_init_std_mode(ear, &s)) || i2s_channel_enable(out) || (ear && i2s_channel_enable(ear))) return false;
    static const uint8_t SPEAK[][2] = {{0x00, 0x80}, {0x01, 0xB5}, {0x02, 0x18}, {0x0D, 0x01}, {0x0E, 0x6A}, {0x12, 0x00}, {0x13, 0x10}, {0x37, 0x08}};
    static const uint8_t HEAR[][2] = {{0x01, 0xBF}, {0x0E, 0x02}, {0x14, 0x18}, {0x17, 0xBF}, {0x1C, 0x6A}};
    bool ok = true;
    auto set = [&](const uint8_t* r) { Wire.beginTransmission(0x18); Wire.write(r[0]); Wire.write(r[1]); ok &= Wire.endTransmission() == 0; };
    for (auto& r : SPEAK) set(r);
    const uint8_t v[2] = {0x32, volume}; set(v);
    if (listen) for (auto& r : HEAR) set(r);
    return ok;
}
void soundBegin() {
    gate = xSemaphoreCreateMutex();
    if (!open(false) && !out) return;
    wish = xQueueCreate(1, 1);
    xTaskCreatePinnedToCore(player, "sound", 3072, nullptr, 3, nullptr, 0);
}
bool soundEar(bool v) { if (!gate) return false; xSemaphoreTake(gate, portMAX_DELAY); bool ok = open(v); xSemaphoreGive(gate); return ok; }
int soundHear(int16_t* o, int most) {
    static int16_t b[480]; size_t n; int have = 0;
    while (ear && have + 240 <= most && !i2s_channel_read(ear, b, sizeof b, &n, 0) && n == sizeof b) for (int i = 0; i < 240; i++) o[have++] = b[i * 2];
    return have;
}
void soundTone(float hz) { steady = hz; if (wish && hz > 0) { free(swapOwn(nullptr)); uint8_t x = SOUND_COUNT; xQueueOverwrite(wish, &x); } }
void soundLoud(int v) {
    on = v; volume = v == 2 ? LOUD : QUIET;
    Wire.beginTransmission(0x18); Wire.write(0x32); Wire.write(volume); Wire.endTransmission();
}
void soundPlay(Sound s) { if (on && wish) { free(swapOwn(nullptr)); uint8_t x = s; xQueueOverwrite(wish, &x); } }      // one from the PC that still waits is out
void soundOwn(uint8_t* data) { if (on && wish) { free(swapOwn(data)); uint8_t x = OWN; xQueueOverwrite(wish, &x); } else free(data); }
