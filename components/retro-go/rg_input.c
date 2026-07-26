#include "rg_system.h"
#include "rg_input.h"
#include <esp_log.h>

#ifdef RG_GPIO_TOUCH_CS
#include <stdio.h>
#include <driver/gpio.h>
#include <driver/spi_master.h>

static const char *TAG = "TOUCH_DEBUG";
static spi_device_handle_t touch_spi = NULL;

/* ── 1. Inicialização do Barramento SPI e do Pino IRQ ─────────────── */
void rg_touch_init(void)
{
    ESP_LOGW(TAG, "=== Inicializando Touch XPT2046 ===");
    ESP_LOGW(TAG, "Pinos configurados: SCLK=%d, MOSI=%d, MISO=%d, CS=%d, IRQ=%d",
             RG_GPIO_TOUCH_SCLK, RG_GPIO_TOUCH_MOSI, RG_GPIO_TOUCH_MISO, 
             RG_GPIO_TOUCH_CS, RG_GPIO_TOUCH_IRQ);

    // Configura pino IRQ como Entrada com Pull-up
    gpio_config_t irq_cfg = {
        .pin_bit_mask = (1ULL << RG_GPIO_TOUCH_IRQ),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err_gpio = gpio_config(&irq_cfg);
    ESP_LOGW(TAG, "Configuracao do GPIO IRQ: %s", esp_err_to_name(err_gpio));

    int irq_initial = gpio_get_level(RG_GPIO_TOUCH_IRQ);
    ESP_LOGW(TAG, "Estado inicial do pino IRQ: %d (esperado: 1 quando solto)", irq_initial);

    // Configura o barramento SPI
    spi_bus_config_t buscfg = {
        .sclk_io_num = RG_GPIO_TOUCH_SCLK,
        .mosi_io_num = RG_GPIO_TOUCH_MOSI,
        .miso_io_num = RG_GPIO_TOUCH_MISO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 32,
    };
    esp_err_t err_bus = spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);
    ESP_LOGW(TAG, "Inicializacao do Barramento SPI2: %s", esp_err_to_name(err_bus));

    // Configura o dispositivo XPT2046
    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 2 * 1000 * 1000, // 2 MHz
        .mode = 0,                          // SPI Mode 0
        .spics_io_num = RG_GPIO_TOUCH_CS,
        .queue_size = 1,
    };
    esp_err_t err_dev = spi_bus_add_device(SPI2_HOST, &devcfg, &touch_spi);
    ESP_LOGW(TAG, "Adicao do Dispositivo SPI: %s", esp_err_to_name(err_dev));

    if (err_dev == ESP_OK) {
        ESP_LOGW(TAG, "=== Touch Inicializado com Sucesso! ===");
    } else {
        ESP_LOGE(TAG, "=== FALHA ao Inicializar o Touch! ===");
    }
}

/* ── 2. Leitura dos Valores Brutos e Conversão de Coordenadas ─────── */
static bool read_touch(int *x, int *y)
{
    if (!touch_spi) {
        ESP_LOGE(TAG, "read_touch chamado mas touch_spi e NULL!");
        return false;
    }

    int irq_level = gpio_get_level(RG_GPIO_TOUCH_IRQ);

    // Print periódico para saber se a função está sendo chamada (a cada ~2 segundos)
    static uint32_t last_idle_log = 0;
    uint32_t now = esp_log_timestamp();
    if (irq_level != 0) {
        if (now - last_idle_log > 2000) {
            ESP_LOGD(TAG, "Aguardando toque... IRQ nivel atual = %d", irq_level);
            last_idle_log = now;
        }
        return false; // Nenhum toque detectado (IRQ em HIGH)
    }

    // ── Leitura do Eixo X ──
    uint8_t tx_data_x[3] = {0xD0, 0x00, 0x00};
    uint8_t rx_data_x[3] = {0};
    spi_transaction_t t_x = {
        .length = 24,
        .tx_buffer = tx_data_x,
        .rx_buffer = rx_data_x
    };
    spi_device_polling_transmit(touch_spi, &t_x);
    int raw_x = ((rx_data_x[1] << 8) | rx_data_x[2]) >> 3;

    // ── Leitura do Eixo Y ──
    uint8_t tx_data_y[3] = {0x90, 0x00, 0x00};
    uint8_t rx_data_y[3] = {0};
    spi_transaction_t t_y = {
        .length = 24,
        .tx_buffer = tx_data_y,
        .rx_buffer = rx_data_y
    };
    spi_device_polling_transmit(touch_spi, &t_y);
    int raw_y = ((rx_data_y[1] << 8) | rx_data_y[2]) >> 3;

    // ── Filtro de Ruído ──
    if (raw_x < 200 || raw_x > 3900 || raw_y < 200 || raw_y > 3900) {
        ESP_LOGW(TAG, "REJEITADO pelo filtro! Raw X (%d) ou Raw Y (%d) fora do limite [200-3900]", 
                 raw_x, raw_y);
        return false;
    }

    // ── Mapeamento ADC para Pixel (320x240) ──
    int calc_x = (raw_x - 264) * 240 / (3532 - 264);
    int calc_y = (raw_y - 275) * 320 / (3620 - 275);

    // ── Clamping ──
    if (calc_x < 0) {
        calc_x = 0;
    } else if (calc_x >= 240) {
        calc_x = 239;
    }

    if (calc_y < 0) {
        calc_y = 0;
    } else if (calc_y >= 320) {
        calc_y = 319;
    }

    *x = calc_x;
    *y = calc_y;

    return true;
}

// Função auxiliar para verificar se o toque está dentro do retângulo (X, Y, Largura, Altura)
static inline bool point_in_rect(int tx, int ty, int x, int y, int w, int h)
{
    return (tx >= x && tx < (x + w) && ty >= y && ty < (y + h));
}

/* ── Mapeamento do Touch com Precisão Exata nos Quadrados ───────── */
uint32_t rg_touch_read_buttons(void)
{
    uint32_t state = 0;
    int tx, ty;

    if (read_touch(&tx, &ty)) {
        
        // 1. TOPO DA TELA: SELECT, MENU, START
        if (point_in_rect(tx, ty, 10, 2, 60, 20)) {
            state |= RG_KEY_SELECT;
        } 
        else if (point_in_rect(tx, ty, 90, 2, 60, 20)) {
            state |= RG_KEY_MENU;
        } 
        else if (point_in_rect(tx, ty, 170, 2, 60, 20)) {
            state |= RG_KEY_START;
        }

        // 2. D-PAD VIRTUAL (Esquerda)
        else if (point_in_rect(tx, ty, 45, 200, 30, 25)) {
            state |= RG_KEY_UP;
        } 
        else if (point_in_rect(tx, ty, 45, 255, 30, 25)) {
            state |= RG_KEY_DOWN;
        } 
        else if (point_in_rect(tx, ty, 15, 225, 30, 25)) {
            state |= RG_KEY_LEFT;
        } 
        else if (point_in_rect(tx, ty, 75, 225, 30, 25)) {
            state |= RG_KEY_RIGHT;
        }

        // 3. BOTÕES A e B (Direita)
        else if (point_in_rect(tx, ty, 125, 235, 45, 45)) {
            state |= RG_KEY_B;
        } 
        else if (point_in_rect(tx, ty, 180, 210, 45, 45)) {
            state |= RG_KEY_A;
        }
    }

    return state;
}
#endif

#include <stdlib.h>
#include <string.h>
#include <math.h>

// #define USE_ADC_DRIVER_NG

#ifdef ESP_PLATFORM
#include <driver/gpio.h>
#ifdef USE_ADC_DRIVER_NG
#include <esp_adc/adc_oneshot.h>
#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
static adc_oneshot_unit_handle_t adc_handles[4];
static adc_cali_handle_t adc_cali_handles[4];
#else
#include <driver/adc.h>
#include <esp_adc_cal.h>
static esp_adc_cal_characteristics_t adc_chars;
#endif
// This is a lazy way to silence deprecation notices on esp-idf 5.2+ stating
// that ADC_ATTEN_DB_12 should be used instead (which is the same value)
#define ADC_ATTEN_DB_11 3 /* ADC_ATTEN_DB_12 */
#else
#include <SDL2/SDL.h>
#endif

#ifdef RG_GAMEPAD_ADC_MAP
static rg_keymap_adc_t keymap_adc[] = RG_GAMEPAD_ADC_MAP;
#endif
#ifdef RG_GAMEPAD_GPIO_MAP
static rg_keymap_gpio_t keymap_gpio[] = RG_GAMEPAD_GPIO_MAP;
#endif
#ifdef RG_GAMEPAD_I2C_MAP
static rg_keymap_i2c_t keymap_i2c[] = RG_GAMEPAD_I2C_MAP;
#endif
#ifdef RG_GAMEPAD_KBD_MAP
static rg_keymap_kbd_t keymap_kbd[] = RG_GAMEPAD_KBD_MAP;
#endif
#ifdef RG_GAMEPAD_SERIAL_MAP
static rg_keymap_serial_t keymap_serial[] = RG_GAMEPAD_SERIAL_MAP;
#endif
#ifdef RG_GAMEPAD_VIRT_MAP
static rg_keymap_virt_t keymap_virt[] = RG_GAMEPAD_VIRT_MAP;
#endif
static bool input_task_running = false;
static uint32_t gamepad_state = -1; // _Atomic
static uint32_t gamepad_mapped = 0;
static rg_battery_t battery_state = {0};

#define UPDATE_GLOBAL_MAP(keymap)                 \
    for (size_t i = 0; i < RG_COUNT(keymap); ++i) \
        gamepad_mapped |= keymap[i].key;          \

#ifdef ESP_PLATFORM
static inline bool _adc_setup_channel(adc_unit_t unit, adc_channel_t channel, adc_atten_t atten, bool calibrate)
{
    RG_ASSERT(unit == ADC_UNIT_1 || unit == ADC_UNIT_2, "Invalid ADC unit");
    esp_err_t err = ESP_FAIL;
#ifdef USE_ADC_DRIVER_NG
    if (!adc_handles[unit])
    {
        adc_oneshot_unit_init_cfg_t config = {.unit_id = unit, .clk_src = 0, .ulp_mode = ADC_ULP_MODE_DISABLE};
        err = adc_oneshot_new_unit(&config, &adc_handles[unit]);
    }
    const adc_oneshot_chan_cfg_t config = {.atten = atten, .bitwidth = ADC_BITWIDTH_DEFAULT};
    err = adc_oneshot_config_channel(adc_handles[unit], channel, &config);
#else
    if (RG_BATTERY_ADC_UNIT == ADC_UNIT_1)
    {
        adc1_config_width(ADC_WIDTH_MAX - 1);
        err = adc1_config_channel_atten(channel, atten);
    }
    else if (RG_BATTERY_ADC_UNIT == ADC_UNIT_2)
    {
        err = adc2_config_channel_atten(channel, atten);
    }
#endif
    if (err != ESP_OK)
    {
        RG_LOGE("Failed to configure ADC_UNIT_%d channel:%d atten:%d error:0x%02X",
                (int)unit, (int)channel, (int)atten, (int)err);
        return false;
    }

    if (calibrate)
    {
#ifdef USE_ADC_DRIVER_NG
    #if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
        const adc_cali_curve_fitting_config_t config = {
            .unit_id = unit,
            .atten = atten,
            .bitwidth = ADC_BITWIDTH_DEFAULT,
        };
        err = adc_cali_create_scheme_curve_fitting(&config, &adc_cali_handles[unit]);
    #elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
        const adc_cali_line_fitting_config_t config = {
            .unit_id = unit,
            .atten = atten,
            .bitwidth = ADC_BITWIDTH_DEFAULT,
            #if CONFIG_IDF_TARGET_ESP32
            .default_vref = 1100,
            #endif
        };
        err = adc_cali_create_scheme_line_fitting(&config, &adc_cali_handles[unit]);
    #else
        err = ESP_ERR_NOT_SUPPORTED;
    #endif
#else
        err = esp_adc_cal_characterize(unit, atten, ADC_WIDTH_MAX - 1, 1100, &adc_chars);
#endif
        if (err != ESP_OK)
        {
            RG_LOGW("Failed to calibrate ADC_UNIT_%d atten:%d error:0x%02X",
                    (int)unit, (int)atten, (int)err);
        }
    }
    return true;
}

static inline int _adc_get_raw(adc_unit_t unit, adc_channel_t channel)
{
    RG_ASSERT(unit == ADC_UNIT_1 || unit == ADC_UNIT_2, "Invalid ADC unit");
    int adc_raw_value = -1;
#ifdef USE_ADC_DRIVER_NG
    if (adc_oneshot_read(adc_handles[unit], channel, &adc_raw_value) != ESP_OK)
        RG_LOGE("ADC reading failed, this can happen while wifi is active.");
#else
    if (unit == ADC_UNIT_1)
        adc_raw_value = adc1_get_raw(channel);
    else if (adc2_get_raw(channel, ADC_WIDTH_MAX - 1, &adc_raw_value) != ESP_OK)
        RG_LOGE("ADC2 reading failed, this can happen while wifi is active.");
#endif
    return adc_raw_value;
}

static inline int _adc_get_voltage(adc_unit_t unit, adc_channel_t channel)
{
    int raw_value = _adc_get_raw(unit, channel);
    if (raw_value < 0)
        return -1;
#ifdef USE_ADC_DRIVER_NG
    int voltage;
    if (adc_cali_raw_to_voltage(adc_cali_handles[unit], raw_value, &voltage) != ESP_OK)
        return -1;
    return voltage;
#else
    return esp_adc_cal_raw_to_voltage(raw_value, &adc_chars);
#endif
}
#endif

bool rg_input_read_battery_raw(rg_battery_t *out)
{
    uint32_t raw_value = 0;
    bool present = true;
    bool charging = false;

#if RG_BATTERY_DRIVER == 1 /* ADC */
    for (int i = 0; i < 4; ++i)
    {
        int value = _adc_get_voltage(RG_BATTERY_ADC_UNIT, RG_BATTERY_ADC_CHANNEL);
        if (value < 0)
            return false;
        raw_value += value;
    }
    raw_value /= 4;
#elif RG_BATTERY_DRIVER == 2 /* I2C */
    uint8_t data[5];
    if (!rg_i2c_read(0x20, -1, &data, 5))
        return false;
    raw_value = data[4];
    charging = data[4] == 255;
#else
    return false;
#endif

    if (!out)
        return true;

    *out = (rg_battery_t){
        .level = RG_MAX(0.f, RG_MIN(100.f, RG_BATTERY_CALC_PERCENT(raw_value))),
        .volts = RG_BATTERY_CALC_VOLTAGE(raw_value),
        .present = present,
        .charging = charging,
    };
    return true;
}

#if defined(CARDPUTER_V11)

static const gpio_num_t row_pins[3] = {
    GPIO_NUM_8,
    GPIO_NUM_9,
    GPIO_NUM_11,
};

static const gpio_num_t col_pins[7] = {
    GPIO_NUM_13,
    GPIO_NUM_15,
    GPIO_NUM_3,
    GPIO_NUM_4,
    GPIO_NUM_5,
    GPIO_NUM_6,
    GPIO_NUM_7,
};

typedef struct {
    uint8_t even;
    uint8_t odd;
} xmap_t;

static const xmap_t X_map[7] = {
    {0,1},
    {2,3},
    {4,5},
    {6,7},
    {8,9},
    {10,11},
    {12,13},
};

static bool input_is_initialized = false;

void rg_input_init_cardputer(void)
{
    gpio_config_t out = {
        .pin_bit_mask = 0,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    for (int i = 0; i < 3; i++)
        out.pin_bit_mask |= (1ULL << row_pins[i]);

    gpio_config(&out);

    for (int i = 0; i < 3; i++)
        gpio_set_level(row_pins[i], 0);

    gpio_config_t in = {
        .pin_bit_mask = 0,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    for (int i = 0; i < 7; i++)
        in.pin_bit_mask |= (1ULL << col_pins[i]);

    gpio_config(&in);

    input_is_initialized = true;
}

uint32_t rg_input_read(void)
{
    if (!input_is_initialized)
        rg_input_init_cardputer();

    uint32_t keys = 0;

    for (int i = 0; i < 8; i++)
    {
        gpio_set_level(row_pins[0], (i >> 0) & 1);
        gpio_set_level(row_pins[1], (i >> 1) & 1);
        gpio_set_level(row_pins[2], (i >> 2) & 1);

        esp_rom_delay_us(5);

        for (int j = 0; j < 7; j++)
        {
            if (gpio_get_level(col_pins[j]))
                continue;

            int y_scan = (i > 3) ? (i - 4) : i;
            int row = 3 - y_scan;

            int col = (i > 3)
                    ? X_map[j].even
                    : X_map[j].odd;

            // -------- Retro-Go --------

            // Tab (Menu)
            if (row == 1 && col == 0)
                keys |= RG_KEY_MENU;

            // W
            if (row == 1 && col == 2)
                keys |= RG_KEY_UP;

            // A
            if (row == 2 && col == 2)
                keys |= RG_KEY_LEFT;

            // S
            if (row == 2 && col == 3)
                keys |= RG_KEY_DOWN;

            // D
            if (row == 2 && col == 4)
                keys |= RG_KEY_RIGHT;

            // J
            if (row == 2 && col == 8)
                keys |= RG_KEY_B;

            // K
            if (row == 2 && col == 9)
                keys |= RG_KEY_A;

            // Enter
            if (row == 2 && col == 13)
                keys |= RG_KEY_START;

            // Esc (Fn)
            if (row == 2 && col == 0)
                keys |= RG_KEY_SELECT;

#ifdef RG_LOG_INPUT
            RG_LOGD(TAG, "row=%d col=%d", row, col);
#endif
        }
    }

    return keys;
}
#endif

bool rg_input_read_gamepad_raw(uint32_t *out)
{
    uint32_t state = 0;

#if defined(RG_GPIO_TOUCH_CS)
    state = rg_touch_read_buttons();
#endif

#if defined(CARDPUTER_V11)
    state = rg_input_read();
#endif

#if defined(RG_GAMEPAD_ADC_MAP)
    static int old_adc_values[RG_COUNT(keymap_adc)];
    for (size_t i = 0; i < RG_COUNT(keymap_adc); ++i)
    {
        const rg_keymap_adc_t *mapping = &keymap_adc[i];
        int value = _adc_get_raw(mapping->unit, mapping->channel);
        if (value >= mapping->min && value <= mapping->max)
        {
            if (abs(old_adc_values[i] - value) < RG_GAMEPAD_ADC_FILTER_WINDOW)
                state |= mapping->key;
            // else
            //     RG_LOGD("Rejected input: %d", old_adc_values[i] - value);
            old_adc_values[i] = value;
        }
    }
#endif

#if defined(RG_GAMEPAD_GPIO_MAP)
    for (size_t i = 0; i < RG_COUNT(keymap_gpio); ++i)
    {
        const rg_keymap_gpio_t *mapping = &keymap_gpio[i];
        if (gpio_get_level(mapping->num) == mapping->level)
            state |= mapping->key;
    }
#endif

#if defined(RG_GAMEPAD_I2C_MAP)
    uint32_t buttons = 0;
#if defined(RG_I2C_GPIO_DRIVER)
    int data0 = rg_i2c_gpio_read_port(0), data1 = rg_i2c_gpio_read_port(1);
    if (data0 > -1) // && data1 > -1)
    {
        buttons = (data1 << 8) | (data0);
#elif defined(RG_TARGET_T_DECK_PLUS)
    uint8_t data[5];
    if (rg_i2c_read(T_DECK_KBD_ADDRESS, -1, &data, 5))
    {
        buttons = ((data[0] << 25) | (data[1] << 18) | (data[2] << 11) | ((data[3] & 0xF8) << 4) | (data[4]));
#else
    uint8_t data[5];
    if (rg_i2c_read(RG_I2C_GPIO_ADDR, -1, &data, 5))
    {
        buttons = (data[2] << 8) | (data[1]);
#endif
        for (size_t i = 0; i < RG_COUNT(keymap_i2c); ++i)
        {
            const rg_keymap_i2c_t *mapping = &keymap_i2c[i];
            if (((buttons >> mapping->num) & 1) == mapping->level)
                state |= mapping->key;
        }
    }
#endif

#if defined(RG_GAMEPAD_KBD_MAP)
#ifdef RG_TARGET_SDL2
    int numkeys = 0;
    const uint8_t *keys = SDL_GetKeyboardState(&numkeys);
    for (size_t i = 0; i < RG_COUNT(keymap_kbd); ++i)
    {
        const rg_keymap_kbd_t *mapping = &keymap_kbd[i];
        if (mapping->src < 0 || mapping->src >= numkeys)
            continue;
        if (keys[mapping->src])
            state |= mapping->key;
    }
#else
#warning "not implemented"
#endif
#endif

#if defined(RG_GAMEPAD_SERIAL_MAP)
    gpio_set_level(RG_GPIO_GAMEPAD_LATCH, 0);
    rg_usleep(5);
    gpio_set_level(RG_GPIO_GAMEPAD_LATCH, 1);
    rg_usleep(1);
    uint32_t buttons = 0;
    for (int i = 0; i < 16; i++)
    {
        buttons |= gpio_get_level(RG_GPIO_GAMEPAD_DATA) << (15 - i);
        gpio_set_level(RG_GPIO_GAMEPAD_CLOCK, 0);
        rg_usleep(1);
        gpio_set_level(RG_GPIO_GAMEPAD_CLOCK, 1);
        rg_usleep(1);
    }
    for (size_t i = 0; i < RG_COUNT(keymap_serial); ++i)
    {
        const rg_keymap_serial_t *mapping = &keymap_serial[i];
        if (((buttons >> mapping->num) & 1) == mapping->level)
            state |= mapping->key;
    }
#endif

#if defined(RG_GAMEPAD_VIRT_MAP)
    for (size_t i = 0; i < RG_COUNT(keymap_virt); ++i)
    {
        if (state == keymap_virt[i].src)
            state = keymap_virt[i].key;
    }
#endif

    if (out)
        *out = state;
    return true;
}

static void input_task(void *arg)
{
    uint8_t debounce[RG_KEY_COUNT];
    uint32_t local_gamepad_state = 0;
    uint32_t state;
    int64_t next_battery_update = 0;

    // Start the task with debounce history full to allow a button held during boot to be detected
    memset(debounce, 0xFF, sizeof(debounce));
    input_task_running = true;

    while (input_task_running)
    {
        if (rg_input_read_gamepad_raw(&state))
        {
            for (int i = 0; i < RG_KEY_COUNT; ++i)
            {
                uint32_t val = ((debounce[i] << 1) | ((state >> i) & 1));
                debounce[i] = val & 0xFF;

                if ((val & ((1 << RG_GAMEPAD_DEBOUNCE_PRESS) - 1)) == ((1 << RG_GAMEPAD_DEBOUNCE_PRESS) - 1))
                {
                    local_gamepad_state |= (1 << i); // Pressed
                }
                else if ((val & ((1 << RG_GAMEPAD_DEBOUNCE_RELEASE) - 1)) == 0)
                {
                    local_gamepad_state &= ~(1 << i); // Released
                }
            }
            gamepad_state = local_gamepad_state;
        }

        if (rg_system_timer() >= next_battery_update)
        {
            rg_battery_t temp = {0};
            if (rg_input_read_battery_raw(&temp))
            {
                if (fabsf(battery_state.level - temp.level) < RG_BATTERY_UPDATE_THRESHOLD)
                    temp.level = battery_state.level;
                if (fabsf(battery_state.volts - temp.volts) < RG_BATTERY_UPDATE_THRESHOLD_VOLT)
                    temp.volts = battery_state.volts;
            }
            battery_state = temp;
            next_battery_update = rg_system_timer() + 2 * 1000000; // update every 2 seconds
        }

        rg_task_delay(10);
    }

    input_task_running = false;
    gamepad_state = -1;
}

void rg_input_init(void)
{

#if defined(RG_GPIO_TOUCH_CS)
    rg_touch_init();
#endif

#if defined(CARDPUTER_V11)
    rg_input_init_cardputer();
#endif

    RG_ASSERT(!input_task_running, "Input already initialized!");

#if defined(RG_GAMEPAD_ADC_MAP)
    RG_LOGI("Initializing ADC gamepad driver...");
    for (size_t i = 0; i < RG_COUNT(keymap_adc); ++i)
    {
        const rg_keymap_adc_t *mapping = &keymap_adc[i];
        _adc_setup_channel(mapping->unit, mapping->channel, mapping->atten, false);
    }
    UPDATE_GLOBAL_MAP(keymap_adc);
#endif

#if defined(RG_GAMEPAD_GPIO_MAP)
    RG_LOGI("Initializing GPIO gamepad driver...");
    for (size_t i = 0; i < RG_COUNT(keymap_gpio); ++i)
    {
        const rg_keymap_gpio_t *mapping = &keymap_gpio[i];
        gpio_set_direction(mapping->num, GPIO_MODE_INPUT);
        if (mapping->pullup && mapping->pulldown)
            gpio_set_pull_mode(mapping->num, GPIO_PULLUP_PULLDOWN);
        else if (mapping->pullup || mapping->pulldown)
            gpio_set_pull_mode(mapping->num, mapping->pullup ? GPIO_PULLUP_ONLY : GPIO_PULLDOWN_ONLY);
        else
            gpio_set_pull_mode(mapping->num, GPIO_FLOATING);
    }
    UPDATE_GLOBAL_MAP(keymap_gpio);
#endif

#if defined(RG_GAMEPAD_I2C_MAP)
    RG_LOGI("Initializing I2C gamepad driver...");
    rg_i2c_init();
#if defined(RG_I2C_GPIO_DRIVER)
    for (size_t i = 0; i < RG_COUNT(keymap_i2c); ++i)
    {
        const rg_keymap_i2c_t *mapping = &keymap_i2c[i];
        if (mapping->pullup)
            rg_i2c_gpio_set_direction(mapping->num, RG_GPIO_INPUT_PULLUP);
        else
            rg_i2c_gpio_set_direction(mapping->num, RG_GPIO_INPUT);
    }
#elif defined(RG_TARGET_T_DECK_PLUS)
    rg_i2c_write_byte(T_DECK_KBD_ADDRESS, -1, T_DECK_KBD_MODE_RAW_CMD);
#endif
    UPDATE_GLOBAL_MAP(keymap_i2c);
#endif

#if defined(RG_GAMEPAD_KBD_MAP)
    RG_LOGI("Initializing KBD gamepad driver...");
    UPDATE_GLOBAL_MAP(keymap_kbd);
#endif

#if defined(RG_GAMEPAD_SERIAL_MAP)
    RG_LOGI("Initializing SERIAL gamepad driver...");
    gpio_set_direction(RG_GPIO_GAMEPAD_CLOCK, GPIO_MODE_OUTPUT);
    gpio_set_direction(RG_GPIO_GAMEPAD_LATCH, GPIO_MODE_OUTPUT);
    gpio_set_direction(RG_GPIO_GAMEPAD_DATA, GPIO_MODE_INPUT);
    gpio_set_level(RG_GPIO_GAMEPAD_LATCH, 0);
    gpio_set_level(RG_GPIO_GAMEPAD_CLOCK, 1);
    UPDATE_GLOBAL_MAP(keymap_serial);
#endif


#if RG_BATTERY_DRIVER == 1 /* ADC */
    RG_LOGI("Initializing ADC battery driver...");
    _adc_setup_channel(RG_BATTERY_ADC_UNIT, RG_BATTERY_ADC_CHANNEL, ADC_ATTEN_DB_11, true);
#endif

    // The first read returns bogus data in some drivers, waste it.
    rg_input_read_gamepad_raw(NULL);

    // Start background polling
    rg_task_create("rg_input", &input_task, NULL, 3 * 1024, 1, RG_TASK_PRIORITY_6, 1);
    while (gamepad_state == -1)
        rg_task_yield();
    RG_LOGI("Input ready. state=" PRINTF_BINARY_16 "\n", PRINTF_BINVAL_16(gamepad_state));
}

void rg_input_deinit(void)
{
    input_task_running = false;
    // while (gamepad_state != -1)
    //     rg_task_yield();
    RG_LOGI("Input terminated.\n");
}

bool rg_input_key_is_present(rg_key_t mask)
{
    return (gamepad_mapped & mask) == mask;
}

uint32_t rg_input_read_gamepad(void)
{
#ifdef RG_TARGET_SDL2
    SDL_PumpEvents();
#endif
    return gamepad_state;
}

bool rg_input_key_is_pressed(rg_key_t mask)
{
    return (bool)(rg_input_read_gamepad() & mask);
}

bool rg_input_wait_for_key(rg_key_t mask, bool pressed, int timeout_ms)
{
    int64_t expiration = timeout_ms < 0 ? INT64_MAX : (rg_system_timer() + timeout_ms * 1000);
    while (rg_input_key_is_pressed(mask) != pressed)
    {
        if (rg_system_timer() > expiration)
            return false;
        rg_task_delay(10);
    }
    return true;
}

rg_battery_t rg_input_read_battery(void)
{
    return battery_state;
}

const char *rg_input_get_key_name(rg_key_t key)
{
    switch (key)
    {
    case RG_KEY_UP: return "Up";
    case RG_KEY_RIGHT: return "Right";
    case RG_KEY_DOWN: return "Down";
    case RG_KEY_LEFT: return "Left";
    case RG_KEY_SELECT: return "Select";
    case RG_KEY_START: return "Start";
    case RG_KEY_MENU: return "Menu";
    case RG_KEY_OPTION: return "Option";
    case RG_KEY_A: return "A";
    case RG_KEY_B: return "B";
    case RG_KEY_X: return "X";
    case RG_KEY_Y: return "Y";
    case RG_KEY_L: return "Left Shoulder";
    case RG_KEY_R: return "Right Shoulder";
    case RG_KEY_NONE: return "None";
    default: return "Unknown";
    }
}
