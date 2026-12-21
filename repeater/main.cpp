/** @file main.cpp
 *  @brief Repeater entry point with a Bluetooth configuration console.
 *
 *  Adapted from upstream MeshCore examples/simple_repeater/main.cpp (MIT).
 *  The repeater logic itself (MyMesh) is compiled unchanged from the
 *  MeshCore library; this file adds a PIN-protected Bluetooth LE console
 *  that accepts the same commands as the USB serial CLI.
 */

#include <Arduino.h>
#include <Mesh.h>
#include <Preferences.h>
#include <SPIFFS.h>

#include "BleConsole.h"
#include <../examples/simple_repeater/MyMesh.h>

#ifndef BLE_CONSOLE_NAME
#define BLE_CONSOLE_NAME "MeshCore-Repeater"
#endif
#ifndef BLE_CONSOLE_PIN
#define BLE_CONSOLE_PIN 123456
#endif

StdRNG fast_rng;
SimpleMeshTables tables;

MyMesh the_mesh(board, radio_driver, *new ArduinoMillis(), fast_rng, rtc_clock,
                tables);

static BleConsole ble_console;
static Preferences ble_prefs; // NVS: "pin" and "forget" (clear pairings)
static char command[160];

/** For power saving: the first sleep (if enabled) happens this long after boot. */
static const unsigned long POWERSAVING_FIRSTSLEEP_SECS = 120;

/** @brief Halts after an unrecoverable initialization failure. */
static void halt() {
    while (1)
        ;
}

/**
 * @brief Handles the Bluetooth console's own settings.
 *
 *   get ble.pin           shows the pairing PIN
 *   set ble.pin NNNNNN    saves a new 6-digit PIN; applies after 'reboot',
 *                         which also forgets every paired phone
 *
 * @param line Command text.
 * @param reply Buffer for the reply.
 * @return true when the command was one of these.
 */
static bool handleBleCommand(const char *line, char *reply) {
    if (strcmp(line, "get ble.pin") == 0) {
        sprintf(reply, "> %06lu", (unsigned long)ble_prefs.getUInt("pin", BLE_CONSOLE_PIN));
        return true;
    }
    if (strncmp(line, "set ble.pin ", 12) == 0) {
        const char *arg = line + 12;
        if (strlen(arg) != 6 || strspn(arg, "0123456789") != 6) {
            strcpy(reply, "Error: PIN must be exactly 6 digits");
            return true;
        }
        ble_prefs.putUInt("pin", (uint32_t)atol(arg));
        ble_prefs.putBool("forget", true);
        strcpy(reply, "OK - reboot to apply. Phones must pair again.");
        return true;
    }
    return false;
}

/**
 * @brief Runs one CLI command and returns the reply to the given sink.
 * @param line Command text (modified in place by the parser).
 * @param from_ble true to reply over Bluetooth, false for USB serial.
 */
static void runCommand(char *line, bool from_ble) {
    char reply[160];
    reply[0] = 0;
    if (handleBleCommand(line, reply)) {
        // handled locally
    } else {
        the_mesh.handleCommand(0, line, reply); // no sender_timestamp locally
    }
    if (!reply[0])
        return;
    if (from_ble) {
        ble_console.print("  -> ");
        ble_console.print(reply);
        ble_console.print("\r\n");
    } else {
        Serial.print("  -> ");
        Serial.println(reply);
    }
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    board.begin();

    if (!radio_init()) {
        Serial.println("Radio init failed! Check the XC4392 wiring.");
        halt();
    }

    fast_rng.begin(radio_driver.getRngSeed());

    SPIFFS.begin(true);
    IdentityStore store(SPIFFS, "/identity");
    if (!store.load("_main", the_mesh.self_id)) {
        Serial.println("Generating new keypair");
        the_mesh.self_id = radio_new_identity();
        int count = 0;
        while (count < 10 && (the_mesh.self_id.pub_key[0] == 0x00 ||
                              the_mesh.self_id.pub_key[0] == 0xFF)) {
            the_mesh.self_id = radio_new_identity(); // reserved id hashes
            count++;
        }
        store.save("_main", the_mesh.self_id);
    }

    Serial.print("Repeater ID: ");
    mesh::Utils::printHex(Serial, the_mesh.self_id.pub_key, PUB_KEY_SIZE);
    Serial.println();

    command[0] = 0;

    sensors.begin();
    the_mesh.begin(&SPIFFS);

    ble_prefs.begin("bleconsole", false);
    uint32_t ble_pin = ble_prefs.getUInt("pin", BLE_CONSOLE_PIN);
    bool forget = ble_prefs.getBool("forget", false);
    if (forget)
        ble_prefs.putBool("forget", false);
    ble_console.begin(BLE_CONSOLE_NAME, ble_pin, forget);
    Serial.println("Bluetooth console advertising as " BLE_CONSOLE_NAME);

#if ENABLE_ADVERT_ON_BOOT == 1
    the_mesh.sendSelfAdvertisement(16000, false); // zero-hop advert
#endif

    board.onBootComplete();
}

void loop() {
    // USB serial CLI
    size_t len = strlen(command);
    while (Serial.available() && len < sizeof(command) - 1) {
        char c = Serial.read();
        if (c != '\n') {
            command[len++] = c;
            command[len] = 0;
            Serial.print(c);
        }
        if (c == '\r')
            break;
    }
    if (len == sizeof(command) - 1) // buffer full
        command[sizeof(command) - 1] = '\r';
    if (len > 0 && command[len - 1] == '\r') {
        Serial.print('\n');
        command[len - 1] = 0;
        runCommand(command, false);
        command[0] = 0;
    }

    // Bluetooth CLI
    char ble_line[BleConsole::CMD_LINE_MAX];
    if (ble_console.readLine(ble_line))
        runCommand(ble_line, true);
    ble_console.loop();

    the_mesh.loop();
    sensors.loop();
    rtc_clock.tick();

    // Never light-sleep while a phone is connected over Bluetooth.
    if (the_mesh.getNodePrefs()->powersaving_enabled &&
        !the_mesh.hasPendingWork() && !ble_console.isConnected() &&
        the_mesh.millisHasNowPassed(POWERSAVING_FIRSTSLEEP_SECS * 1000)) {
        board.sleep(30); // wakes after a while or on a LoRa packet
    }
}
