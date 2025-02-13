#include <stdlib.h> // malloc() free()
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "DEV_Config.h"
#include "GUI_Paint.h"
#include "GUI_BMPfile.h"
#include "Debug.h"
#include "sensor.h"
#include "Screen.h"
#include "pico/sleep.h"

static bool awake;

static void alarm_sleep_callback(uint alarm_id) {
    printf("alarm woke us up\n");
    uart_default_tx_wait_blocking();
    awake = true;
    hardware_alarm_set_callback(alarm_id, NULL);
    hardware_alarm_unclaim(alarm_id);
}

void set_led(uint LED_PIN)
{
    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);

    //Blink Once
    gpio_put(LED_PIN, 1);
    sleep_ms(250);
    gpio_put(LED_PIN, 0);
}

void power_init()
{
    gpio_set_dir(24, GPIO_IN);
    adc_init();
    adc_gpio_init(29);
    adc_select_input(3);
}

void stringmanip() {
        float percentage = 0.73;
        int voltageLength = snprintf(NULL, 0, "%.0f%%", percentage * 100);
        char *voltageText = malloc(voltageLength + 1);
        snprintf(voltageText, voltageLength + 1, "%.0f%%", percentage * 100);

        printf("%c\n", voltageText[0]);
        printf("%c\n", voltageText[1]);
        printf("%c\n", voltageText[2]);
        size_t i = 0;
        while (voltageText[i] != '\0') {
            printf("index: %d, character %c;\n", i, voltageText[i]);
            i++;
        }
    
}

int main() {
    // Initialize chosen serial port
    stdio_init_all(); 
    sleep_ms(1000);

    struct reading reading = {0, 0, 0, -100, -100, -100, BAT_MIN, BAT_MAX};
    uint waitTime = 60;
    uint readCounter = 0;
    bool sleeping = false;
    bool useSleep = false;

    printf("Pico Started...\r\n");
    printf("Starting EPD.......\r\n");
    UBYTE *Frame = init_display();
    if(Frame == NULL) {
        printf("Failed to apply for black memory...\r\n");
        return -1;
    }
    display_center(LARGE_FONT, "Inicjalizacja", Frame);

    power_init();
    
    printf("Init sensor\r\n");
    struct sensor sensor = init_sensor(spi0, 2, 3, 0, 1);
    if (!sensor.initialized) {
        Paint_Clear(WHITE);
        display_center(LARGE_FONT, "Brak sensora", Frame);
        sleep_screen();
        return -1;
    }

    printf("Sensor initiated sensor\r\n");
    const unsigned char* background = get_background();
    set_background(Frame, background);

    uint16_t partialRefreshes = 0;
    bool full_refresh = false;

    while(true) {
        read_sensor(&sensor, &reading);
        readCounter++;
        #ifndef BAT_RAW_VALUE
        if (reading.voltage < BAT_MIN) {
            Paint_Clear(WHITE);
            display_center(LARGE_FONT, "Niski poziom baterii", Frame);
            sleep_screen();
            return -1;
        }
        #endif
        if (has_readings_changed(&reading)) {
            readCounter = 0;
            if (sleeping) {
                sleeping = false;
                partialRefreshes = 0;
                #ifdef DEBUG 
                    printf("Wakeup\r\n");
                #endif
                
                wake_up_screen();
                set_background(Frame, background);
            }
            display_values(DATA_FONT, Frame, reading);
            // calculate and show baterry state
            display_voltage(reading.voltage);
            full_refresh = partialRefreshes > MAX_PARTIAL_REFRESH;
            full_refresh ? display(Frame) : display_part(Frame);
            partialRefreshes = full_refresh ? 0 : partialRefreshes + 1;
        }

        if (!sleeping && (useSleep || ((float)readCounter * ((float)waitTime/60.0)) >= 3.0)) {
            sleeping = true;
            #ifdef DEBUG 
                printf("Sleep\r\n");
            #endif
            sleep_screen();
        }
        
        #ifdef DEEP_SLEEP
        uart_default_tx_wait_blocking();
        sleep_run_from_xosc();
        awake = false;
        uart_default_tx_wait_blocking();
        if (sleep_goto_sleep_for((1000 * waitTime), &alarm_sleep_callback)) {
            while (!awake) {
                sleep_ms(100);
            }
        }
        sleep_power_up();
        struct sensor sensor = init_sensor(spi0, 2, 3, 0, 1);
        #endif

        #ifndef DEEP_SLEEP
        sleep_ms(1000 * waitTime);
        #endif

    }
}