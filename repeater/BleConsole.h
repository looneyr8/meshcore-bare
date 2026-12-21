/** @file BleConsole.h
 *  @brief Line-based repeater CLI over a PIN-protected Bluetooth LE UART.
 *
 *  Exposes the Nordic UART Service (NUS) so any BLE serial terminal app
 *  (e.g. "Serial Bluetooth Terminal" on Android, "Bluefruit Connect" or
 *  "LightBlue" on iOS) can send the same commands as the USB serial CLI.
 *  Pairing needs the static PIN; reads and writes require an encrypted,
 *  authenticated link.
 */

#pragma once

#include <Arduino.h>
#include <BLE2902.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>

class BleConsole : public BLESecurityCallbacks,
                   public BLEServerCallbacks,
                   public BLECharacteristicCallbacks {
  public:
    static const size_t CMD_LINE_MAX = 160;

    /**
     * @brief Starts advertising the console.
     * @param name Bluetooth device name.
     * @param pin Six-digit static pairing PIN.
     * @param forget_bonds true to drop every paired phone first (after a PIN
     *        change, so old pairings can't skip the new PIN).
     */
    void begin(const char *name, uint32_t pin, bool forget_bonds = false);

    /**
     * @brief Returns the next complete command line, if one arrived.
     * @param out Buffer of at least CMD_LINE_MAX bytes; receives the line.
     * @return true when a line was copied to out.
     */
    bool readLine(char *out);

    /**
     * @brief Sends text to the connected phone, split into BLE packets.
     * @param text Null-terminated text.
     */
    void print(const char *text);

    /** @brief Restarts advertising after a disconnect. Call from loop(). */
    void loop();

    bool isConnected() const { return _authed; }

    // BLESecurityCallbacks
    uint32_t onPassKeyRequest() override { return _pin; }
    void onPassKeyNotify(uint32_t) override {}
    bool onConfirmPIN(uint32_t) override { return true; }
    bool onSecurityRequest() override { return true; }
    void onAuthenticationComplete(esp_ble_auth_cmpl_t cmpl) override;

    // BLEServerCallbacks
    void onConnect(BLEServer *server) override;
    void onDisconnect(BLEServer *server) override;

    // BLECharacteristicCallbacks
    void onWrite(BLECharacteristic *chr) override;

  private:
    struct Chunk {
        uint8_t len;
        char buf[20];
    };

    BLEServer *_server = nullptr;
    BLECharacteristic *_tx = nullptr;
    QueueHandle_t _rx_queue = nullptr;
    uint32_t _pin = 0;
    volatile bool _authed = false;
    volatile uint32_t _adv_restart_at = 0;
    char _line[CMD_LINE_MAX];
    size_t _line_len = 0;
};
