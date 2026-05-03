/**
 * Copyright (c) 2020 Raspberry Pi (Trading) Ltd.
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/binary_info.h"
#include "hardware/spi.h"

/* Example code to talk to a bme280 humidity/temperature/pressure sensor.

   NOTE: Ensure the device is capable of being driven at 3.3v NOT 5v. The Pico
   GPIO (and therefore SPI) cannot be used at 5v.

   You will need to use a level shifter on the SPI lines if you want to run the
   board at 5v.

   Connections on Raspberry Pi Pico board and a generic bme280 board, other
   boards may vary.

   GPIO 16/12 (pin 21/16) MISO/spi0_rx-> SDO/SDO on bme280 board
   GPIO 17/13 (pin 22/17) Chip select -> CSB/!CS on bme280 board
   GPIO 18/14 (pin 24/19) SCK/spi0_sclk -> SCL/SCK on bme280 board
   GPIO 19/15 (pin 25/20) MOSI/spi0_tx -> SDA/SDI on bme280 board
   3.3v (pin 36) -> VCC on bme280 board
   GND (pin 38)  -> GND on bme280 board

   Note: SPI devices can have a number of different naming schemes for pins. See
   the Wikipedia page at https://en.wikipedia.org/wiki/Serial_Peripheral_Interface
   for variations.

   This code uses a bunch of register definitions, and some compensation code derived
   from the Bosch datasheet which can be found here.
   https://www.bosch-sensortec.com/media/boschsensortec/downloads/datasheets/bst-bme280-ds002.pdf
*/

extern uint8_t BME_SCK_GPIO;
extern uint8_t BME_TX_GPIO;
extern uint8_t BME_RX_GPIO;
extern uint8_t BME_CSN_GPIO;

struct reading
{
    int32_t humidity, pressure, temperature, prevHumidity, prevPressure, prevTemperature;
    uint16_t voltage, prevVoltage;
    bool changed;
};
struct sensor
{
   uint8_t SCK_PIN;
   uint8_t TX_PIN;
   uint8_t RX_PIN;
   uint8_t CSN_PIN;
   struct spi_inst *SPI_PORT;
   int32_t t_fine;
   uint16_t dig_T1;
   int16_t dig_T2, dig_T3;
   uint16_t dig_P1;
   int16_t dig_P2, dig_P3, dig_P4, dig_P5, dig_P6, dig_P7, dig_P8, dig_P9;
   uint8_t dig_H1, dig_H3;
   int8_t dig_H6;
   int16_t dig_H2, dig_H4, dig_H5;
   bool initialized;
};

int32_t compensate_temp(struct sensor *sensor, int32_t adc_T);
uint32_t compensate_pressure(struct sensor *sensor, int32_t adc_P);
uint32_t compensate_humidity(struct sensor *sensor, int32_t adc_H);
static inline void cs_select(struct sensor *sensor);
static inline void cs_deselect(struct sensor *sensor);
static void write_register(struct sensor *sensor, uint8_t reg, uint8_t data);
static void read_registers(struct sensor *sensor, uint8_t reg, uint8_t *buf, uint16_t len);
void read_sensor(struct sensor *sensor, struct reading *reading);
void bme280_read_raw(struct sensor *sensor, struct reading*);
void read_compensation_parameters(struct sensor *sensor);
struct sensor* sensor_init(struct reading* reading);
struct sensor* init_sensor(struct spi_inst *port, uint8_t sck, uint8_t tx, uint8_t rx, uint8_t csn);
bool has_readings_changed(struct reading*);