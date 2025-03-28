#include <stdlib.h> // malloc() free()
#include <math.h>
#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/adc.h"
#include "pico/binary_info.h"
#include "hardware/i2c.h"
#include "DEV_Config.h"
#include "GUI_Paint.h"
#include "GUI_BMPfile.h"
#include "Debug.h"
#include "sensor.h"
#include "Screen.h"
#include "pico/sleep.h"
#include "ds3231.h"

//AT24CX components

#include "bs_pico_at24c.h"

static bool rtc_alarm_initialized = false;
static ds3231_t ds3231;
uint gpio1 = 0;
uint gpio2 = 0;
uint gpio3 = 0;
uint wakeByAlarm = 0;
bool is_dormant = false;
static UBYTE *Frame;

bool reserved_addr(uint8_t addr) {
    return (addr & 0x78) == 0 || (addr & 0x78) == 0x78;
}

void gpio_callback(uint gpio, uint32_t events) {
    if (15 == gpio) gpio1++;
    if (14 == gpio && !is_dormant) gpio2++;
    if (10 == gpio) wakeByAlarm++;
}

void power_init() {
    gpio_set_dir(24, GPIO_IN);
    adc_init();
    adc_gpio_init(29);
    adc_select_input(3);
}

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

#define AT24C256_ADDR 0x50
#define TEST_BUFFER_SIZE 200

void init_i2c(i2c_inst_t *i2c){
  i2c_init(i2c, 100 * 1000);
  gpio_set_function(4, GPIO_FUNC_I2C);
  gpio_set_function(5, GPIO_FUNC_I2C);
  gpio_pull_up(4);
  gpio_pull_up(5);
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


int prepare_sleep(uint32_t seconds) {
    bool sleep_with_internal = true;
    //setup rtc int as a wakeup source
    if (rtc_alarm_initialized) {
        printf("get current time\r\n");
        ds3231_data_t current_time;
        if (ds3231_read_current_time(&ds3231, &current_time)) {
            #ifdef DEBUG 
                printf("Unable to read current time\r\n");
            #endif
            ds3231_alarm_1_t alarm = {.am_pm = false};
            uint8_t minutes_rollover = (uint8_t)ceil(seconds/61);
            if ((current_time.seconds + seconds) >= 60) {
                minutes_rollover++;
            }
            alarm.minutes = (current_time.minutes + minutes_rollover) % 60;
            alarm.seconds = (current_time.seconds + seconds) % 60;
            printf("Set alarm to %02u:%02u\r\n", alarm.minutes, alarm.seconds);
            if (!ds3231_set_alarm_1(&ds3231, &alarm, ON_MATCHING_SECOND_AND_MINUTE)) {
                uint8_t status;
                ds3231_read_status(&ds3231, &status);
                sleep_with_internal = !((status  & 0b00000001) == 0); //check if alarm status registry has been reset, otherwise the wake up will never be triggered
            }
        }
    }
    uart_default_tx_wait_blocking();
    sleep_run_from_xosc();
    uart_default_tx_wait_blocking();

    return (int)sleep_with_internal;
}

int main() {
    // Initialize chosen serial port
    stdio_init_all(); 
    sleep_ms(1000);
    printf("Pico Started...\r\n");
    i2c_inst_t *i2c = i2c_default;
    init_i2c(i2c);

    uint8_t sda_pin = 6;
    uint8_t scl_pin = 7;
    if (ds3231_init(&ds3231, i2c1, DS3231_DEVICE_ADRESS, AT24C32_EEPROM_ADRESS_0)) {
        return false;
    }
    gpio_init(sda_pin);
    gpio_init(scl_pin);
    gpio_set_function(sda_pin, GPIO_FUNC_I2C);
    gpio_set_function(scl_pin, GPIO_FUNC_I2C);
    gpio_pull_up(sda_pin);
    gpio_pull_up(scl_pin);
    i2c_init(ds3231.i2c, 400 * 1000) > 0;
    if (ds3231_rtc_alarm_init(DS3231_RTC_INT)) {
        #ifdef DEBUG 
            printf("DS3231 alarm unable to initiate\r\n");
        #endif
    }

    Frame = init_display();
    if(Frame == NULL) {
        printf("Failed to apply for black memory...\r\n");
        return -1;
    }
    display_center(LARGE_FONT, "Inicjalizacja", Frame);
    #ifdef DEBUG 
    printf("set background\r\n");
    #endif
    set_background(Frame, get_background());
  
    BS_AT24CDev at24c = {
      .i2c=i2c,
      .i2c_addr=AT24C256_ADDR,
      .page_size=64,
      .pages=512,
      .addr_size=2
    };

    static struct reading reading = {0,0,0,0,0,0,0,0};
    static struct sensor* sensor;
    printf("Init sensor\r\n");
    sensor = sensor_init(&reading);
    if (!sensor->initialized) {
        printf("Brak sensora\r\n");
    }
    #ifdef DEBUG 
        printf("Sensor initiated sensor\r\n");
    #endif
    gpio_set_dir(24, GPIO_IN);
    adc_init();
    adc_gpio_init(29);
    adc_select_input(3);
    read_sensor(sensor, &reading);
    printf("bme sensor data %d %d %d\n", reading.temperature/100, reading.humidity/100, reading.pressure/1024);
    display_values(DATA_FONT, Frame, &reading);
    display(Frame);
    uint8_t buff[TEST_BUFFER_SIZE];
    memset(buff, 0x00, sizeof(buff));
  
    /* Write/Read a data at index 0 of page 0 */
    bs_pico_at24c_clear_page(&at24c, 0); /* Clear all of the bytes to 0x00 on the page */
    int nSent = bs_pico_at24c_write_at(&at24c, 0, "Hello", 5);
    int nRead = bs_pico_at24c_read_at(&at24c, 0, buff, 5);
    printf("%s (Sent %d bytes, Read %d bytes)\n", buff, nSent, nRead);

    ds3231_data_t current_time;
    ds3231_read_current_time(&ds3231, &current_time);
    printf("%02u:%02u:%02u  %02u/%02u/20%02u\n", current_time.hours, current_time.minutes, current_time.seconds, current_time.date, current_time.month, current_time.year);
  
    /* Write/Read a data by page */
    memset(buff, 0x00, sizeof(buff));
    bs_pico_at24c_write_page(&at24c, 1, "Page 1");
    bs_pico_at24c_read_page(&at24c, 1, buff);
    printf("Text of page 1: %s\n", buff);
  
    memset(buff, 0x00, sizeof(buff));
    bs_pico_at24c_write_page(&at24c, 2, "Page 2");
    bs_pico_at24c_read_page(&at24c, 2, buff);
    printf("Text of page 2: %s\n", buff);
  
    /* Write/Read a long text over the page size, It will split the text by page size. */
    memset(buff, 0x00, sizeof(buff));
    bs_pico_at24c_clear_page(&at24c, 3); /* Clear all of the bytes to 0x00 on the page */
    bs_pico_at24c_clear_page(&at24c, 4); /* Clear all of the bytes to 0x00 on the page */;
    char* long_text = "Write a long text over the page size, It will split the text by page size. Dolor set amet dimerit totales domos amores kates";
    snprintf(buff, strlen(long_text), long_text);
    size_t len = strlen(buff);
    nSent = bs_pico_at24c_write_long_to_page(&at24c, 3, buff, len);
    printf("%s(%d bytes sent)\n", buff, nSent);
    sleep_ms(3000);
    memset(buff, 0x00, sizeof(buff));
    bs_pico_at24c_read_page(&at24c, 3, buff);
    printf(buff);
    sleep_ms(3000);
    memset(buff, 0x00, sizeof(buff));
    bs_pico_at24c_read_page(&at24c, 4, buff);
    printf("%s\n", buff);
    printf("%s\n", buff);
    printf("Done.\n");
    sleep_ms(3000);

    while(true) {
        printf("prepare to sleep\n");
        
        if (prepare_sleep(15)) {
            #ifdef DEBUG 
                printf("Sleep with internal rtc\r\n");
                sleep_ms(15*1000);
            #endif
        } else {
            sleep_goto_dormant_until_pin(DS3231_RTC_INT, true, true);
            sleep_power_up();
            sensor = init_sensor(spi0, BME_SCK_GPIO, BME_TX_GPIO, BME_RX_GPIO, BME_CSN_GPIO);
        }

        read_sensor(sensor, &reading);
        printf("bme sensor data %d %d %d\n", reading.temperature/100, reading.humidity/100, reading.pressure/1024);
        display_values(DATA_FONT, Frame, &reading);
        display(Frame);
    }
    
    return 0;
    
}