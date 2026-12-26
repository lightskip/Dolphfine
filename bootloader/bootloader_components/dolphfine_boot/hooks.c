// This is the "way home". The bootloader is the first thing that runs, before any firmware.
//
//   Power switch or reset button -> forget the chosen firmware -> Dolphfine starts
//   Firmware restarts itself / wakes from sleep -> leave it alone -> same firmware again
//
// "Forgetting" = erasing the otadata area. When it is blank, the chip boots the
// "factory" partition, and that is where Dolphfine lives.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_rom_sys.h"
#include "soc/reset_reasons.h"

// from ESP-IDF's bootloader_flash_priv.h
esp_err_t bootloader_flash_read(size_t from, void *to, size_t size, bool decrypt);
esp_err_t bootloader_flash_erase_range(uint32_t start, uint32_t size);

#define OTADATA_OFFSET 0xE000
#define OTADATA_SIZE   0x2000
#define SECTOR         0x1000

void bootloader_hooks_include(void) {}

static int is_blank(uint32_t addr)
{
    uint32_t word = 0;
    bootloader_flash_read(addr, &word, sizeof(word), false);
    return word == 0xFFFFFFFF;
}

void bootloader_after_init(void)
{
    soc_reset_reason_t why = esp_rom_get_reset_reason(0);
    int go_home = why == RESET_REASON_CHIP_POWER_ON   // power switch, reset button
               || why == RESET_REASON_SYS_BROWN_OUT   // battery dipped
               || why == RESET_REASON_CORE_USB_UART;  // the PC reset it after flashing
    if (go_home && !(is_blank(OTADATA_OFFSET) && is_blank(OTADATA_OFFSET + SECTOR))) {
        bootloader_flash_erase_range(OTADATA_OFFSET, OTADATA_SIZE);
    }
}
