/** @file BleConsole.cpp
 *  @brief Line-based repeater CLI over a PIN-protected Bluetooth LE UART.
 */

#include "BleConsole.h"

#define NUS_SERVICE_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX_UUID "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_TX_UUID "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

#define ADVERT_RESTART_DELAY_MS 500
#define NOTIFY_CHUNK 20 // fits the default 23-byte ATT MTU

void BleConsole::begin(const char *name, uint32_t pin, bool forget_bonds) {
    _pin = pin;
    _rx_queue = xQueueCreate(32, sizeof(Chunk));

    BLEDevice::init(name);
    if (forget_bonds) {
        int n = esp_ble_get_bond_device_num();
        if (n > 0) {
            esp_ble_bond_dev_t *list =
                (esp_ble_bond_dev_t *)malloc(sizeof(esp_ble_bond_dev_t) * n);
            if (list && esp_ble_get_bond_device_list(&n, list) == ESP_OK) {
                for (int i = 0; i < n; i++)
                    esp_ble_remove_bond_device(list[i].bd_addr);
            }
            free(list);
        }
    }
    BLEDevice::setSecurityCallbacks(this);

    BLESecurity sec;
    sec.setStaticPIN(pin);
    sec.setAuthenticationMode(ESP_LE_AUTH_REQ_SC_MITM_BOND);

    _server = BLEDevice::createServer();
    _server->setCallbacks(this);

    BLEService *svc = _server->createService(NUS_SERVICE_UUID);

    _tx = svc->createCharacteristic(NUS_TX_UUID,
                                    BLECharacteristic::PROPERTY_READ |
                                        BLECharacteristic::PROPERTY_NOTIFY);
    _tx->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM);
    _tx->addDescriptor(new BLE2902());

    BLECharacteristic *rx = svc->createCharacteristic(
        NUS_RX_UUID, BLECharacteristic::PROPERTY_WRITE |
                         BLECharacteristic::PROPERTY_WRITE_NR);
    rx->setAccessPermissions(ESP_GATT_PERM_WRITE_ENC_MITM);
    rx->setCallbacks(this);

    svc->start();
    _server->getAdvertising()->addServiceUUID(NUS_SERVICE_UUID);
    _server->getAdvertising()->start();
}

void BleConsole::onAuthenticationComplete(esp_ble_auth_cmpl_t cmpl) {
    if (cmpl.success) {
        _authed = true;
        print("MeshCore repeater console. Try 'ver' or 'get name'.\r\n");
    } else {
        _server->disconnect(_server->getConnId());
    }
}

void BleConsole::onConnect(BLEServer *) {}

void BleConsole::onDisconnect(BLEServer *) {
    _authed = false;
    _adv_restart_at = millis() + ADVERT_RESTART_DELAY_MS;
}

void BleConsole::onWrite(BLECharacteristic *chr) {
    const uint8_t *data = chr->getData();
    size_t len = chr->getLength();
    while (len > 0) { // runs on the BLE task: hand data to loop() via a queue
        Chunk c;
        c.len = len > sizeof(c.buf) ? sizeof(c.buf) : len;
        memcpy(c.buf, data, c.len);
        xQueueSend(_rx_queue, &c, 0);
        data += c.len;
        len -= c.len;
    }
}

bool BleConsole::readLine(char *out) {
    Chunk c;
    while (_rx_queue && xQueueReceive(_rx_queue, &c, 0) == pdTRUE) {
        for (uint8_t i = 0; i < c.len; i++) {
            char ch = c.buf[i];
            if (ch == '\r' || ch == '\n') {
                if (_line_len == 0)
                    continue; // skip the \n of a \r\n pair or blank lines
                _line[_line_len] = 0;
                memcpy(out, _line, _line_len + 1);
                _line_len = 0;
                // keep the rest of this chunk for the next call
                if (i + 1 < c.len) {
                    Chunk rest;
                    rest.len = c.len - i - 1;
                    memcpy(rest.buf, &c.buf[i + 1], rest.len);
                    xQueueSendToFront(_rx_queue, &rest, 0);
                }
                return true;
            }
            if (_line_len < CMD_LINE_MAX - 1)
                _line[_line_len++] = ch;
        }
    }
    return false;
}

void BleConsole::print(const char *text) {
    if (!_authed || !_tx)
        return;
    size_t len = strlen(text);
    while (len > 0) {
        size_t n = len > NOTIFY_CHUNK ? NOTIFY_CHUNK : len;
        _tx->setValue((uint8_t *)text, n);
        _tx->notify();
        text += n;
        len -= n;
        delay(5); // let the stack drain between packets
    }
}

void BleConsole::loop() {
    if (_adv_restart_at && (int32_t)(millis() - _adv_restart_at) >= 0) {
        _adv_restart_at = 0;
        _server->getAdvertising()->start();
    }
}
