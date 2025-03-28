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

//dormant variables
#ifdef RTC
static ds3231_t ds3231;
static bool rtc_initialized = false;
static bool rtc_alarm_initialized = false;
#endif
static uint waitTime = 60;

//screen variable
static bool sleeping = false;
static bool use_sleep_screen = false;
static uint16_t partialRefreshes = 0;
static bool full_refresh = false;
static UBYTE *Frame;
static const unsigned char* background;

//bme variables
static uint readCounter = 0;
static struct reading reading = {0,0,0,0,0,0,0,0};
static struct sensor* sensor;

#ifdef BUTTONS
uint mode = 0;
uint plus = 0;
uint minus = 0;
uint wakeByAlarm = 0;
void gpio_callback(uint gpio, uint32_t events) {
    if (MODE_BTN == gpio) mode++;
    if (PLUS_BTN == gpio) plus++;
    if (MINUS_BTN == gpio) minus++;
    if (10 == gpio) wakeByAlarm++;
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

struct sensor* sensor_init(struct reading* reading) {
    struct sensor* sensor = init_sensor(spi0, BME_SCK_GPIO, BME_TX_GPIO, BME_RX_GPIO, BME_CSN_GPIO);
    reading->humidity = 0;
    reading->pressure = 0;
    reading->temperature = 0;
    reading->prevHumidity = -100;
    reading->prevPressure = -100;
    reading->prevTemperature = -100;
    reading->voltage = BAT_MIN;
    reading->prevVoltage = BAT_MAX;
    return sensor;
}
#ifdef RTC
int ds3231_rtc_alarm_init(uint8_t int_pin) {
    if (ds3231_enable_alarm_interrupt(&ds3231, true)) {
        #ifdef DEBUG 
            printf("Unable to set alarm interrupt\r\n");
        #endif
        return 1;
    }
    rtc_alarm_initialized = true;
    #ifdef DEBUG 
            printf("set alarm pin\r\n");
        #endif
    gpio_init(int_pin);
    gpio_set_dir(int_pin, GPIO_IN);
    gpio_pull_up(int_pin);
    return 0;
}
#endif

#ifdef EEPROM
BS_AT24CDev at24_init() {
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

int prepare_sleep(uint32_t seconds) {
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
            #ifdef DEBUG 
                printf("Set alarm to %02u:%02u\r\n", alarm.minutes, alarm.seconds);
            #endif
            if (!ds3231_set_alarm_1(&ds3231, &alarm, ON_MATCHING_SECOND_AND_MINUTE)) {
                uint8_t status;
                ds3231_read_status(&ds3231, &status);
                sleep_with_internal = !((status  & 0b00000001) == 0); //check if alarm status registry has been reset, otherwise the wake up will never be triggered
            }
        }

        #ifdef DEBUG 
            if (sleep_with_internal) printf("Sleep with internal rtc\r\n");
            else printf("Sleep with external rtc\r\n");
        #endif
    }
    #endif
    uart_default_tx_wait_blocking();
    sleep_run_from_xosc();
    uart_default_tx_wait_blocking();

    return (int)sleep_with_internal;
}

#ifdef BUTTONS
void ini_buttons() {
    gpio_init(MODE_BTN);
    gpio_set_dir(MODE_BTN, GPIO_IN);
    gpio_init(PLUS_BTN);
    gpio_set_dir(PLUS_BTN, GPIO_IN);
    gpio_init(MINUS_BTN);
    gpio_set_dir(MINUS_BTN, GPIO_IN);
    gpio_set_irq_enabled_with_callback(MODE_BTN, GPIO_IRQ_EDGE_RISE , true, &gpio_callback);
    gpio_set_irq_enabled(PLUS_BTN, GPIO_IRQ_EDGE_RISE , true);
    gpio_set_irq_enabled(MINUS_BTN, GPIO_IRQ_EDGE_RISE , true);
}
#endif

void execute_sensor_task(struct sensor* sensor, struct reading* reading) {
    read_sensor(sensor, reading);
    readCounter++;
    #ifndef BAT_RAW_VALUE
    if (reading->voltage < BAT_MIN) {
        display_error("Niski poziom baterii", Frame);
        return;
    }
    #endif
    if (has_readings_changed(reading)) {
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
        display_values(DATA_FONT, LARGE_DATA_FONT, Frame, reading);
        // calculate and show baterry state
        display_voltage(reading->voltage);
        full_refresh = partialRefreshes > MAX_PARTIAL_REFRESH;
        full_refresh ? display(Frame) : display_part(Frame);
        partialRefreshes = full_refresh ? 0 : partialRefreshes + 1;
    }
}

int main() {
    // Initialize chosen serial port
    stdio_init_all(); 
    sleep_ms(1000);
    printf("Pico Started...\r\n");
    printf("Starting EPD.......\r\n");
    Frame = init_display();
    if(Frame == NULL) {
        printf("Failed to apply for black memory...\r\n");
        return -1;
    }
    display_center(LARGE_FONT, "Inicjalizacja", Frame);

    power_init();
    
    printf("Init sensor\r\n");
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
        #ifdef DEBUG 
            printf("DS3231 initiated ");
            ds3231_data_t test_time;
            ds3231_read_current_time(&ds3231, &test_time);
            printf("time %02u:%02u:%02u, enabling alarm \r\n", test_time.hours, test_time.minutes, test_time.seconds);
        #endif
        if (ds3231_rtc_alarm_init(DS3231_RTC_INT)) {
            #ifdef DEBUG 
                printf("DS3231 alarm unable to initiate\r\n");
            #endif
        }
    }
    #endif

    #ifdef EEPROM
    #ifdef DEBUG 
        printf("Init eeprom\r\n");
    #endif
    BS_AT24CDev at24c = at24_init();
    #endif

    #ifdef DEBUG 
        printf("Init buttons\r\n");
    #endif

    #ifdef BUTTONS
    init_buttons();
    #endif

    
    #ifdef DEBUG 
        printf("set background\r\n");
    #endif
    background = get_background();
    set_background(Frame, background);
    while(true) {
        execute_sensor_task(sensor, &reading);

        if (!sleeping && (use_sleep_screen || ((float)readCounter * ((float)waitTime/60.0)) >= 3.0)) {
            sleeping = true;
            sleep_screen();
        }
        
        #ifdef DEEP_SLEEP
        if (prepare_sleep(waitTime)) {
            sleep_goto_sleep_for((1000 * waitTime), &alarm_sleep_callback);
        } else {
            sleep_goto_dormant_until_pin(DS3231_RTC_INT, true, true);
        }
        sleep_power_up();
        sensor = init_sensor(spi0, BME_SCK_GPIO, BME_TX_GPIO, BME_RX_GPIO, BME_CSN_GPIO);
        #endif

        #ifndef DEEP_SLEEP
        sleep_ms(1000 * waitTime);
        #endif

    }
}