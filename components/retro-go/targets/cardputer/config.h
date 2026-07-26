// Target definition
#define RG_TARGET_NAME              "CARDPUTER"

#define CARDPUTER_V11               1

// Storage (Cartão SD via SPI)
#define RG_STORAGE_ROOT             "/sd"
#define RG_STORAGE_SDSPI_HOST       SPI3_HOST
#define RG_STORAGE_SDSPI_SPEED      SDMMC_FREQ_DEFAULT


// Audio (Amplificador I2S Interno NS4168)
#define RG_AUDIO_USE_INT_DAC        0   // Desativado (não usa DAC analógico)
#define RG_AUDIO_USE_EXT_DAC        1   // Ativado (usa I2S digital)

// Video (ST7789 240x135 IPS)
#define RG_SCREEN_DRIVER            3   // ST7789 / ILI9341
#define RG_SCREEN_HOST              SPI2_HOST
#define RG_SCREEN_SPEED             SPI_MASTER_FREQ_40M
#define RG_SCREEN_BACKLIGHT         1
#define RG_SCREEN_WIDTH             240
#define RG_SCREEN_HEIGHT            135
#define RG_SCREEN_ROTATION          1   // Ajuste entre 0 e 7 caso a tela fique invertida
// #define RG_SCREEN_RGB_BGR           1   // Corrige as cores trocadas no ST7789
// #define RG_SCREEN_PIXEL_FORMAT      0   // 0 = RGB565 Big-Endian

// Deslocamento de janela para telas ST7789 de 240x135
// #define RG_SCREEN_VISIBLE_AREA      {40, 53, 0, 0}

// SPI Display Pins (CardPuter)
#define RG_GPIO_LCD_MISO            -1
#define RG_GPIO_LCD_MOSI            GPIO_NUM_35
#define RG_GPIO_LCD_CLK             GPIO_NUM_36
#define RG_GPIO_LCD_CS              GPIO_NUM_37
#define RG_GPIO_LCD_DC              GPIO_NUM_34
#define RG_GPIO_LCD_BCKL            GPIO_NUM_38
#define RG_GPIO_LCD_RST             GPIO_NUM_33

// SPI SD Card Pins (CardPuter)
#define RG_GPIO_SDSPI_MISO          GPIO_NUM_39
#define RG_GPIO_SDSPI_MOSI          GPIO_NUM_14
#define RG_GPIO_SDSPI_CLK           GPIO_NUM_40
#define RG_GPIO_SDSPI_CS            GPIO_NUM_12

// External I2S DAC / Speaker Pins (NS4168 no CardPuter)
#define RG_GPIO_SND_I2S_BCK         GPIO_NUM_41
#define RG_GPIO_SND_I2S_WS          GPIO_NUM_43
#define RG_GPIO_SND_I2S_DATA        GPIO_NUM_42

/****************************************************************************
 * Battery (Divisor de Tensão do CardPuter v1.1)                           *
 ****************************************************************************/
#define RG_BATTERY_DRIVER           1
#define RG_BATTERY_ADC_UNIT         ADC_UNIT_1
#define RG_BATTERY_ADC_CHANNEL      ADC_CHANNEL_9   // GPIO 10 no ESP32-S3
#define RG_BATTERY_ADC_ATTEN        ADC_ATTEN_DB_11 // Obrigatório no ESP32-S3 para ler até 3.1V

// O Retro-Go passa a leitura em milivolts (mV) do pino no parâmetro 'raw'.
// Como o divisor do CardPuter é 1:1, a tensão real é (raw * 2.0).

// Cálculo da tensão real em Volts (ex: 1850mV * 2 / 1000 = 3.7V)
#define RG_BATTERY_CALC_VOLTAGE(raw) ((float)(raw) * 0.002f)

// Cálculo da porcentagem (Escala LiPo: 3.3V = 0% a 4.2V = 100%) com proteção para não negativar
#define RG_BATTERY_CALC_PERCENT(raw) ({ \
    float mv_real = (float)(raw) * 2.0f; \
    float pct = (mv_real - 3300.0f) / (4200.0f - 3300.0f) * 100.0f; \
    pct < 0.0f ? 0.0f : (pct > 100.0f ? 100.0f : pct); \
})

// Updater
#define RG_UPDATER_ENABLE           0
#define RG_UPDATER_APPLICATION      RG_APP_FACTORY
#define RG_UPDATER_DOWNLOAD_LOCATION RG_STORAGE_ROOT "/retro-go/firmware"