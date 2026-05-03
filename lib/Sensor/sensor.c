/**
 * Copyright (c) 2020 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/binary_info.h"
#include "hardware/spi.h"
#include "hardware/adc.h"
#include "Debug.h"
#include "DEV_Config.h"

/* Example code to talk to a bme280 humidity/temperature/pressure sensor.

   NOTE: Ensure the device is capable of being driven at 3.3v NOT 5v. The Pico
   GPIO (and therefore SPI) cannot be used at 5v.

   You will need to use a level shifter on the SPI lines if you want to run the
   board at 5v.

   Connections on Raspberry Pi Pico board and a generic bme280 board, other
   boards may vary.

   GPIO 16/4 (pin 21/6) MISO/spi0_rx-> SDO/SDO on bme280 board
   GPIO 17/7 (pin 22/10) Chip select -> CSB/!CS on bme280 board
   GPIO 18/6 (pin 24/9) SCK/spi0_sclk -> SCL/SCK on bme280 board
   GPIO 19/5 (pin 25/7) MOSI/spi0_tx -> SDA/SDI on bme280 board
   3.3v (pin 36) -> VCC on bme280 board
   GND (pin 38)  -> GND on bme280 board

   Note: SPI devices can have a number of different naming schemes for pins. See
   the Wikipedia page at https://en.wikipedia.org/wiki/Serial_Peripheral_Interface
   for variations.

   This code uses a bunch of register definitions, and some compensation code derived
   from the Bosch datasheet which can be found here.
   https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme280-ds002.pdf
*/
#include "sensor.h"

#define READ_BIT 0x80

/* The following compensation functions are required to convert from the raw ADC
data from the chip to something usable. Each chip has a different set of
compensation parameters stored on the chip at point of manufacture, which are
read from the chip at startup and used in these routines.
*/
int32_t compensate_temp(struct sensor *sensor, int32_t adc_T) {
    int32_t var1, var2, T;
    var1 = ((((adc_T >> 3) - ((int32_t) sensor->dig_T1 << 1))) * ((int32_t) sensor->dig_T2)) >> 11;
    var2 = (((((adc_T >> 4) - ((int32_t) sensor->dig_T1)) * ((adc_T >> 4) - ((int32_t) sensor->dig_T1))) >> 12) * ((int32_t) sensor->dig_T3))
            >> 14;

    sensor->t_fine = var1 + var2;
    T = (sensor->t_fine * 5 + 128) >> 8;
    return T;
}

uint32_t compensate_pressure(struct sensor *sensor, int32_t adc_P) {
    int32_t var1, var2;
    uint32_t p;
    var1 = (((int32_t) sensor->t_fine) >> 1) - (int32_t) 64000;
    var2 = (((var1 >> 2) * (var1 >> 2)) >> 11) * ((int32_t) sensor->dig_P6);
    var2 = var2 + ((var1 * ((int32_t) sensor->dig_P5)) << 1);
    var2 = (var2 >> 2) + (((int32_t) sensor->dig_P4) << 16);
    var1 = (((sensor->dig_P3 * (((var1 >> 2) * (var1 >> 2)) >> 13)) >> 3) + ((((int32_t) sensor->dig_P2) * var1) >> 1)) >> 18;
    var1 = ((((32768 + var1)) * ((int32_t) sensor->dig_P1)) >> 15);
    if (var1 == 0)
        return 0;

    p = (((uint32_t) (((int32_t) 1048576) - adc_P) - (var2 >> 12))) * 3125;
    if (p < 0x80000000)
        p = (p << 1) / ((uint32_t) var1);
    else
        p = (p / (uint32_t) var1) * 2;

    var1 = (((int32_t) sensor->dig_P9) * ((int32_t) (((p >> 3) * (p >> 3)) >> 13))) >> 12;
    var2 = (((int32_t) (p >> 2)) * ((int32_t) sensor->dig_P8)) >> 13;
    p = (uint32_t) ((int32_t) p + ((var1 + var2 + sensor->dig_P7) >> 4));

    return p;
}

uint32_t compensate_humidity(struct sensor *sensor, int32_t adc_H) {
    int32_t v_x1_u32r;
    v_x1_u32r = (sensor->t_fine - ((int32_t) 76800));
    v_x1_u32r = (((((adc_H << 14) - (((int32_t) sensor->dig_H4) << 20) - (((int32_t) sensor->dig_H5) * v_x1_u32r)) +
                   ((int32_t) 16384)) >> 15) * (((((((v_x1_u32r * ((int32_t) sensor->dig_H6)) >> 10) * (((v_x1_u32r *
                                                                                                  ((int32_t) sensor->dig_H3))
            >> 11) + ((int32_t) 32768))) >> 10) + ((int32_t) 2097152)) *
                                                 ((int32_t) sensor->dig_H2) + 8192) >> 14));
    v_x1_u32r = (v_x1_u32r - (((((v_x1_u32r >> 15) * (v_x1_u32r >> 15)) >> 7) * ((int32_t) sensor->dig_H1)) >> 4));
    v_x1_u32r = (v_x1_u32r < 0 ? 0 : v_x1_u32r);
    v_x1_u32r = (v_x1_u32r > 419430400 ? 419430400 : v_x1_u32r);

    return (uint32_t) (v_x1_u32r >> 12);
}

static inline void cs_select(struct sensor *sensor) {
    asm volatile("nop \n nop \n nop");
    gpio_put(sensor->CSN_PIN, 0);  // Active low
    asm volatile("nop \n nop \n nop");
}

static inline void cs_deselect(struct sensor *sensor) {
    asm volatile("nop \n nop \n nop");
    gpio_put(sensor->CSN_PIN, 1);
    asm volatile("nop \n nop \n nop");
}

static void write_register(struct sensor *sensor, uint8_t reg, uint8_t data) {
    uint8_t buf[2];
    buf[0] = reg & 0x7f;  // remove read bit as this is a write
    buf[1] = data;
    cs_select(sensor);
    spi_write_blocking(sensor->SPI_PORT, buf, 2);
    cs_deselect(sensor);
    sleep_ms(10);
}

static void read_registers(struct sensor *sensor, uint8_t reg, uint8_t *buf, uint16_t len) {
    // For this particular device, we send the device the register we want to read
    // first, then subsequently read from the device. The register is auto incrementing
    // so we don't need to keep sending the register we want, just the first.
    reg |= READ_BIT;
    cs_select(sensor);
    spi_write_blocking(sensor->SPI_PORT, &reg, 1);
    sleep_ms(10);
    spi_read_blocking(sensor->SPI_PORT, 0, buf, len);
    cs_deselect(sensor);
    sleep_ms(10);
}

/* This function reads the manufacturing assigned compensation parameters from the device */
void read_compensation_parameters(struct sensor *sensor) {
    uint8_t buffer[26];

    read_registers(sensor, 0x88, buffer, 25);

    sensor->dig_T1 = buffer[0] | (buffer[1] << 8);
    sensor->dig_T2 = buffer[2] | (buffer[3] << 8);
    sensor->dig_T3 = buffer[4] | (buffer[5] << 8);

    sensor->dig_P1 = buffer[6] | (buffer[7] << 8);
    sensor->dig_P2 = buffer[8] | (buffer[9] << 8);
    sensor->dig_P3 = buffer[10] | (buffer[11] << 8);
    sensor->dig_P4 = buffer[12] | (buffer[13] << 8);
    sensor->dig_P5 = buffer[14] | (buffer[15] << 8);
    sensor->dig_P6 = buffer[16] | (buffer[17] << 8);
    sensor->dig_P7 = buffer[18] | (buffer[19] << 8);
    sensor->dig_P8 = buffer[20] | (buffer[21] << 8);
    sensor->dig_P9 = buffer[22] | (buffer[23] << 8);

    sensor->dig_H1 = buffer[25]; // 0xA1

    read_registers(sensor, 0xE1, buffer, 8);

    sensor->dig_H2 = buffer[0] | (buffer[1] << 8); // 0xE1 | 0xE2
    sensor->dig_H3 = (int8_t) buffer[2]; // 0xE3
    sensor->dig_H4 = buffer[3] << 4 | (buffer[4] & 0xf); // 0xE4 | 0xE5[3:0]
    sensor->dig_H5 = (buffer[4] >> 4) | (buffer[5] << 4); // 0xE5[7:4] | 0xE6
    sensor->dig_H6 = (int8_t) buffer[6]; // 0xE7
}

void bme280_read_raw(struct sensor *sensor, struct reading *reading) {
    uint8_t buffer[8];

    write_register(sensor, 0xF4, 0x26); //take forced measurement
    read_registers(sensor, 0xF7, buffer, 8);
    reading->pressure = ((uint32_t) buffer[0] << 12) | ((uint32_t) buffer[1] << 4) | (buffer[2] >> 4);
    reading->temperature = ((uint32_t) buffer[3] << 12) | ((uint32_t) buffer[4] << 4) | (buffer[5] >> 4);
    reading->humidity = (uint32_t) buffer[6] << 8 | buffer[7];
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

struct sensor* init_sensor(struct spi_inst *port, uint8_t sck, uint8_t tx, uint8_t rx, uint8_t csn) {
    
    static struct sensor sensor = {};
    sensor.SCK_PIN = sck;
    sensor.TX_PIN = tx;
    sensor.RX_PIN = rx;
    sensor.CSN_PIN = csn;
    sensor.SPI_PORT = port;

    // This example will use SPI0 at 1MHz.
    #if defined(DEBUG) || defined(DEBUG_BME)
    printf("Init SPI interface\r\n");
    #endif
    spi_init(port, 1000 * 1000);
    #if defined(DEBUG) || defined(DEBUG_BME)
    printf("Set pins\r\n");
    #endif
    gpio_set_function(rx, GPIO_FUNC_SPI);
    gpio_set_function(sck, GPIO_FUNC_SPI);
    gpio_set_function(tx, GPIO_FUNC_SPI);


    // Chip select is active-low, so we'll initialise it to a driven-high state
    #if defined(DEBUG) || defined(DEBUG_BME)
    printf("Set chip select\r\n");
    #endif
    gpio_init(csn);
    gpio_set_dir(csn, GPIO_OUT);
    gpio_put(csn, 1);

    // See if SPI is working - interrograte the device for its I2C ID number, should be 0x60
    uint8_t id;
    read_registers(&sensor, 0xD0, &id, 1);
    #if defined(DEBUG) || defined(DEBUG_BME)
    printf("Chip ID is 0x%x\n", id);
    #endif
    if (id != 96) {
        #if defined(DEBUG) || defined(DEBUG_BME)
        printf("Incorrect chip id. The value should be 0x60\r\n");
        #endif
        return &sensor;
    }
    sensor.initialized = true;
    read_compensation_parameters(&sensor);

    write_register(&sensor, 0xF2, 0x1); // Humidity oversampling register - going for x1
    write_register(&sensor, 0xF4, 0x25);// Set rest of oversampling modes and run mode to forced

    return &sensor;
}

bool has_readings_changed(struct reading *reading) {
    reading->changed = false; 
    #if defined(DEBUG) || defined(DEBUG_BME)
    printf("Compare values\r\n");
    printf("Current values h:%d p:%d t:%d v:%d\r\n", reading->humidity, reading->pressure, reading->temperature, reading->voltage);
    printf("Previous values h:%d p:%d t:%d v:%d\r\n", reading->prevHumidity, reading->prevPressure, reading->prevTemperature, reading->prevVoltage);
    #endif
    if ((int)(reading->humidity/1024.0) != (int)(reading->prevHumidity/1024.0)) {
        #if defined(DEBUG) || defined(DEBUG_BME)
        printf("Humidity changed by %d\r\n", abs(reading->humidity - reading->prevHumidity));
        #endif
        reading->prevHumidity = reading->humidity;
        reading->changed = true;
    }
    if ((int)(reading->pressure/100.0) != (int)(reading->prevPressure/100.0)) {
        #if defined(DEBUG) || defined(DEBUG_BME)
        printf("Pressure changed by %d\r\n", abs(reading->pressure - reading->prevPressure));
        #endif
        reading->prevPressure = reading->pressure;
        reading->changed = true;
    }
    if (abs(reading->temperature - reading->prevTemperature) > 100 || abs((int)((reading->temperature % 100)/10.0) - (int)((reading->prevTemperature % 100)/10.0)) > 2) {
        #if defined(DEBUG) || defined(DEBUG_BME)
        printf("Temperature changed by %d\r\n", abs(reading->temperature - reading->prevTemperature));
        #endif
        reading->prevTemperature = reading->temperature;
        reading->changed = true;
    }

    int batteryThreshold = ((BAT_MAX-BAT_MIN) * 5)/100; //battery level changed by 5%
    if (abs(reading->prevVoltage - reading->voltage) > batteryThreshold) {
        #if defined(DEBUG) || defined(DEBUG_BME)
        printf("Voltage changed by %d\r\n", abs(reading->voltage - reading->prevVoltage));
        #endif
        reading->prevVoltage = reading->voltage;
        reading->changed = true;
    }

    return reading->changed;
}

void read_sensor(struct sensor *sensor, struct reading *reading) {
    //read vsys first to reduce noise from spi communication
    #ifndef VREF
    reading->voltage = adc_read() * 9875 / (1<<12) - 20;
    #endif
    #ifdef VREF
    #if defined(DEBUG) || defined(DEBUG_BME)
    printf("use vref changed by %.2f\r\n", VREF_VAL);
    #endif
    reading->voltage = (adc_read() * VREF_VAL / (1<<12)) * 3000;
    #endif

    bme280_read_raw(sensor, reading);
    // These are the raw numbers from the chip, so we need to run through the
    // compensations to get human understandable numbers
    reading->temperature = compensate_temp(sensor, reading->temperature);
    reading->pressure = compensate_pressure(sensor, reading->pressure);
    reading->humidity = compensate_humidity(sensor, reading->humidity);
}