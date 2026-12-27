/*
 * ESP32 Emu Turbo — Retro-Go Target Configuration
 *
 * Hardware: ES3C28P (ESP32-S3 N16R8), ILI9341V 2.8" 240x320 SPI,
 *           touch capacitivo FT6336G (I2C), SD via SD_MMC 4-bit,
 *           bateria lida por ADC.
 */

// Target definition
#define RG_TARGET_NAME             "ES3C28P"

// Storage — SD card via SDMMC 4-bit
#define RG_STORAGE_ROOT             "/sd"
#define RG_STORAGE_SDMMC_HOST       SDMMC_HOST_SLOT_1
#define RG_STORAGE_SDMMC_SPEED      SDMMC_FREQ_HIGHSPEED

// Apps (emuladores) carregados do SD em vez de ficarem na flash:
// /sd/retro-go/apps/<app>.bin e gravado na particao compartilhada "slot".
// Gere os .bin com: python rg_tool.py build-sd --target es3c28p
#define RG_SD_APPS_PATH             RG_STORAGE_ROOT "/retro-go/apps"
#define RG_SD_SLOT_LABEL            "slot"

// Audio — desativado por enquanto
#define RG_AUDIO_USE_INT_DAC        0
#define RG_AUDIO_USE_EXT_DAC        0

// Video — ILI9341V SPI
#define RG_SCREEN_DRIVER            0   // 0 = ILI9341 SPI
#define RG_SCREEN_HOST              SPI2_HOST
#define RG_SCREEN_SPEED             SPI_MASTER_FREQ_40M
#define RG_SCREEN_WIDTH             240
#define RG_SCREEN_HEIGHT            320
#define RG_SCREEN_ROTATE            0   // Portrait
#define RG_SCREEN_BACKLIGHT         1

// Orientação e cor (MADCTL = BGR | rotation<<5; bits: 1=MV, 2=MX, 4=MY)
#define RG_SCREEN_RGB_BGR           1
#define RG_SCREEN_ROTATION          2  // MX+MY = girar 180°

// Sequência de init do ILI9341 (MADCTL/COLMOD já são enviados pelo driver)
#define RG_SCREEN_INIT()                                                   \
    ILI9341_CMD(0xCF, 0x00, 0xC1, 0x30);                                   \
    ILI9341_CMD(0xED, 0x64, 0x03, 0x12, 0x81);                             \
    ILI9341_CMD(0xE8, 0x85, 0x00, 0x78);                                   \
    ILI9341_CMD(0xCB, 0x39, 0x2C, 0x00, 0x34, 0x02);                       \
    ILI9341_CMD(0xF7, 0x20);                                               \
    ILI9341_CMD(0xEA, 0x00, 0x00);                                         \
    ILI9341_CMD(0xC0, 0x23);                                               \
    ILI9341_CMD(0xC1, 0x10);                                               \
    ILI9341_CMD(0xC5, 0x3E, 0x28);                                         \
    ILI9341_CMD(0xC7, 0x86);                                               \
    ILI9341_CMD(0xB1, 0x00, 0x18);                                         \
    ILI9341_CMD(0xB6, 0x08, 0x82, 0x27);                                   \
    ILI9341_CMD(0xF2, 0x00);                                               \
    ILI9341_CMD(0x26, 0x01);                                               \
    ILI9341_CMD(0xE0, 0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1,      \
                0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00);                 \
    ILI9341_CMD(0xE1, 0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1,      \
                0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F);                 \
    ILI9341_CMD(0x21);   /* INVON: o painel precisa de inversão */

// Battery — ADC (GPIO 9 = ADC1_CH8 no ESP32-S3)
#define RG_BATTERY_DRIVER          1
#define RG_BATTERY_ADC_UNIT        ADC_UNIT_1
#define RG_BATTERY_ADC_CHANNEL     ADC_CHANNEL_8

// mV do pino -> Volts reais (divisor da placa ~2.2, igual ao getBatteryVoltage)
#define RG_BATTERY_CALC_VOLTAGE(raw) \
    (((float)(raw) * 2.2f) / 1000.0f)

// 3.3V = 0%, 4.2V = 100%
#define RG_BATTERY_CALC_PERCENT(raw) \
    (((((float)(raw) * 2.2f) / 1000.0f) - 3.3f) / (4.2f - 3.3f) * 100.0f)

// SD_MMC 4-bit (confira com seu BoardConfig.h)
#define RG_GPIO_SDMMC_CLK           GPIO_NUM_38
#define RG_GPIO_SDMMC_CMD           GPIO_NUM_40
#define RG_GPIO_SDMMC_D0            GPIO_NUM_39
#define RG_GPIO_SDMMC_D1            GPIO_NUM_41
#define RG_GPIO_SDMMC_D2            GPIO_NUM_48
#define RG_GPIO_SDMMC_D3            GPIO_NUM_47

// Display SPI
#define RG_GPIO_LCD_MISO            GPIO_NUM_13
#define RG_GPIO_LCD_MOSI            GPIO_NUM_11
#define RG_GPIO_LCD_CLK             GPIO_NUM_12
#define RG_GPIO_LCD_CS              GPIO_NUM_10
#define RG_GPIO_LCD_DC              GPIO_NUM_46
#define RG_GPIO_LCD_BCKL            GPIO_NUM_45

// Touch FT6336G (I2C)
#define RG_GPIO_TOUCH_SDA           GPIO_NUM_16
#define RG_GPIO_TOUCH_SCL           GPIO_NUM_15
#define RG_GPIO_TOUCH_RST           GPIO_NUM_18
#define RG_GPIO_TOUCH_IRQ           GPIO_NUM_17

// LED RGB
#define RG_GPIO_LED_RGB             GPIO_NUM_42

#define RG_GPIO_I2C_SDA             GPIO_NUM_16
#define RG_GPIO_I2C_SCL             GPIO_NUM_15