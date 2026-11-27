// SPDX-License-Identifier: MIT
// BLE peripheral built on the Bluefruit library bundled with the Seeed nRF52 core.
//
// GATT layout (UUIDs from wingman_protocol.h):
//   Wingman service
//     role    read            uint8_t wm_role
//     config  write           wm_config
//     imu     notify          wm_imu_batch   (wrist / helmet builds)
//     bar     notify          wm_bar_state   (handlebar build)
//     haptic  write w/o resp  uint8_t wm_haptic (handlebar build)
//
// Bluefruit runs write and connection callbacks in its own callback task, so they only
// store values and set flags. All I2C traffic stays in the Arduino loop task.

#include <Arduino.h>
#include <bluefruit.h>
#include "ble_link.h"

static BLEService s_service;
static BLECharacteristic s_role_chr;
static BLECharacteristic s_config_chr;
static BLECharacteristic s_data_chr;
#if WM_ROLE_IS_BAR
static BLECharacteristic s_haptic_chr;
#endif

static volatile uint16_t s_conn_hdl = BLE_CONN_HANDLE_INVALID;
static volatile uint32_t s_last_activity_ms = 0;

// Connection-parameter requests are sent one by one from the loop after connecting,
// so the SoftDevice is never asked for two link-layer procedures at the same time.
static volatile bool s_conn_new = false;
static uint32_t s_conn_t0 = 0;
static uint8_t s_conn_step = 0;

static volatile bool s_config_pending = false;
static wm_config s_config = {WM_PROTOCOL_VERSION, 0, {0, 0}};

#if WM_ROLE_IS_BAR
// Small single-producer / single-consumer queue so back-to-back haptic writes are not lost.
static volatile uint8_t s_haptic_q[4];
static volatile uint8_t s_haptic_head = 0;  // written by the BLE callback task
static volatile uint8_t s_haptic_tail = 0;  // written by the loop task
#endif

// ---------------------------------------------------------------------------
// Callbacks (Bluefruit callback task)
// ---------------------------------------------------------------------------
static void on_connect(uint16_t conn_hdl) {
  s_conn_hdl = conn_hdl;
  s_last_activity_ms = millis();
  s_conn_new = true;
}

static void on_disconnect(uint16_t conn_hdl, uint8_t reason) {
  (void)conn_hdl;
  (void)reason;
  s_conn_hdl = BLE_CONN_HANDLE_INVALID;
  s_last_activity_ms = millis();
}

static void on_config_write(uint16_t conn_hdl, BLECharacteristic *chr, uint8_t *data, uint16_t len) {
  (void)conn_hdl;
  (void)chr;
  wm_config c = {0, 0, {0, 0}};
  memcpy(&c, data, len < sizeof(c) ? len : sizeof(c));
  if (c.version != WM_PROTOCOL_VERSION) return;  // ignore configs from another protocol version
  taskENTER_CRITICAL();
  s_config = c;
  s_config_pending = true;
  taskEXIT_CRITICAL();
}

#if WM_ROLE_IS_BAR
static void on_haptic_write(uint16_t conn_hdl, BLECharacteristic *chr, uint8_t *data, uint16_t len) {
  (void)conn_hdl;
  (void)chr;
  if (len < 1) return;
  const uint8_t next = (uint8_t)((s_haptic_head + 1) % sizeof(s_haptic_q));
  if (next == s_haptic_tail) return;  // queue full: drop, the next tick follows soon
  s_haptic_q[s_haptic_head] = data[0];
  s_haptic_head = next;
}
#endif

// ---------------------------------------------------------------------------
// Connection tuning (loop task)
// ---------------------------------------------------------------------------
static void conn_tuning_update(uint32_t now) {
  const uint16_t hdl = s_conn_hdl;
  if (hdl == BLE_CONN_HANDLE_INVALID) {
    s_conn_step = 0;
    return;
  }
  if (s_conn_new) {
    s_conn_new = false;
    s_conn_t0 = now;
    s_conn_step = 1;
  }
  if (s_conn_step == 0) return;

  BLEConnection *conn = Bluefruit.Connection(hdl);
  if (conn == nullptr) return;

  // Step times after connecting, in ms. The central may also start these itself;
  // a request that collides with one in progress simply fails and is not retried.
  static const uint16_t step_at_ms[] = {0, 50, 250, 450, 1000};
  if (s_conn_step >= sizeof(step_at_ms) / sizeof(step_at_ms[0])) return;
  if (now - s_conn_t0 < step_at_ms[s_conn_step]) return;

  switch (s_conn_step) {
    case 1:
      conn->requestPHY(BLE_GAP_PHY_2MBPS);
      break;
    case 2:
      conn->requestDataLengthUpdate();
      break;
    case 3:
      conn->requestMtuExchange(WM_BLE_MTU);
      break;
    case 4:
      conn->requestConnectionParameter(WM_CONN_INTERVAL_UNITS, WM_CONN_SLAVE_LATENCY, WM_CONN_SUP_TIMEOUT_10MS);
      WM_LOG("conn: mtu %u, interval %u x 1.25 ms, phy %u", conn->getMtu(), conn->getConnectionInterval(),
             conn->getPHY());
      break;
    default:
      break;
  }
  s_conn_step++;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
void ble_begin() {
  s_last_activity_ms = millis();

  Bluefruit.autoConnLed(false);  // the status LED is ours
  // MTU 185, default event length, room for 4 queued notifications.
  Bluefruit.configPrphConn(WM_BLE_MTU, BLE_GAP_EVENT_LENGTH_DEFAULT, 4, 2);
  Bluefruit.begin(1, 0);
  Bluefruit.setTxPower(WM_BLE_TX_POWER_DBM);
  Bluefruit.setName(WM_DEVICE_NAME);

  // Preferred connection parameters (PPCP) as well as the explicit request after connecting.
  Bluefruit.Periph.setConnInterval(WM_CONN_INTERVAL_UNITS, WM_CONN_INTERVAL_UNITS);
  Bluefruit.Periph.setConnSlaveLatency(WM_CONN_SLAVE_LATENCY);
  Bluefruit.Periph.setConnSupervisionTimeout(WM_CONN_SUP_TIMEOUT_10MS);
  Bluefruit.Periph.setConnectCallback(on_connect);
  Bluefruit.Periph.setDisconnectCallback(on_disconnect);

  s_service.setUuid(BLEUuid(WM_SERVICE_UUID));
  s_service.begin();

  s_role_chr.setUuid(BLEUuid(WM_ROLE_UUID));
  s_role_chr.setProperties(CHR_PROPS_READ);
  s_role_chr.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  s_role_chr.setFixedLen(1);
  s_role_chr.begin();
  s_role_chr.write8((uint8_t)WM_ROLE);

  s_config_chr.setUuid(BLEUuid(WM_CONFIG_UUID));
  s_config_chr.setProperties(CHR_PROPS_WRITE);
  s_config_chr.setPermission(SECMODE_NO_ACCESS, SECMODE_OPEN);
  s_config_chr.setMaxLen(sizeof(wm_config));
  s_config_chr.setWriteCallback(on_config_write);
  s_config_chr.begin();

#if WM_ROLE_IS_IMU
  s_data_chr.setUuid(BLEUuid(WM_IMU_UUID));
  s_data_chr.setFixedLen(sizeof(wm_imu_batch));
#else
  s_data_chr.setUuid(BLEUuid(WM_BAR_UUID));
  s_data_chr.setFixedLen(sizeof(wm_bar_state));
#endif
  s_data_chr.setProperties(CHR_PROPS_NOTIFY);
  s_data_chr.setPermission(SECMODE_OPEN, SECMODE_NO_ACCESS);
  s_data_chr.begin();

#if WM_ROLE_IS_BAR
  s_haptic_chr.setUuid(BLEUuid(WM_HAPTIC_UUID));
  s_haptic_chr.setProperties(CHR_PROPS_WRITE_WO_RESP | CHR_PROPS_WRITE);
  s_haptic_chr.setPermission(SECMODE_NO_ACCESS, SECMODE_OPEN);
  s_haptic_chr.setFixedLen(1);
  s_haptic_chr.setWriteCallback(on_haptic_write);
  s_haptic_chr.begin();
#endif

  // Advertising: flags + 128-bit service UUID fill most of the 31 bytes, so the name
  // goes into the scan response.
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addService(s_service);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(WM_ADV_FAST_INTERVAL, WM_ADV_SLOW_INTERVAL);
  Bluefruit.Advertising.setFastTimeout(WM_ADV_FAST_TIMEOUT_S);
  Bluefruit.Advertising.start(0);  // advertise until connected; the sleep timer stops it
}

void ble_stop() {
  Bluefruit.Advertising.restartOnDisconnect(false);
  Bluefruit.Advertising.stop();
  const uint16_t hdl = s_conn_hdl;
  if (hdl != BLE_CONN_HANDLE_INVALID) {
    BLEConnection *conn = Bluefruit.Connection(hdl);
    if (conn) conn->disconnect();
  }
}

bool ble_connected() {
  return s_conn_hdl != BLE_CONN_HANDLE_INVALID;
}

uint32_t ble_last_activity_ms() {
  return s_last_activity_ms;
}

void ble_update(uint32_t now) {
  conn_tuning_update(now);
}

bool ble_data_subscribed() {
  const uint16_t hdl = s_conn_hdl;
  return hdl != BLE_CONN_HANDLE_INVALID && s_data_chr.notifyEnabled(hdl);
}

bool ble_notify_data(const void *data, uint16_t len) {
  const uint16_t hdl = s_conn_hdl;
  if (hdl == BLE_CONN_HANDLE_INVALID || !s_data_chr.notifyEnabled(hdl)) return false;
  return s_data_chr.notify(hdl, data, len);
}

bool ble_take_config(wm_config *out) {
  if (!s_config_pending) return false;
  taskENTER_CRITICAL();
  *out = s_config;
  s_config_pending = false;
  taskEXIT_CRITICAL();
  return true;
}

#if WM_ROLE_IS_BAR
uint8_t ble_take_haptic() {
  if (s_haptic_tail == s_haptic_head) return 0;
  const uint8_t v = s_haptic_q[s_haptic_tail];
  s_haptic_tail = (uint8_t)((s_haptic_tail + 1) % sizeof(s_haptic_q));
  return v;
}
#endif
