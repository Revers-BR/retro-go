/*
 * ESP32 Emu Turbo — Retro-Go Target Configuration
 *
 * Hardware: ESP32-S3 N16R8, ST7796S 4.0" 320x480 8-bit i80 parallel,
 *           12 buttons (GPIO direct), I2S audio -> PAM8403,
 *           SD card via SPI, IP5306 battery management.
 *
 * GPIO source of truth: software/main/board_config.h
 */

// Target definition
#define RG_TARGET_NAME             "T-HMI"

#define T_HMI_BOARD_ON             GPIO_NUM_14
#define T_HMI_BOARD_POWER          GPIO_NUM_10

// Storage — SD card via SPI
#define RG_STORAGE_ROOT             "/sd"
#define RG_STORAGE_SDMMC_HOST       SDMMC_HOST_SLOT_1
#define RG_STORAGE_SDMMC_SPEED      SDMMC_FREQ_HIGHSPEED

// Audio — External I2S DAC -> PAM8403 amplifier
#define RG_AUDIO_USE_INT_DAC        0   // No internal DAC on ESP32-S3
#define RG_AUDIO_USE_EXT_DAC        0   // External I2S DAC enabled

// Video — ST7796S 320x480, 8-bit 8080 parallel (custom driver)
#define RG_SCREEN_DRIVER            2   // 2 = ST7789S i80 parallel
#define RG_SCREEN_WIDTH             240
#define RG_SCREEN_HEIGHT            320
#define RG_SCREEN_ROTATE            1   // Portrait orientation
#define RG_SCREEN_BACKLIGHT         1

// // Battery — IP5306 via I2C (custom driver, not ADC-based)
// #define RG_BATTERY_DRIVER           0   // Disabled for now (IP5306 needs custom I2C driver)

#define RG_BATTERY_DRIVER          1                // 1 = ADC
#define RG_BATTERY_ADC_UNIT        ADC_UNIT_1
#define RG_BATTERY_ADC_CHANNEL     ADC_CHANNEL_4    // GPIO 5 no ESP32-S3

// Converte milivolts do pino para Tensão Real da bateria (Volts)
#define RG_BATTERY_CALC_VOLTAGE(raw) \
    (((float)(raw) * 2.0f) / 1000.0f)

// Converte milivolts do pino para Porcentagem (3.2V = 0%, 4.2V = 100%)
#define RG_BATTERY_CALC_PERCENT(raw) \
    (((((float)(raw) * 2.0f) / 1000.0f) - 3.2f) / (4.2f - 3.2f) * 100.0f)

// // I2C Bus (IP5306 power management)
// #define RG_GPIO_I2C_SDA             GPIO_NUM_NC
// #define RG_GPIO_I2C_SCL             GPIO_NUM_NC

// SD Card SPI pins
#define RG_GPIO_SDMMC_D0            GPIO_NUM_13
#define RG_GPIO_SDMMC_CMD           GPIO_NUM_11
#define RG_GPIO_SDMMC_CLK           GPIO_NUM_12
// // #define RG_GPIO_SDSPI_CS            GPIO_NUM_NC

// // External I2S DAC pins (-> PAM8403 amplifier -> speaker)
// #define RG_GPIO_SND_I2S_BCK         GPIO_NUM_NC
// #define RG_GPIO_SND_I2S_WS          GPIO_NUM_NC
// #define RG_GPIO_SND_I2S_DATA        GPIO_NUM_NC

// Display i80 parallel bus pins (used by st7798_i80.h driver)
#define RG_GPIO_LCD_D0              GPIO_NUM_48
#define RG_GPIO_LCD_D1              GPIO_NUM_47
#define RG_GPIO_LCD_D2              GPIO_NUM_39
#define RG_GPIO_LCD_D3              GPIO_NUM_40
#define RG_GPIO_LCD_D4              GPIO_NUM_41
#define RG_GPIO_LCD_D5              GPIO_NUM_42
#define RG_GPIO_LCD_D6              GPIO_NUM_45
#define RG_GPIO_LCD_D7              GPIO_NUM_46
#define RG_GPIO_LCD_CS              GPIO_NUM_6
#define RG_GPIO_LCD_RST             -1
#define RG_GPIO_LCD_DC              GPIO_NUM_7
#define RG_GPIO_LCD_WR              GPIO_NUM_8
// #define RG_GPIO_LCD_RD              GPIO_NUM_NC
#define RG_GPIO_LCD_BCKL            GPIO_NUM_38
#define RG_LCD_I80_CLK_HZ           (10 * 1000 * 1000)  // 20 MHz write clock

#define RG_GPIO_TOUCH_CS            2
#define RG_GPIO_TOUCH_SCLK          1
#define RG_GPIO_TOUCH_MISO          4
#define RG_GPIO_TOUCH_MOSI          3
#define RG_GPIO_TOUCH_IRQ           9

#define RG_CUSTOM_PLATFORM_INIT()                           \
    gpio_set_direction(T_HMI_BOARD_ON, GPIO_MODE_OUTPUT);   \
    gpio_set_level(T_HMI_BOARD_ON, 1);                          \
    rg_task_delay(10);                                      \
    gpio_set_direction(T_HMI_BOARD_POWER, GPIO_MODE_OUTPUT);\
    gpio_set_level(T_HMI_BOARD_POWER, 1);                          \
    rg_task_delay(50);