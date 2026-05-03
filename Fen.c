#include <stdlib.h>
#include <math.h>
#include "pico/stdlib.h"
#include "pico/sleep.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "DEV_Config.h"
#include "GUI_Paint.h"
#include "GUI_BMPfile.h"
#include "Debug.h"
#include "sensor.h"
#include "Screen.h"
#include "ds3231.h"
#include "bs_pico_at24c.h"

uint non_sleep_screen_loop_update = 250;

//dormant variables
#ifdef RTC
static ds3231_t ds3231;
static bool rtc_initialized = false;
static bool rtc_alarm_initialized = false;
#endif
static struct options settings = {5, 0};

//screen variables
static bool sleeping = false;
static bool use_sleep_screen = false;
static bool full_refresh = false;
static uint16_t partial_refreshes = 0;

//display variables
static UBYTE *Frame;
static const unsigned char* background;

//bme variables
static uint read_counter = 0;
static struct reading reading = {0,0,0,0,0,0,0,0};
static struct sensor* sensor;

#ifdef BUTTONS
uint mode = 0;
uint plus = 0;
uint minus = 0;
uint SCREEN = 0;
uint SUB_SCREEN = 0;
#ifdef RTC
uint OPTION_COUNT = 7;
#endif
#ifndef RTC
uint OPTION_COUNT = 2;
#endif

static uint previous_screen = MAIN_SCREEN_CONST;
static uint previous_subscreen = 0;
static uint screen_change = -1;

void gpio_callback(uint gpio, uint32_t events) {
    if (MODE_BTN == gpio) {
        if (mode == 0) {
            mode = 1;
            if (1 == SCREEN) {
                previous_screen = SUB_SCREEN;
                SUB_SCREEN = (SUB_SCREEN+1) % OPTION_COUNT;
                if (0 == SUB_SCREEN) SCREEN = (SCREEN+1) % 2;
            } else {
                SCREEN = (SCREEN+1) % 2;
                SUB_SCREEN = 0;
                previous_subscreen = 0;
            }
        }
    }
    if (PLUS_BTN == gpio) plus++;
    if (MINUS_BTN == gpio) minus++;
    #if defined(DEBUG) || defined(DEBUG_BUTTONS)
        printf("button callback: %d -> %d %d %d\r\n", gpio, mode, plus, minus);
    #endif
}
#endif

static void alarm_sleep_callback(uint alarm_id) {
    uart_default_tx_wait_blocking();
    hardware_alarm_set_callback(alarm_id, NULL);
    hardware_alarm_unclaim(alarm_id);
}

void set_led(uint LED_PIN) {
    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);

    //Blink Once
    gpio_put(LED_PIN, 1);
    sleep_ms(250);
    gpio_put(LED_PIN, 0);
}

void power_init() {
    gpio_set_dir(24, GPIO_IN);
    adc_init();
    adc_gpio_init(29);
    adc_select_input(3);
}

#ifdef EEPROM
BS_AT24CDev at24_init() {
    #if defined(DEBUG) || defined(DEBUG_EEPROM)
        printf("init eeprom\r\n", gpio);
    #endif
    i2c_init(i2c_default, 100 * 1000);
    gpio_set_function(AT24_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(AT24_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(AT24_SDA_PIN);
    gpio_pull_up(AT24_SCL_PIN);

    BS_AT24CDev at24c = {
        .i2c=i2c_default,
        .i2c_addr=AT24C256_ADDR,
        .page_size=64,
        .pages=512,
        .addr_size=2
    };

    return at24c;
}
#endif

bool prepare_sleep(uint32_t seconds) {
    bool sleep_with_internal = true;
    #ifdef RTC
    //setup rtc int as a wakeup source
    if (rtc_alarm_initialized) {
        ds3231_data_t current_time;
        if (!ds3231_read_current_time(&ds3231, &current_time)) {
            ds3231_alarm_1_t alarm = {.am_pm = false};
            uint8_t minutes_rollover = (uint8_t)ceil(seconds/61);
            if ((current_time.seconds + seconds) >= 60) {
                minutes_rollover++;
            }
            alarm.minutes = (current_time.minutes + minutes_rollover) % 60;
            alarm.seconds = (current_time.seconds + seconds) % 60;
            #if defined(DEBUG) || defined(DEBUG_RTC)
                printf("Set alarm to %02u:%02u\r\n", alarm.minutes, alarm.seconds);
            #endif
            if (!ds3231_set_alarm_1(&ds3231, &alarm, ON_MATCHING_SECOND_AND_MINUTE)) {
                uint8_t status;
                ds3231_read_status(&ds3231, &status);
                #if defined(DEBUG) || defined(DEBUG_RTC)
                    printf("rtc status bits %b\r\n", status);
                #endif
                sleep_with_internal = !((status  & 0b00000001) == 0); //check if alarm status registry has been reset, otherwise the wake up will never be triggered
            }
        }

        #if defined(DEBUG) || defined(DEBUG_RTC)
            if (sleep_with_internal) printf("Sleep with internal rtc\r\n");
            else printf("Sleep with external rtc\r\n");
        #endif
    }
    #else 
        #if defined(DEBUG) || defined(DEBUG_RTC)
            printf("Sleep with internal rtc for %dms\r\n", (1000 * wait_time_options[settings.wait_time]));
        #endif
    #endif
    uart_default_tx_wait_blocking();
    sleep_run_from_xosc();
    uart_default_tx_wait_blocking();

    return sleep_with_internal;
}

#ifdef BUTTONS
void init_buttons() {
    #if defined(DEBUG) || defined(DEBUG_BUTTONS)
        printf("initializing buttons...");
    #endif
    gpio_init(MODE_BTN);
    gpio_set_dir(MODE_BTN, GPIO_IN);
    gpio_init(PLUS_BTN);
    gpio_set_dir(PLUS_BTN, GPIO_IN);
    gpio_init(MINUS_BTN);
    gpio_set_dir(MINUS_BTN, GPIO_IN);
    gpio_set_irq_enabled_with_callback(MODE_BTN, GPIO_IRQ_EDGE_RISE , true, &gpio_callback);
    gpio_set_irq_enabled(PLUS_BTN, GPIO_IRQ_EDGE_RISE , true);
    gpio_set_irq_enabled(MINUS_BTN, GPIO_IRQ_EDGE_RISE , true);
    #if defined(DEBUG) || defined(DEBUG_BUTTONS)
        printf(" done\r\n");
    #endif
}



uint get_new_option_value(uint current_value, int change, uint max_value, uint min_value) {
    int new_value = current_value + change;

    if (new_value > max_value) new_value = min_value;
    else if (new_value < min_value) new_value = max_value;

    return (uint)new_value;
}

bool execute_options_task(struct options* settings, bool force_refresh) {
    if (!force_refresh && previous_subscreen == SUB_SCREEN && plus == 0 && minus == 0) {
        return false;
    }

    if (plus > 0 || minus > 0) {
        int change = plus > 0 ? 1 : -1;
        plus = 0;
        minus = 0;
        if (SUB_SCREEN == OPTION_SLEEP) {
            uint sleep_option_count = (sizeof(wait_time_options)/sizeof(wait_time_options[0]));
            settings->wait_time = get_new_option_value(settings->wait_time, change, sleep_option_count - 1, 0);
        }
        if (SUB_SCREEN == OPTION_TEMP) {
            uint temp_option_count = (sizeof(temp_options)/sizeof(temp_options[0]));
            settings->temp_unit = get_new_option_value(settings->temp_unit, change, temp_option_count - 1, 0);
        }
        #ifdef RTC
        ds3231_data_t current_time;
        ds3231_read_current_time(&ds3231, &current_time);
        #if defined(DEBUG) || defined(DEBUG_OPTIONS) || defined(DEBUG_RTC)
        printf("Updating time %02u/%02u/20%02u %02u:%02u:%02u, \r\n", current_time.date, current_time.month, current_time.year, current_time.hours, current_time.minutes, current_time.seconds);
        #endif
        settings->year = current_time.year;
        settings->month = current_time.month;
        settings->date = current_time.date;
        settings->hour = current_time.hours;
        settings->minute = current_time.minutes;

        if (SUB_SCREEN == OPTION_DATE_DAY) {
            current_time.date = get_new_option_value(current_time.date, change, 31, 1);
            if (current_time.date == settings->date) {
                current_time.date = 1;
            }
            #if defined(DEBUG) || defined(DEBUG_OPTIONS) || defined(DEBUG_RTC)
            printf("day changed from %d to %d\r\n", settings->date, current_time.date);
            #endif
            settings->date = current_time.date;
        }
        if (SUB_SCREEN == OPTION_DATE_MONTH) {
            current_time.month = get_new_option_value(current_time.month, change, 12, 1);
            if (current_time.month == settings->month) {
                current_time.month = 1;
            }
            #if defined(DEBUG) || defined(DEBUG_OPTIONS) || defined(DEBUG_RTC)
            printf("month changed from %d to %d\r\n", settings->month, current_time.month);
            #endif
            settings->month = current_time.month;
        }
        if (SUB_SCREEN == OPTION_DATE_YEAR) {
            current_time.year = get_new_option_value(current_time.year, change, 99, 24);
            if (current_time.year == settings->year) {
                current_time.year = 24;
            }
            #if defined(DEBUG) || defined(DEBUG_OPTIONS) || defined(DEBUG_RTC)
            printf("year changed from %d to %d\r\n", settings->year, current_time.year);
            #endif
            settings->year = current_time.year;
        }
        if (SUB_SCREEN == OPTION_TIME_HOUR) {
            current_time.hours = get_new_option_value(current_time.hours, change, 24, 0);
            settings->hour = current_time.hours;
        }
        if (SUB_SCREEN == OPTION_TIME_MINUTE) {
            current_time.minutes = get_new_option_value(current_time.minutes, change, 59, 0);
            settings->minute = current_time.minutes;
        }
        #if defined(DEBUG) || defined(DEBUG_OPTIONS) || defined(DEBUG_RTC)
        printf("Update time to  %02u/%02u/20%02u %02u:%02u:%02u, \r\n", current_time.date, current_time.month, current_time.year, current_time.hours, current_time.minutes, current_time.seconds);
        #endif
        if (ds3231_configure_time(&ds3231, &current_time)) {
            #if defined(DEBUG) || defined(DEBUG_OPTIONS) || defined(DEBUG_RTC)
            printf("Failure to update time");
            #endif
        }
        #endif
    }

    display_options(OPTION_HEADER_FONT, OPTION_FONT, Frame, settings, SUB_SCREEN, force_refresh);
    full_refresh = partial_refreshes > MAX_PARTIAL_REFRESH;
    full_refresh ? display(Frame) : display_part(Frame);
    partial_refreshes = full_refresh ? 0 : partial_refreshes + 1;

    return true;
}

uint8_t set_current_screen() {
    if (previous_screen != SCREEN) {
        previous_screen = SCREEN;
        screen_change = 0;
        if (sleeping) {
            sleeping = false;
            partial_refreshes = 0;
            wake_up_screen();
        }
        Paint_Clear(WHITE);
        if (SCREEN == MAIN_SCREEN) {
            set_background(Frame, background);
        }
    }
    return SCREEN;
}
#endif

void execute_sensor_task(struct sensor* sensor, struct reading* reading, struct options* settings, bool force_refresh) {
    #if defined(DEBUG) || defined(DEBUG_BME)
        printf("check sensor\r\n");
    #endif
    read_sensor(sensor, reading);
    read_counter++;
    #ifndef BAT_RAW_VALUE
    if (reading->voltage < BAT_MIN) {
        display_error("Niski poziom baterii", Frame);
        return;
    }
    #endif
    if (has_readings_changed(reading) || force_refresh) {
        read_counter = 0;
        if (sleeping) {
            sleeping = false;
            partial_refreshes = 0;
            #ifdef DEBUG 
                printf("Wakeup\r\n");
            #endif
            
            wake_up_screen();
            set_background(Frame, background);
        }
        display_values(DATA_FONT, DATA_UNIT_FONT, LARGE_DATA_FONT, Frame, reading, temp_options[settings->temp_unit]);
        // calculate and show baterry state
        display_voltage(reading->voltage);
        full_refresh = partial_refreshes > MAX_PARTIAL_REFRESH;
        full_refresh ? display(Frame) : display_part(Frame);
        partial_refreshes = full_refresh ? 0 : partial_refreshes + 1;
    }
}

int main() {

    // Initialize chosen serial port
    stdio_init_all(); 
    sleep_ms(5000);
    #if defined(DEBUG) || defined(DEBUG_START)
    printf("Pico Started...\r\n");
    printf("Starting EPD.......\r\n");
    #endif
    Frame = init_display();
    if(Frame == NULL) {
        #if defined(DEBUG) || defined(DEBUG_START)
        printf("Failed to apply for black memory...\r\n");
        #endif
        return -1;
    }
    display_center(LARGE_FONT, "Inicjalizacja", Frame);

    power_init();
    
    #if defined(DEBUG) || defined(DEBUG_START)
    printf("Init sensor\r\n");
    #endif
    sensor = sensor_init(&reading);
    if (!sensor->initialized) {
        display_error("Brak sensora", Frame);
        return -1;
    }
    #ifdef DEBUG 
        printf("Sensor initiated sensor\r\n");
    #endif

    #ifdef RTC
    rtc_initialized = ds3231_rtc_init(i2c1, &ds3231, DS3231_RTC_SDA, DS3231_RTC_SDL);
    if (rtc_initialized) {
        #if defined(DEBUG) || defined(DEBUG_RTC)
            printf("DS3231 initiated ");
            ds3231_data_t test_time;
            ds3231_read_current_time(&ds3231, &test_time);
            printf("time %02u:%02u:%02u, enabling alarm \r\n", test_time.hours, test_time.minutes, test_time.seconds);
        #endif
        rtc_alarm_initialized = true; 
        if (ds3231_rtc_alarm_init(DS3231_RTC_INT, &ds3231)) {
            rtc_alarm_initialized = false;
            #if defined(DEBUG) || defined(DEBUG_RTC) 
                printf("DS3231 alarm unable to initiate\r\n");
            #endif
        }
        ds3231_data_t current_time;
        if (!ds3231_read_current_time(&ds3231, &current_time)) {
            settings.year = current_time.year;
            settings.month = current_time.month;
            settings.date = current_time.date;
            settings.hour = current_time.hours;
            settings.minute = current_time.minutes;
        }
    }
    #endif

    #ifdef EEPROM
    BS_AT24CDev at24c = at24_init();
    #endif

    #ifdef BUTTONS
    init_buttons();
    #endif

    
    #if defined(DEBUG) || defined(DEBUG_DISPLAY)
        printf("set background\r\n");
    #endif
    background = get_background();
    set_background(Frame, background);
    uint screen_idle = 0;
    while(true) {
        #ifdef BUTTONS
        screen_change++;
        uint current_screen = set_current_screen();
        
        switch(current_screen) {
            case MAIN_SCREEN_CONST:
                execute_sensor_task(sensor, &reading, &settings, 0 == screen_change);
            break;
            case OPTIONS_SCREEN_CONST:
                bool has_screen_updated = execute_options_task(&settings, 0 == screen_change);
                screen_idle = has_screen_updated ? 0 : screen_idle + 1;
            break;
        }
        mode = 0;
        previous_subscreen = SUB_SCREEN;

        if (current_screen != MAIN_SCREEN) {
            sleep_ms(non_sleep_screen_loop_update);
            if (screen_idle * non_sleep_screen_loop_update > 30000) {
                SCREEN = MAIN_SCREEN;
            }
            continue;
        }
        #endif
        #ifndef BUTTONS
        execute_sensor_task(sensor, &reading, &settings, false);
        #endif

        // reachable only on main screen
        uint wait_time = wait_time_options[settings.wait_time];
        if (!sleeping && (use_sleep_screen || ((float)read_counter * ((float)wait_time/60.0)) >= 3.0)) {
            sleeping = true;
            sleep_screen();
        }
        
        #ifdef DEEP_SLEEP
        if (prepare_sleep(wait_time)) {
            sleep_goto_sleep_for((1000 * wait_time), &alarm_sleep_callback);
        } else {
            sleep_goto_dormant_until_pin(DS3231_RTC_INT, true, true);
        }
        sleep_power_up();
        sensor = init_sensor(spi0, BME_SCK_GPIO, BME_TX_GPIO, BME_RX_GPIO, BME_CSN_GPIO);
        #endif

        #ifndef DEEP_SLEEP
        sleep_ms(1000 * wait_time);
        #endif
    }
}