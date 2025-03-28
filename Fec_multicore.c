#include <stdlib.h> // malloc() free()
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "pico/sleep.h"
#include "DEV_Config.h"
#include "GUI_Paint.h"
#include "GUI_BMPfile.h"
#include "Debug.h"
#include "sensor.h"
#include "Screen.h"
#include "EPD_3in7.h"
#include "EPD_2in9_V2.h"

#define max(a,b) \
({ __typeof__ (a) _a = (a); \
    __typeof__ (b) _b = (b); \
  _a > _b ? _a : _b; })

const int MAIN = 1;
const int SETTINGS = 2;
const int HISTORY = 3;

const int SETTINGS_TIME = 1;
const int SETTINGS_POWER = 2;
const int SETTINGS_DISPLAY = 3;
const int SETTINGS_HISTORY = 4;

static UBYTE *Frame;
static bool hasWindowChanged = true;
static int currentWindow = MAIN;
static int currentState = 0;
static bool buttonPressed = false;
static bool canGoToSleep = false;
static uint readCounter = 0;
static uint waitTime = 60;
static bool awake = true;
static uint16_t partialRefreshes = 0;
static bool full_refresh = false;

static void alarm_sleep_callback(uint alarm_id) {
    uart_default_tx_wait_blocking();
    awake = true;
    hardware_alarm_set_callback(alarm_id, NULL);
    hardware_alarm_unclaim(alarm_id);
}

static void core1_sleep_callback(uint alarm_id) {
    uart_default_tx_wait_blocking();
    hardware_alarm_set_callback(alarm_id, NULL);
    hardware_alarm_unclaim(alarm_id);
}

void sensorCore() {
    #ifdef DEBUG
    printf("Core 1 sensor start\n");
    #endif

    struct reading reading = {0, 0, 0};
    uint16_t counter = 0;
    // struct sensor sensor = init_sensor(spi0, 2, 3, 0, 1);
    while (true) {
        counter++;
        #ifdef DEEP_SLEEP
        if (!awake) {
            printf("Sleep at cycle: %d\n", counter);
            uart_default_tx_wait_blocking();
            sleep_run_from_xosc();
            uart_default_tx_wait_blocking();
            sleep_goto_dormant_until_edge_high(10);
            sleep_power_up();
            // init_sensor(spi0, 2, 3, 0, 1);
        }
        if (!multicore_fifo_rvalid()) {
            sleep_ms(150);
            continue;
        }
        multicore_fifo_pop_blocking();
        multicore_fifo_drain();
        #endif
        // read_sensor(&sensor, &reading);
        reading.humidity = rand() % 1000;
        reading.pressure = rand() % 100000;
        reading.temperature = rand() % 10000;
        reading.voltage = rand() % 1000;
        printf("Push at cycle: %d\n", counter);
        #ifdef DEBUG
        printf("Push at cycle: %d\n", counter);
        printf("Pushing values to fifo: %d, %d, %d, %d\n", reading.humidity, reading.pressure, reading.temperature, reading.voltage);
        #endif

        multicore_fifo_push_blocking(reading.humidity);
        multicore_fifo_push_blocking(reading.pressure);
        multicore_fifo_push_blocking(reading.temperature);
        multicore_fifo_push_blocking(reading.voltage);
        #ifndef DEEP_SLEEP
        sleep_ms(1000 * waitTime);
        #endif
    }
}

void gpio_callback(uint gpio, uint32_t events) {
    // Put the GPIO event(s) that just happened into event_str
    // so we can print it
    if (buttonPressed) {
        if (events == GPIO_IRQ_EDGE_FALL) {
            buttonPressed = false;
        }
        return;
    }
    if (events == GPIO_IRQ_EDGE_RISE && !buttonPressed) {
        #ifdef DEBUG
        printf("buttonPressed: %d\n", gpio);
        #endif
        buttonPressed = true;
        if (14 == gpio) {
            currentWindow = max(1, (currentWindow + 1) % 4);
            currentState = 0;
            hasWindowChanged = true;
        } else if (15 == gpio) {
            currentState = (currentState+1) % 5;
        }
    }
}

void handleMainTask(struct reading *reading) {
    if (hasWindowChanged) {
        #ifdef DEBUG
        printf("Comming back to main screen, get fresh values \n");
        #endif
        multicore_fifo_drain();
        multicore_fifo_push_blocking(1);
        sleep_ms(300); //wait for other core to do the sensor reading
    }
    if (!multicore_fifo_rvalid()) {
        return;
    }
    printf("Reading sensor data from core1 \n");
    reading->humidity = multicore_fifo_pop_blocking();
    reading->pressure = multicore_fifo_pop_blocking();
    reading->temperature = multicore_fifo_pop_blocking();
    reading->voltage = multicore_fifo_pop_blocking();
    multicore_fifo_drain();
    #ifdef DEBUG
    printf("Poping values from fifo: %d, %d, %d, %d\n", reading->humidity, reading->pressure, reading->temperature, reading->voltage);
    #endif
    canGoToSleep = true;
    readCounter++;
    
    if (has_readings_changed(reading) || hasWindowChanged) {
        readCounter = 0;
        if (hasWindowChanged) {
            const unsigned char* background = get_background();
            set_background(Frame, background);
            hasWindowChanged = false;
        }
        display_values(DATA_FONT, Frame, reading);
        display_voltage(reading->voltage);
        full_refresh = partialRefreshes > MAX_PARTIAL_REFRESH;
        full_refresh ? display(Frame) : display_part(Frame);
        partialRefreshes = full_refresh ? 0 : partialRefreshes + 1;
    }
}

void handleSettingsTask() {
    if (hasWindowChanged) {
        Paint_Clear(WHITE);
        Paint_DrawString_EN(0,0, "Ustawienia", LARGE_FONT, WHITE, BLACK);
        Paint_DrawString_EN(0, 60, "Data/Godzina", OPTION_FONT, WHITE, BLACK);
        Paint_DrawString_EN(0, 120, "Energia", OPTION_FONT, WHITE, BLACK);
        Paint_DrawString_EN(250, 60, "Ekran", OPTION_FONT, WHITE, BLACK);
        Paint_DrawString_EN(250, 120, "Historia", OPTION_FONT, WHITE, BLACK);
        display(Frame);
        hasWindowChanged = false;
    }
    // display(Frame);
}

void handleHistoryTask() {
    
}

void power_init()
{
    gpio_set_dir(24, GPIO_IN);
    adc_init();
    adc_gpio_init(29);
    adc_select_input(3);
}


int main() {
    // Initialize chosen serial port
    stdio_init_all(); 

    #ifdef DEBUG
    sleep_ms(500);
    printf("Pico Started...\r\n");
    printf("Starting EPD.......\r\n");
    #endif
    Frame = init_display();
    if(Frame == NULL) {
        printf("Failed to apply for black memory...\r\n");
        return -1;
    }
    display_center(LARGE_FONT, "Inicjalizacja", Frame);

    power_init();

    // struct sensor sensor = init_sensor(spi0, 2, 3, 0, 1);
    // if (!sensor.initialized) {
    //     Paint_Clear(WHITE);
    //     display_center(LARGE_FONT, "Brak sensora", Frame);
    //     sleep_screen();
    //     return -1;
    // }

    struct reading reading = {0, 0, 0, -100, -100, -100, BAT_MIN, BAT_MAX};
    gpio_set_irq_enabled_with_callback(14, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL , true, &gpio_callback);
    gpio_set_irq_enabled(15, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL , true);
    multicore_launch_core1(sensorCore);
    multicore_fifo_push_blocking(1);

    while(true) {
        #ifdef DEBUG
        printf("current window: %d\n", currentWindow);
        #endif
        switch (currentWindow) {
            case MAIN:
                handleMainTask(&reading);
                break;
            case SETTINGS:
                canGoToSleep = false;
                handleSettingsTask();
                break;
            case HISTORY:
                canGoToSleep = false;
                handleHistoryTask();
                break;
            default:
                break;
        }

        #ifdef DEEP_SLEEP
        if (canGoToSleep) {
            #ifdef DEBUG
            printf("going dormant\r\n");
            #endif
            awake = false;
            sleep_screen();
            uart_default_tx_wait_blocking();
            sleep_run_from_xosc();
            uart_default_tx_wait_blocking();
            sleep_goto_dormant_until_pin(10);
            sleep_power_up();
            multicore_fifo_drain();
            multicore_fifo_push_blocking(1);
            canGoToSleep = false;
        } else {
            sleep_ms(500);
        }
        #endif

        #ifndef DEEP_SLEEP
        if (((float)readCounter * ((float)waitTime/60.0)) >= 3.0) {
            sleep_screen();
        }
        sleep_ms(500);
        #endif
    }
}