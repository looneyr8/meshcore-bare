/** @file target.h
 *  @brief Board declarations for the ESP32-S3 + XC4392 (SX1276) + NEO-7M repeater.
 *
 *  Included by upstream MeshCore's examples/simple_repeater sources, which
 *  are compiled straight out of the MeshCore library for this target.
 */

#pragma once

#define RADIOLIB_STATIC_ONLY 1
#include <RadioLib.h>
#include <helpers/AutoDiscoverRTCClock.h>
#include <helpers/ESP32Board.h>
#include <helpers/radiolib/CustomSX1276Wrapper.h>
#include <helpers/radiolib/RadioLibWrappers.h>
#include <helpers/sensors/EnvironmentSensorManager.h>

extern ESP32Board board;
extern WRAPPER_CLASS radio_driver;
extern AutoDiscoverRTCClock rtc_clock;
extern EnvironmentSensorManager sensors;

/**
 * @brief Initializes the clock, SPI bus and radio.
 * @return true when the radio started; otherwise false.
 */
bool radio_init();

/**
 * @brief Creates a new local identity using radio noise as entropy.
 * @return A newly generated identity.
 */
mesh::LocalIdentity radio_new_identity();
