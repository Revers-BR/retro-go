#define LCD_ACCESS_MODE   0 // 0=Windowed transactions, 1=Direct full framebuffer
#define LCD_BUFFER_LENGTH (RG_SCREEN_WIDTH * 4) // In pixels

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <driver/spi_master.h>
#include <driver/gpio.h>
#include <driver/ledc.h>
#include <string.h>

static spi_device_handle_t spi_dev;
static QueueHandle_t spi_transactions;
static QueueHandle_t spi_buffers;

#define SPI_TRANSACTION_COUNT (10)
#define SPI_BUFFER_COUNT      (5)
#define SPI_BUFFER_LENGTH     (LCD_BUFFER_LENGTH * 2)

#define ILI9341_CMD(cmd, data...)                     \
    {                                                 \
        const uint8_t c = cmd, x[] = {data};          \
        spi_queue_transaction(&c, 1, 0);              \
        if (sizeof(x))                                \
            spi_queue_transaction(&x, sizeof(x), 1);  \
    }

static inline uint16_t *spi_take_buffer(void)
{
    uint16_t *buffer;
    if (xQueueReceive(spi_buffers, &buffer, pdMS_TO_TICKS(2500)) != pdTRUE)
        RG_PANIC("display");
    return buffer;
}

static inline void spi_give_buffer(uint16_t *buffer)
{
    xQueueSend(spi_buffers, &buffer, portMAX_DELAY);
}

static inline void spi_queue_transaction(const void *data, size_t length, uint32_t type)
{
    if (!data || !length)
        return;

    spi_transaction_t *t;
    xQueueReceive(spi_transactions, &t, portMAX_DELAY);

    *t = (spi_transaction_t){
        .tx_buffer = NULL,
        .length = length * 8, // In bits
        .user = (void *)type,
        .flags = 0,
    };

    if (type & 2)
    {
        t->tx_buffer = data;
    }
    else if (length < 5)
    {
        memcpy(t->tx_data, data, length);
        t->flags = SPI_TRANS_USE_TXDATA;
    }
    else
    {
        t->tx_buffer = memcpy(spi_take_buffer(), data, length);
        t->user = (void *)(type | 2);
    }

    if (spi_device_queue_trans(spi_dev, t, pdMS_TO_TICKS(2500)) != ESP_OK)
    {
        RG_PANIC("display");
    }
}

IRAM_ATTR
static void spi_pre_transfer_cb(spi_transaction_t *t)
{
    gpio_set_level(RG_GPIO_LCD_DC, (int)t->user & 1);
}

IRAM_ATTR
static void spi_task(void *arg)
{
    spi_transaction_t *t;

    while (spi_device_get_trans_result(spi_dev, &t, portMAX_DELAY) == ESP_OK)
    {
        if ((int)t->user & 2)
            spi_give_buffer((uint16_t *)t->tx_buffer);
        xQueueSend(spi_transactions, &t, portMAX_DELAY);
    }
}

static void spi_init(void)
{
    spi_transactions = xQueueCreate(SPI_TRANSACTION_COUNT, sizeof(spi_transaction_t *));
    spi_buffers = xQueueCreate(SPI_BUFFER_COUNT, sizeof(uint16_t *));

    while (uxQueueSpacesAvailable(spi_transactions))
    {
        void *trans = malloc(sizeof(spi_transaction_t));
        xQueueSend(spi_transactions, &trans, portMAX_DELAY);
    }

    while (uxQueueSpacesAvailable(spi_buffers))
    {
        void *buffer = rg_alloc(SPI_BUFFER_LENGTH, MEM_DMA);
        xQueueSend(spi_buffers, &buffer, portMAX_DELAY);
    }

    const spi_bus_config_t buscfg = {
        .miso_io_num = RG_GPIO_LCD_MISO,
        .mosi_io_num = RG_GPIO_LCD_MOSI,
        .sclk_io_num = RG_GPIO_LCD_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 240,
    };

    const spi_device_interface_config_t devcfg = {
        .clock_speed_hz = RG_SCREEN_SPEED,   // 40Mhz ou 80Mhz
        .mode = 0,                           // SPI Mode 0
        .spics_io_num = RG_GPIO_LCD_CS,      
        .queue_size = SPI_TRANSACTION_COUNT, 
        .pre_cb = &spi_pre_transfer_cb,      
        .flags = SPI_DEVICE_NO_DUMMY,        
    };

    esp_err_t ret;

    ret = spi_bus_initialize(RG_SCREEN_HOST, &buscfg, SPI_DMA_CH_AUTO);
    RG_ASSERT(ret == ESP_OK || ret == ESP_ERR_INVALID_STATE, "spi_bus_initialize failed.");

    ret = spi_bus_add_device(RG_SCREEN_HOST, &devcfg, &spi_dev);
    RG_ASSERT(ret == ESP_OK, "spi_bus_add_device failed.");

    // Stack de 4KB para evitar estouro na task do SPI
    rg_task_create("rg_spi", &spi_task, NULL, 4 * 1024, 1, RG_TASK_PRIORITY_7, 1);
}

static void spi_deinit(void)
{
    if (spi_bus_remove_device(spi_dev) == ESP_OK)
        spi_bus_free(RG_SCREEN_HOST);
    else
        RG_LOGE("Failed to properly terminate SPI driver!");
}

static void lcd_set_backlight(float percent)
{
#if defined(RG_GPIO_LCD_BCKL)
    gpio_set_direction(RG_GPIO_LCD_BCKL, GPIO_MODE_OUTPUT);
    gpio_set_level(RG_GPIO_LCD_BCKL, percent > 0 ? 1 : 0);
#endif
    RG_LOGI("Backlight: %s\n", percent > 0 ? "LIGADO" : "DESLIGADO");
}

static void lcd_set_window(int left, int top, int width, int height)
{
    // Offsets de hardware para posicionar a área 240x135 dentro da controladora ST7789
    int offset_x = 40;
    int offset_y = 53;

    int x0 = left + offset_x;
    int x1 = left + width - 1 + offset_x;
    int y0 = top + offset_y;
    int y1 = top + height - 1 + offset_y;

    ILI9341_CMD(0x2A, x0 >> 8, x0 & 0xff, x1 >> 8, x1 & 0xff); // Horiz / Column Set
    ILI9341_CMD(0x2B, y0 >> 8, y0 & 0xff, y1 >> 8, y1 & 0xff); // Vert / Row Set
    ILI9341_CMD(0x2C);                                       // Memory write
}

static inline uint16_t *lcd_get_buffer(size_t length)
{
    return spi_take_buffer();
}

static inline void lcd_send_buffer(uint16_t *buffer, size_t length)
{
    if (length > 0)
        spi_queue_transaction(buffer, length * sizeof(*buffer), 3);
    else
        spi_give_buffer(buffer);
}

static void lcd_sync(void)
{
    // Unused for SPI LCD
}

static void lcd_init(void)
{
#ifdef RG_GPIO_LCD_BCKL
    ledc_timer_config(&(ledc_timer_config_t){
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_13_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 5000,
    });
    ledc_channel_config(&(ledc_channel_config_t){
        .gpio_num = RG_GPIO_LCD_BCKL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
    #ifdef RG_GPIO_LCD_BCKL_INVERT
        .flags.output_invert = 1,
    #endif
    });
    ledc_fade_func_install(0);
#endif

    spi_init();

    gpio_set_direction(RG_GPIO_LCD_DC, GPIO_MODE_OUTPUT);
    gpio_set_level(RG_GPIO_LCD_DC, 1);

#if defined(RG_GPIO_LCD_RST)
    gpio_set_direction(RG_GPIO_LCD_RST, GPIO_MODE_OUTPUT);
    gpio_set_level(RG_GPIO_LCD_RST, 0);
    rg_usleep(100 * 1000);
    gpio_set_level(RG_GPIO_LCD_RST, 1);
    rg_usleep(120 * 1000);
#endif

    // 1. Software Reset
    ILI9341_CMD(0x01);
    rg_usleep(120 * 1000);

    // 2. Exit Sleep (Obrigatório para ligar a tela)
    ILI9341_CMD(0x11);
    rg_usleep(120 * 1000);

    // 3. Pixel Format: RGB565 (16-bit)
    ILI9341_CMD(0x3A, 0x55);

    // 4. Memory Data Access Control (Orientação Landscape + BGR/RGB)
    // 0x60 equivale a swap_xy=true, mirror_x=true, mirror_y=false (o mesmo do esp_lcd)
    ILI9341_CMD(0x36, 0x68);

    // 5. Inversão de Cor (Obrigatório para a tela IPS do CardPuter)
    ILI9341_CMD(0x21);
    rg_usleep(10 * 1000);

    // 6. Ativar Exibição (Display ON)
    ILI9341_CMD(0x29);
    rg_usleep(20 * 1000);

    // Limpa a tela com cor preta inicial
    rg_display_clear(C_BLACK);

    // Liga o backlight em 100%
    lcd_set_backlight(100.0f);
}

static void lcd_deinit(void)
{
#ifdef RG_SCREEN_DEINIT
    RG_SCREEN_DEINIT();
#endif
    spi_deinit();
}

const rg_display_driver_t rg_display_driver_ili9341 = {
    .name = "ili9341",
};