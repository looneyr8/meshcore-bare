/** @file target.cpp
 *  @brief Hardware instances for the ESP32-S3 + XC4392 (SX1276) + NEO-7M repeater.
 */

#include "target.h"
#include <Arduino.h>

ESP32Board board;

static SPIClass spi;
/* SX1276: NSS, DIO0 (TX/RX done IRQ), RESET, DIO1. */
RADIO_CLASS radio =
    new Module(P_LORA_NSS, P_LORA_DIO_0, P_LORA_RESET, P_LORA_DIO_1, spi);

WRAPPER_CLASS radio_driver(radio, board);

ESP32RTCClock fallback_clock;
AutoDiscoverRTCClock rtc_clock(fallback_clock);

#if ENV_INCLUDE_GPS
#include <helpers/sensors/MicroNMEALocationProvider.h>
/* NEO-7M talks NMEA at 9600 baud on UART1 (PIN_GPS_TX / PIN_GPS_RX). */
MicroNMEALocationProvider nmea = MicroNMEALocationProvider(Serial1, &rtc_clock);
EnvironmentSensorManager sensors = EnvironmentSensorManager(nmea);
#else
EnvironmentSensorManager sensors;
#endif

bool radio_init() {
    fallback_clock.begin();
    rtc_clock.begin(Wire);
    spi.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
    return radio.std_init(&spi);
}

mesh::LocalIdentity radio_new_identity() {
    RadioNoiseListener rng(radio);
    return mesh::LocalIdentity(&rng);
}
