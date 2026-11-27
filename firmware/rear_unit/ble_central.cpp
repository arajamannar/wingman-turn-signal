// SPDX-License-Identifier: MIT
#include "ble_central.h"
#include <NimBLEDevice.h>
#include <Preferences.h>
#include "config.h"
#include "protocol.h"
#include "ingest.h"

#if NIMBLE_MAX_CONNECTIONS < WM_MAX_LINKS
#error "NimBLE is configured for fewer than 4 connections: build with -I firmware/rear_unit/build_config (see README.md)"
#endif

namespace {

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
struct Slot {
  bool          remembered = false;
  NimBLEAddress addr;                 // remembered address
  NimBLEClient* client = nullptr;
  volatile bool connected = false;
  volatile int  disc_reason = 0;      // set by the host task on disconnect
  volatile bool disc_pending = false;
  uint32_t      connected_ms = 0;
  int           rssi = 0;
};

struct Candidate {
  bool          used;
  NimBLEAddress addr;
  int8_t        rssi;
  int8_t        role_hint;   // node index from the advertised name, -1 = unknown
  uint32_t      seen_ms;
};

constexpr int kMaxCand = 12;

Slot         g_slot[NODE_COUNT];
Candidate    g_cand[kMaxCand];
portMUX_TYPE g_cand_lock = portMUX_INITIALIZER_UNLOCKED;

SemaphoreHandle_t g_haptic_mutex = nullptr;
NimBLERemoteCharacteristic* g_haptic_chr = nullptr;   // guarded by g_haptic_mutex
QueueHandle_t g_haptic_q = nullptr;

volatile bool g_pairing_req = false;
volatile bool g_forget_req = false;
volatile uint32_t g_acquire_until = 0;      // millis() end of the accept-strongest window, 0 = none
bool g_open_role[NODE_COUNT] = {};           // roles the acquire window may (re)assign
bool g_acquire_is_pairing = false;

const NimBLEUUID kSvc(WM_SERVICE_UUID);

// ---------------------------------------------------------------------------
// Remembered addresses (NVS)
// ---------------------------------------------------------------------------
void load_remembered() {
  Preferences p;
  if (!p.begin("wm_ble", true)) return;
  for (int i = 0; i < NODE_COUNT; i++) {
    char ka[4] = {'a', (char)('0' + i), 0}, kt[4] = {'t', (char)('0' + i), 0};
    uint64_t a = p.getULong64(ka, 0);
    if (a) {
      g_slot[i].addr = NimBLEAddress(a, p.getUChar(kt, 0));
      g_slot[i].remembered = true;
    }
  }
  p.end();
}

void save_remembered(int node) {
  Preferences p;
  if (!p.begin("wm_ble", false)) return;
  char ka[4] = {'a', (char)('0' + node), 0}, kt[4] = {'t', (char)('0' + node), 0};
  if (g_slot[node].remembered) {
    p.putULong64(ka, (uint64_t)g_slot[node].addr);
    p.putUChar(kt, g_slot[node].addr.getType());
  } else {
    p.remove(ka);
    p.remove(kt);
  }
  p.end();
}

// ---------------------------------------------------------------------------
// Callbacks (NimBLE host task: keep short)
// ---------------------------------------------------------------------------
int role_from_name(const std::string& name) {
  const size_t n = strlen(WM_DEVICE_NAME_PREFIX);
  if (name.compare(0, n, WM_DEVICE_NAME_PREFIX) != 0) return -1;
  std::string s = name.substr(n);
  if (s == "WL") return NODE_WRIST_L;
  if (s == "WR") return NODE_WRIST_R;
  if (s == "HM") return NODE_HELMET;
  if (s == "BAR") return NODE_BAR;
  return -1;
}

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* dev) override {
    if (!dev->isConnectable()) return;
    const std::string name = dev->haveName() ? dev->getName() : std::string();
    bool ours = dev->isAdvertisingService(kSvc) ||
                name.compare(0, strlen(WM_DEVICE_NAME_PREFIX), WM_DEVICE_NAME_PREFIX) == 0;
    if (!ours) return;
    int hint = role_from_name(name);
    int8_t rssi = (int8_t)dev->getRSSI();
    uint32_t now = millis();

    portENTER_CRITICAL(&g_cand_lock);
    int idx = -1, free_idx = -1, oldest = 0;
    for (int i = 0; i < kMaxCand; i++) {
      if (g_cand[i].used && g_cand[i].addr == dev->getAddress()) { idx = i; break; }
      if (!g_cand[i].used && free_idx < 0) free_idx = i;
      if (g_cand[i].seen_ms < g_cand[oldest].seen_ms) oldest = i;
    }
    if (idx < 0) {
      idx = free_idx >= 0 ? free_idx : oldest;
      g_cand[idx].used = true;
      g_cand[idx].addr = dev->getAddress();
      g_cand[idx].rssi = rssi;
      g_cand[idx].role_hint = (int8_t)hint;
    } else {
      if (rssi > g_cand[idx].rssi) g_cand[idx].rssi = rssi;   // keep the strongest reading
      if (hint >= 0) g_cand[idx].role_hint = (int8_t)hint;    // name may come later, in the scan response
    }
    g_cand[idx].seen_ms = now;
    portEXIT_CRITICAL(&g_cand_lock);
  }
} g_scan_cb;

class ClientCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient* c, int reason) override {
    for (auto& s : g_slot) {
      if (s.client == c && s.connected) {
        s.connected = false;
        s.disc_reason = reason;
        s.disc_pending = true;
      }
    }
  }
} g_client_cb;

void notify_cb(int node, const uint8_t* data, size_t len) {
  if (node == NODE_BAR) ingest_on_bar(data, len);
  else ingest_on_imu(node, data, len);
}

// ---------------------------------------------------------------------------
// Manager task helpers
// ---------------------------------------------------------------------------
void set_haptic_chr(NimBLERemoteCharacteristic* chr) {
  xSemaphoreTake(g_haptic_mutex, portMAX_DELAY);
  g_haptic_chr = chr;
  xSemaphoreGive(g_haptic_mutex);
}

void stop_scan() {
  NimBLEScan* sc = NimBLEDevice::getScan();
  if (sc->isScanning()) sc->stop();
}

void clear_candidates() {
  portENTER_CRITICAL(&g_cand_lock);
  for (auto& c : g_cand) c.used = false;
  portEXIT_CRITICAL(&g_cand_lock);
}

void drop_candidate(const NimBLEAddress& a) {
  portENTER_CRITICAL(&g_cand_lock);
  for (auto& c : g_cand) if (c.used && c.addr == a) c.used = false;
  portEXIT_CRITICAL(&g_cand_lock);
}

bool any_slot_uses(const NimBLEAddress& a) {
  for (auto& s : g_slot) if (s.connected && s.client && s.client->getPeerAddress() == a) return true;
  return false;
}

// Connect, verify the role, subscribe. Returns the node index or -1.
// expect = node index we think this is (-1 = unknown, accept any open role).
int connect_node(const NimBLEAddress& addr, int expect, bool acquiring) {
  stop_scan();
  if (!g_slot[NODE_BAR].connected) set_haptic_chr(nullptr);   // its attributes may be deleted below

  NimBLEClient* c = NimBLEDevice::getClientByPeerAddress(addr);
  if (!c) c = NimBLEDevice::getDisconnectedClient();
  if (!c) {
    if (NimBLEDevice::getCreatedClientCount() >= NIMBLE_MAX_CONNECTIONS) {
      Serial.println("[ble] no free link");
      return -1;
    }
    c = NimBLEDevice::createClient();
    if (!c) return -1;
  }
  // A recycled client may still be referenced by a slot that lost its link.
  for (auto& s : g_slot) if (s.client == c && !s.connected) s.client = nullptr;

  uint16_t itvl = expect == NODE_BAR ? WM_CONN_ITVL_BAR : WM_CONN_ITVL_IMU;
  c->setClientCallbacks(&g_client_cb, false);
  c->setConnectionParams(itvl, itvl, 0, WM_CONN_SUPERVISION);
  c->setConnectTimeout(WM_CONNECT_TIMEOUT_MS);
  if (!c->connect(addr, true)) {
    Serial.printf("[ble] connect %s failed (%d)\n", addr.toString().c_str(), c->getLastError());
    return -1;
  }

  auto fail = [&](const char* why) {
    Serial.printf("[ble] %s: %s, disconnecting\n", addr.toString().c_str(), why);
    c->disconnect();
    return -1;
  };

  NimBLERemoteService* svc = c->getService(kSvc);
  if (!svc) return fail("no Wingman service");
  NimBLERemoteCharacteristic* role_chr = svc->getCharacteristic(WM_ROLE_UUID);
  if (!role_chr || !role_chr->canRead()) return fail("no role characteristic");
  NimBLEAttValue rv = role_chr->readValue();
  if (rv.length() < 1) return fail("role read failed");
  int node = node_from_role(rv.data()[0]);
  if (node < 0) return fail("unknown role");
  if (expect >= 0 && node != expect) return fail("role changed since pairing");
  if (acquiring && !g_open_role[node]) return fail("role not open for pairing");
  if (g_slot[node].connected) return fail("role already connected");

  ingest_node_reset(node);
  NimBLERemoteCharacteristic* data_chr = svc->getCharacteristic(node == NODE_BAR ? WM_BAR_UUID : WM_IMU_UUID);
  if (!data_chr || !data_chr->canNotify()) return fail("no data characteristic");
  bool sub = data_chr->subscribe(true, [node](NimBLERemoteCharacteristic*, uint8_t* d, size_t len, bool) {
    notify_cb(node, d, len);
  });
  if (!sub) return fail("subscribe failed");

  if (NimBLERemoteCharacteristic* cfg = svc->getCharacteristic(WM_CONFIG_UUID)) {
    wm_config conf = {WM_PROTOCOL_VERSION, 0, {0, 0}};
    if (cfg->canWrite()) cfg->writeValue(reinterpret_cast<const uint8_t*>(&conf), sizeof(conf), true);
  }

  uint16_t want = node == NODE_BAR ? WM_CONN_ITVL_BAR : WM_CONN_ITVL_IMU;
  if (want != itvl) c->updateConnParams(want, want, 0, WM_CONN_SUPERVISION);
  c->updatePhy(BLE_GAP_LE_PHY_2M_MASK, BLE_GAP_LE_PHY_2M_MASK);

  Slot& s = g_slot[node];
  s.client = c;
  s.connected_ms = millis();
  s.rssi = c->getRssi();
  s.disc_pending = false;
  s.connected = true;

  if (node == NODE_BAR) {
    NimBLERemoteCharacteristic* h = svc->getCharacteristic(WM_HAPTIC_UUID);
    set_haptic_chr(h && (h->canWriteNoResponse() || h->canWrite()) ? h : nullptr);
  }

  bool changed = !s.remembered || !(s.addr == addr);
  if (changed) {
    s.addr = addr;
    s.remembered = true;
    save_remembered(node);
  }
  Serial.printf("[ble] %s connected %s rssi %d mtu %u%s\n", node_name(node), addr.toString().c_str(),
                s.rssi, c->getMTU(), changed ? " (remembered)" : "");
  return node;
}

void handle_disconnects() {
  for (int i = 0; i < NODE_COUNT; i++) {
    Slot& s = g_slot[i];
    if (s.disc_pending) {
      s.disc_pending = false;
      if (i == NODE_BAR) set_haptic_chr(nullptr);
      Serial.printf("[ble] %s disconnected (reason 0x%X), will reconnect\n", node_name(i), s.disc_reason);
    }
  }
}

bool roles_missing(bool only_remembered) {
  for (auto& s : g_slot) if (!s.connected && (s.remembered || !only_remembered)) return true;
  return false;
}

// Reconnect remembered nodes that are advertising again.
void reconnect_remembered() {
  for (int tries = 0; tries < kMaxCand; tries++) {
    int node = -1;
    NimBLEAddress addr;
    portENTER_CRITICAL(&g_cand_lock);
    for (auto& c : g_cand) {
      if (!c.used) continue;
      for (int i = 0; i < NODE_COUNT && node < 0; i++) {
        if (g_slot[i].remembered && !g_slot[i].connected && g_slot[i].addr == c.addr) {
          node = i;
          addr = c.addr;
        }
      }
      if (node >= 0) break;
    }
    portEXIT_CRITICAL(&g_cand_lock);
    if (node < 0) return;
    drop_candidate(addr);
    connect_node(addr, node, false);
  }
}

// End of an accept-strongest window: pick the best candidate per open role.
void finish_acquire() {
  Candidate snap[kMaxCand];
  portENTER_CRITICAL(&g_cand_lock);
  memcpy(snap, g_cand, sizeof(snap));
  portEXIT_CRITICAL(&g_cand_lock);

  int paired = 0;
  for (int node = 0; node < NODE_COUNT; node++) {
    if (!g_open_role[node]) continue;
    int best = -1;
    for (int i = 0; i < kMaxCand; i++) {
      if (!snap[i].used || snap[i].role_hint != node || any_slot_uses(snap[i].addr)) continue;
      if (best < 0 || snap[i].rssi > snap[best].rssi) best = i;
    }
    if (best < 0) continue;
    Slot& s = g_slot[node];
    if (s.connected && s.client) {
      Serial.printf("[ble] pairing: replacing %s %s\n", node_name(node), s.client->getPeerAddress().toString().c_str());
      s.client->disconnect();
      for (int w = 0; w < 50 && s.connected; w++) vTaskDelay(pdMS_TO_TICKS(20));
      handle_disconnects();
    }
    if (connect_node(snap[best].addr, node, true) == node) paired++;
    snap[best].used = false;
  }

  // Nodes without a recognisable name: connect in RSSI order to read their role.
  for (int round = 0; round < kMaxCand; round++) {
    bool open_left = false;
    for (int n = 0; n < NODE_COUNT; n++) if (g_open_role[n] && !g_slot[n].connected) open_left = true;
    if (!open_left) break;
    int best = -1;
    for (int i = 0; i < kMaxCand; i++) {
      if (!snap[i].used || snap[i].role_hint >= 0 || any_slot_uses(snap[i].addr)) continue;
      if (best < 0 || snap[i].rssi > snap[best].rssi) best = i;
    }
    if (best < 0) break;
    if (connect_node(snap[best].addr, -1, true) >= 0) paired++;
    snap[best].used = false;
  }

  if (g_acquire_is_pairing) {
    Serial.printf("[ble] pairing mode done: %d node(s) paired\n", paired);
    ble_send_haptic(WM_HAPTIC_PAIRED);
  } else if (paired) {
    Serial.printf("[ble] first-boot pairing: %d node(s) remembered\n", paired);
  }
  for (auto& o : g_open_role) o = false;
  g_acquire_until = 0;
  clear_candidates();
}

void start_acquire(bool pairing) {
  stop_scan();
  clear_candidates();
  for (int i = 0; i < NODE_COUNT; i++) g_open_role[i] = pairing || !g_slot[i].remembered;
  g_acquire_is_pairing = pairing;
  uint32_t until = millis() + WM_ACQUIRE_SCAN_MS;
  g_acquire_until = until ? until : 1;
  Serial.printf("[ble] %s: scanning %d s, strongest node of each role wins\n",
                pairing ? "pairing mode" : "no remembered node for some roles", WM_ACQUIRE_SCAN_MS / 1000);
}

void manager_task(void*) {
  NimBLEScan* sc = NimBLEDevice::getScan();
  for (;;) {
    handle_disconnects();

    if (g_forget_req) {
      g_forget_req = false;
      for (int i = 0; i < NODE_COUNT; i++) {
        g_slot[i].remembered = false;
        save_remembered(i);
      }
      Serial.println("[ble] forgot all nodes");
      g_pairing_req = true;
    }
    if (g_pairing_req) {
      g_pairing_req = false;
      start_acquire(true);
    }

    bool acquiring = g_acquire_until != 0;
    if (acquiring && (int32_t)(millis() - g_acquire_until) >= 0) {
      stop_scan();
      finish_acquire();
      acquiring = false;
    }

    if (!acquiring || !g_acquire_is_pairing) reconnect_remembered();

    bool want_scan = acquiring || roles_missing(true);
    if (want_scan && !sc->isScanning()) sc->start(WM_SCAN_CHUNK_MS, false, true);
    if (!want_scan && sc->isScanning()) sc->stop();

    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

void haptic_task(void*) {
  uint8_t code;
  for (;;) {
    if (xQueueReceive(g_haptic_q, &code, portMAX_DELAY) != pdTRUE) continue;
    xSemaphoreTake(g_haptic_mutex, portMAX_DELAY);
    if (g_haptic_chr && g_slot[NODE_BAR].connected) {
      g_haptic_chr->writeValue(&code, 1, !g_haptic_chr->canWriteNoResponse());
    }
    xSemaphoreGive(g_haptic_mutex);
  }
}

}  // namespace

void ble_begin() {
  g_haptic_mutex = xSemaphoreCreateMutex();
  g_haptic_q = xQueueCreate(8, sizeof(uint8_t));

  NimBLEDevice::init("Wingman-REAR");
  NimBLEDevice::setMTU(WM_MTU);
  NimBLEDevice::setPower(9);   // dBm; the antenna sits next to the cell

  NimBLEScan* sc = NimBLEDevice::getScan();
  sc->setScanCallbacks(&g_scan_cb, false);
  sc->setActiveScan(true);     // names often arrive in the scan response
  sc->setInterval(100);
  sc->setWindow(60);
  sc->setMaxResults(0);        // callbacks only, no result list

  load_remembered();
  int known = 0;
  for (int i = 0; i < NODE_COUNT; i++) {
    if (g_slot[i].remembered) {
      known++;
      Serial.printf("[ble] remembered %s %s\n", node_name(i), g_slot[i].addr.toString().c_str());
    }
  }
  if (known < NODE_COUNT) start_acquire(false);

  xTaskCreatePinnedToCore(manager_task, "ble_mgr", 6144, nullptr, 3, nullptr, WM_CORE_RADIO);
  xTaskCreatePinnedToCore(haptic_task, "haptic", 3072, nullptr, 4, nullptr, WM_CORE_RADIO);
}

void ble_send_haptic(uint8_t code) {
  if (g_haptic_q) xQueueSend(g_haptic_q, &code, 0);
}

void ble_start_pairing() { g_pairing_req = true; }
bool ble_pairing_active() { return g_acquire_until != 0 && g_acquire_is_pairing; }
void ble_forget_all() { g_forget_req = true; }

bool ble_role_connected(int node) {
  return node >= 0 && node < NODE_COUNT && g_slot[node].connected;
}

uint32_t ble_connected_count() {
  uint32_t n = 0;
  for (auto& s : g_slot) n += s.connected ? 1 : 0;
  return n;
}

void ble_print_status(Print& out) {
  uint32_t now = millis();
  out.printf("ble: %u/%d linked%s\n", (unsigned)ble_connected_count(), NODE_COUNT,
             g_acquire_until ? (g_acquire_is_pairing ? ", PAIRING" : ", first-boot scan") : "");
  for (int i = 0; i < NODE_COUNT; i++) {
    const Slot& s = g_slot[i];
    NodeStats st = ingest_node_stats(i);
    out.printf("  %-8s %-17s %-12s", node_name(i), s.remembered ? s.addr.toString().c_str() : "(none)",
               s.connected ? "connected" : "-");
    if (st.last_ms) {
      out.printf(" last %5lu ms  pkts %lu gaps %lu", (unsigned long)(now - st.last_ms),
                 (unsigned long)st.packets, (unsigned long)st.gaps);
      if (st.battery_pct <= 100) out.printf("  batt %u%%", st.battery_pct);
      if (st.flags) out.printf("  ERR 0x%02X", st.flags);
    }
    out.println();
  }
}
