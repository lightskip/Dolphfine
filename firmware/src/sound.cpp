// Plays the little sounds. The files are made by sounds/make_sounds.py and
// turned into sound_data.h by tools/pack_sounds.py.
#include "sound.h"
#include "sound_data.h"
#include <Wire.h>
#include <driver/i2s_std.h>

constexpr uint8_t VOLUME = 0xA7;   // loudness: 0xBF = full, every 2 steps down = 1 dB quieter

static i2s_chan_handle_t out = nullptr;
static QueueHandle_t wish = nullptr;
static volatile bool on = false;

static void player(void*) {
    // Sounds are stored at 16 kHz mono, the chip runs at 48 kHz stereo: every step becomes 3 pairs.
    static int16_t b[160 * 3 * 2];
    uint8_t s;
    while (true) {
        xQueueReceive(wish, &s, portMAX_DELAY);
    again:
        const int8_t* p = SOUND_DATA + SOUND_START[s];
        int n = SOUND_START[s + 1] - SOUND_START[s], last = 0;
        for (int i = 0; i < n && on; i += 160) {
            int m = min(160, n - i);
            for (int k = 0; k < m; k++) {
                int v = p[i + k] * SOUND_GAIN[s];
                for (int j = 1; j <= 3; j++) b[(k * 3 + j - 1) * 2] = b[(k * 3 + j - 1) * 2 + 1] = last + (v - last) * j / 3;
                last = v;
            }
            size_t w; i2s_channel_write(out, b, m * 12, &w, 200);
            if (xQueueReceive(wish, &s, 0)) goto again;
        }
    }
}

void soundBegin() {
    i2s_chan_config_t c = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    c.dma_desc_num = 3; c.dma_frame_num = 240;          // only 15 ms waiting in line, so sounds feel instant
    c.auto_clear = true;                                // silence when nothing plays
    if (i2s_new_channel(&c, &out, nullptr)) return;
    i2s_std_config_t s = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(48000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = GPIO_NUM_41, .ws = GPIO_NUM_43, .dout = GPIO_NUM_42, .din = I2S_GPIO_UNUSED, .invert_flags = {}},
    };
    if (i2s_channel_init_std_mode(out, &s) || i2s_channel_enable(out)) { out = nullptr; return; }
    // Wake up the sound chip (ES8311). Values from M5Stack's own M5Unified library (MIT).
    static const uint8_t SET[][2] = {{0x00, 0x80}, {0x01, 0xB5}, {0x02, 0x18}, {0x0D, 0x01}, {0x12, 0x00}, {0x13, 0x10}, {0x32, VOLUME}, {0x37, 0x08}};
    for (auto& r : SET) { Wire.beginTransmission(0x18); Wire.write(r[0]); Wire.write(r[1]); Wire.endTransmission(); }
    wish = xQueueCreate(1, 1);
    xTaskCreatePinnedToCore(player, "sound", 3072, nullptr, 3, nullptr, 0);
}
void soundOn(bool v) { on = v; }
void soundPlay(Sound s) { if (on && wish) { uint8_t x = s; xQueueOverwrite(wish, &x); } }
