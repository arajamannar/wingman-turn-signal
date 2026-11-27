// SPDX-License-Identifier: MIT
#include "logger.h"
#include <SPI.h>
#include <SD.h>
#include <atomic>
#include "config.h"

namespace {

QueueHandle_t g_q = nullptr;
File g_file;
char g_name[24] = "";
volatile bool g_active = false;
volatile bool g_stop_req = false;
SemaphoreHandle_t g_stopped = nullptr;
std::atomic<uint32_t> g_written{0}, g_dropped{0};
const char* g_note = "no card";

constexpr size_t kBuf = 4096;
char g_buf[kBuf];
size_t g_len = 0;

const char kHeader[] =
    "t_ms,valid,btn_l,btn_r,grip_l_touch,grip_r_touch,grip_l,grip_r,"
    "wl_ax,wl_ay,wl_az,wl_gx,wl_gy,wl_gz,"
    "wr_ax,wr_ay,wr_az,wr_gx,wr_gy,wr_gz,"
    "helmet_gz,head_yaw,chk_age_l,chk_age_r,"
    "lean,yaw_rate,acc_long,heading,"
    "p_none,p_left,p_right,p_other,"
    "signal,source,brake,gesture_mode,vbat\n";

int next_file_number() {
  int best = 0;
  File root = SD.open("/");
  if (!root) return 1;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    const char* n = f.name();
    if (n[0] == '/') n++;
    int num = 0;
    if (sscanf(n, "WM_%d.CSV", &num) == 1 || sscanf(n, "wm_%d.csv", &num) == 1) {
      if (num > best) best = num;
    }
    f.close();
  }
  root.close();
  return best + 1;
}

bool flush_buf() {
  if (g_len == 0) return true;
  size_t w = g_file.write(reinterpret_cast<const uint8_t*>(g_buf), g_len);
  bool ok = w == g_len;
  g_len = 0;
  return ok;
}

void format(const LogRecord& r) {
  const Frame& f = r.f;
  int n = snprintf(g_buf + g_len, kBuf - g_len,
      "%lu,%u,%u,%u,%u,%u,%u,%u,"
      "%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,"
      "%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,"
      "%.1f,%.1f,%.2f,%.2f,"
      "%.2f,%.2f,%.2f,%.1f,"
      "%.3f,%.3f,%.3f,%.3f,"
      "%u,%u,%u,%u,%.2f\n",
      (unsigned long)f.t_ms, f.valid,
      (f.buttons & WM_BTN_LEFT) ? 1 : 0, (f.buttons & WM_BTN_RIGHT) ? 1 : 0,
      (f.buttons & WM_GRIP_L_TOUCHED) ? 1 : 0, (f.buttons & WM_GRIP_R_TOUCHED) ? 1 : 0,
      f.grip_l, f.grip_r,
      f.wl[0], f.wl[1], f.wl[2], f.wl[3], f.wl[4], f.wl[5],
      f.wr[0], f.wr[1], f.wr[2], f.wr[3], f.wr[4], f.wr[5],
      f.helmet_gz, f.head_yaw, f.chk_age_l, f.chk_age_r,
      f.lean, f.yaw_rate, f.acc_long, f.heading,
      r.p[0], r.p[1], r.p[2], r.p[3],
      r.signal, r.source, r.brake, r.gesture_mode, r.vbat);
  if (n > 0 && (size_t)n < kBuf - g_len) g_len += n;
}

void logger_task(void*) {
  LogRecord r;
  uint32_t last_flush = millis();
  for (;;) {
    if (g_stop_req) break;
    if (xQueueReceive(g_q, &r, pdMS_TO_TICKS(100)) == pdTRUE) {
      if (kBuf - g_len < 400 && !flush_buf()) { g_note = "write failed (card removed?)"; break; }
      format(r);
      g_written++;
    }
    if (millis() - last_flush >= WM_LOG_FLUSH_MS) {
      if (!flush_buf()) { g_note = "write failed (card removed?)"; break; }
      g_file.flush();
      last_flush = millis();
    }
  }
  flush_buf();
  g_file.flush();
  g_file.close();
  g_active = false;
  if (!g_stop_req) Serial.printf("[log] stopped: %s\n", g_note);
  xSemaphoreGive(g_stopped);
  vTaskDelete(nullptr);
}

}  // namespace

void logger_begin() {
  SPI.begin(WM_PIN_SD_SCK, WM_PIN_SD_MISO, WM_PIN_SD_MOSI, WM_PIN_SD_CS);
  if (!SD.begin(WM_PIN_SD_CS, SPI, 20000000)) {
    g_note = "no card";
    Serial.println("[log] no microSD card: logging off");
    return;
  }
  if (!SD.exists(WM_LOG_ENABLE_FILE)) {
    g_note = "card without LOG_ENABLE";
    Serial.println("[log] microSD present but no LOG_ENABLE file: logging off");
    return;
  }
  int num = next_file_number();
  snprintf(g_name, sizeof(g_name), WM_LOG_PREFIX "%04d.CSV", num);
  g_file = SD.open(g_name, FILE_WRITE);
  if (!g_file) {
    g_note = "could not create file";
    Serial.printf("[log] could not create %s\n", g_name);
    return;
  }
  g_file.print(kHeader);
  g_file.flush();

  g_q = xQueueCreate(WM_LOG_QUEUE_LEN, sizeof(LogRecord));
  g_stopped = xSemaphoreCreateBinary();
  if (!g_q || !g_stopped) {
    g_file.close();
    g_note = "out of memory";
    return;
  }
  g_active = true;
  g_note = "logging";
  xTaskCreatePinnedToCore(logger_task, "logger", 6144, nullptr, 1, nullptr, WM_CORE_RADIO);
  Serial.printf("[log] logging to %s at %d Hz\n", g_name, WM_WINDOW_HZ);
}

void logger_push(const LogRecord& r) {
  if (!g_active) return;
  if (xQueueSend(g_q, &r, 0) != pdTRUE) g_dropped++;
}

void logger_stop() {
  if (!g_active) return;
  g_stop_req = true;
  xSemaphoreTake(g_stopped, pdMS_TO_TICKS(1000));
}

bool logger_active() { return g_active; }

void logger_print_status(Print& out) {
  out.printf("log: %s", g_note);
  if (g_name[0]) {
    out.printf(" %s, %lu rows, %lu dropped", g_name, (unsigned long)g_written.load(), (unsigned long)g_dropped.load());
  }
  out.println();
}
