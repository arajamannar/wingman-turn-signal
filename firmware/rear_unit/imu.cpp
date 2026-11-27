// SPDX-License-Identifier: MIT
#include "imu.h"
#include <Wire.h>
#include <Preferences.h>
#include <math.h>
#include "config.h"

namespace {

// --- LSM6DSOX registers ----------------------------------------------------
constexpr uint8_t REG_INT1_CTRL   = 0x0D;
constexpr uint8_t REG_WHO_AM_I    = 0x0F;
constexpr uint8_t REG_CTRL1_XL    = 0x10;
constexpr uint8_t REG_CTRL2_G     = 0x11;
constexpr uint8_t REG_CTRL3_C     = 0x12;
constexpr uint8_t REG_CTRL6_C     = 0x15;
constexpr uint8_t REG_CTRL9_XL    = 0x18;
constexpr uint8_t REG_WAKE_UP_SRC = 0x1B;
constexpr uint8_t REG_OUTX_L_G    = 0x22;   // gyro xyz then accel xyz, 12 bytes
constexpr uint8_t REG_TAP_CFG0    = 0x56;
constexpr uint8_t REG_TAP_CFG2    = 0x58;
constexpr uint8_t REG_WAKE_UP_THS = 0x5B;
constexpr uint8_t REG_WAKE_UP_DUR = 0x5C;
constexpr uint8_t REG_MD1_CFG     = 0x5E;
constexpr uint8_t WHO_AM_I_DSOX   = 0x6C;

constexpr float kG = 9.80665f;
constexpr float kAccScale = 0.122e-3f * kG;   // +-4 g: 0.122 mg/LSB -> m/s^2
constexpr float kGyrScale = 17.5e-3f;         // +-500 dps: 17.5 mdps/LSB -> deg/s
constexpr float kDeg = 180.0f / (float)M_PI;

// --- Mounting remap, checked at compile time --------------------------------
constexpr int remap_entry(int row, int col) {
  return row == 0 ? (col == WM_IMU_FWD_AXIS ? WM_IMU_FWD_SIGN : 0)
       : row == 1 ? (col == WM_IMU_LEFT_AXIS ? WM_IMU_LEFT_SIGN : 0)
                  : (col == WM_IMU_UP_AXIS ? WM_IMU_UP_SIGN : 0);
}
constexpr int remap_det() {
  return remap_entry(0, 0) * (remap_entry(1, 1) * remap_entry(2, 2) - remap_entry(1, 2) * remap_entry(2, 1))
       - remap_entry(0, 1) * (remap_entry(1, 0) * remap_entry(2, 2) - remap_entry(1, 2) * remap_entry(2, 0))
       + remap_entry(0, 2) * (remap_entry(1, 0) * remap_entry(2, 1) - remap_entry(1, 1) * remap_entry(2, 0));
}
static_assert(remap_det() == 1,
              "IMU axis remap in config.h must be a right-handed rotation (forward x left = up). "
              "A mirrored mapping makes the gyro and accelerometer disagree.");

struct Vec3 { float x, y, z; };

inline Vec3 remap(const float s[3]) {
  return { WM_IMU_FWD_SIGN * s[WM_IMU_FWD_AXIS],
           WM_IMU_LEFT_SIGN * s[WM_IMU_LEFT_AXIS],
           WM_IMU_UP_SIGN * s[WM_IMU_UP_AXIS] };
}

struct Mat3 {
  float m[9];
  Vec3 mul(const Vec3& v) const {
    return { m[0] * v.x + m[1] * v.y + m[2] * v.z,
             m[3] * v.x + m[4] * v.y + m[5] * v.z,
             m[6] * v.x + m[7] * v.y + m[8] * v.z };
  }
  static Mat3 identity() { return {{1, 0, 0, 0, 1, 0, 0, 0, 1}}; }
};

// Smallest rotation that turns unit vector u into +z (Rodrigues).
Mat3 align_to_up(Vec3 u) {
  // v = u x z, c = u . z
  float vx = u.y, vy = -u.x;   // vz = 0
  float c = u.z;
  if (c < -0.999f) return {{1, 0, 0, 0, -1, 0, 0, 0, -1}};   // upside down: flip about x
  float k = 1.0f / (1.0f + c);
  // R = I + [v]x + [v]x^2 * k, with v = (vx, vy, 0)
  return {{1 - vy * vy * k, vx * vy * k,     vy,
           vx * vy * k,     1 - vx * vx * k, -vx,
           -vy,             vx,              1 - (vx * vx + vy * vy) * k}};
}

uint8_t g_addr = 0;
Mat3 g_R = Mat3::identity();
Vec3 g_bias = {0, 0, 0};
FrameState g_st = {};
uint32_t g_last_us = 0;
float g_acc_lp = 0, g_slope = 0;
uint16_t g_read_errors = 0;
const char* g_cal_note = "not run";

bool wr(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(g_addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool rd(uint8_t reg, uint8_t* buf, size_t n) {
  Wire.beginTransmission(g_addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)g_addr, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

int probe(uint8_t addr) {
  g_addr = addr;
  uint8_t id = 0;
  return rd(REG_WHO_AM_I, &id, 1) ? id : -1;
}

bool configure_run_mode() {
  bool ok = wr(REG_CTRL3_C, 0x01);                 // software reset
  delay(15);
  ok &= wr(REG_CTRL3_C, 0x44);                     // BDU, register auto-increment
  ok &= wr(REG_CTRL9_XL, 0xE2);                    // I3C off (keeps the I2C address stable)
  ok &= wr(REG_CTRL1_XL, 0x48);                    // accel 104 Hz, +-4 g
  ok &= wr(REG_CTRL2_G, 0x44);                     // gyro 104 Hz, +-500 dps
  ok &= wr(REG_INT1_CTRL, 0x00);
  ok &= wr(REG_MD1_CFG, 0x00);
  ok &= wr(REG_TAP_CFG2, 0x00);
  uint8_t dummy;
  rd(REG_WAKE_UP_SRC, &dummy, 1);                  // clear a latched wake event from sleep
  return ok;
}

// Raw sample in the remapped body frame (before the calibration rotation).
bool read_remapped(Vec3& acc, Vec3& gyr) {
  uint8_t b[12];
  if (!rd(REG_OUTX_L_G, b, sizeof(b))) return false;
  float g[3], a[3];
  for (int i = 0; i < 3; i++) {
    g[i] = (int16_t)(b[2 * i] | (b[2 * i + 1] << 8)) * kGyrScale;
    a[i] = (int16_t)(b[6 + 2 * i] | (b[6 + 2 * i + 1] << 8)) * kAccScale;
  }
  acc = remap(a);
  gyr = remap(g);
  return true;
}

bool load_cal(Mat3& R, Vec3& bias) {
  Preferences p;
  if (!p.begin("wm_imu", true)) return false;
  bool ok = p.getBytesLength("R") == sizeof(R.m) && p.getBytesLength("bias") == sizeof(bias);
  if (ok) {
    p.getBytes("R", R.m, sizeof(R.m));
    p.getBytes("bias", &bias, sizeof(bias));
  }
  p.end();
  return ok;
}

void save_cal(const Mat3& R, const Vec3& bias) {
  Preferences p;
  if (!p.begin("wm_imu", false)) return;
  p.putBytes("R", R.m, sizeof(R.m));
  p.putBytes("bias", &bias, sizeof(bias));
  p.end();
}

// Hold still for WM_CAL_SECONDS: learn gyro bias and the gravity direction.
void calibrate() {
  Mat3 stored_R;
  Vec3 stored_bias;
  bool have_stored = load_cal(stored_R, stored_bias);

  const int n_target = (int)(WM_CAL_SECONDS * WM_IMU_RATE_HZ_LOCAL);
  for (int attempt = 1; attempt <= WM_CAL_ATTEMPTS; attempt++) {
    double sa[3] = {0}, sg[3] = {0}, sgg = 0, saa = 0;
    int n = 0;
    uint32_t next = micros();
    uint32_t t0 = millis();
    while (n < n_target && millis() - t0 < 2000 + (uint32_t)(WM_CAL_SECONDS * 1000)) {
      while ((int32_t)(micros() - next) < 0) { delayMicroseconds(200); }
      next += 1000000UL / WM_IMU_RATE_HZ_LOCAL;
      Vec3 a, g;
      if (!read_remapped(a, g)) continue;
      sa[0] += a.x; sa[1] += a.y; sa[2] += a.z;
      sg[0] += g.x; sg[1] += g.y; sg[2] += g.z;
      sgg += g.x * g.x + g.y * g.y + g.z * g.z;
      saa += a.x * a.x + a.y * a.y + a.z * a.z;
      n++;
    }
    if (n < n_target / 2) {
      Serial.println("[imu] calibration: too many read errors");
      break;
    }
    Vec3 ma = {(float)(sa[0] / n), (float)(sa[1] / n), (float)(sa[2] / n)};
    Vec3 mg = {(float)(sg[0] / n), (float)(sg[1] / n), (float)(sg[2] / n)};
    float gyro_var = (float)(sgg / n) - (mg.x * mg.x + mg.y * mg.y + mg.z * mg.z);
    float acc_var = (float)(saa / n) - (ma.x * ma.x + ma.y * ma.y + ma.z * ma.z);
    float gyro_std = sqrtf(fmaxf(gyro_var, 0));
    float acc_std = sqrtf(fmaxf(acc_var, 0));
    float amag = sqrtf(ma.x * ma.x + ma.y * ma.y + ma.z * ma.z);
    bool still = gyro_std < WM_CAL_MAX_GYRO_STD && acc_std < WM_CAL_MAX_ACC_STD &&
                 fabsf(amag - kG) < 1.5f;

    if (!still) {
      Serial.printf("[imu] calibration %d/%d: not still (gyro sd %.2f dps, accel sd %.2f)\n",
                    attempt, WM_CAL_ATTEMPTS, gyro_std, acc_std);
      continue;
    }

    g_bias = mg;
    Vec3 u = {ma.x / amag, ma.y / amag, ma.z / amag};
    float roll_deg = asinf(fmaxf(-1.0f, fminf(1.0f, u.y))) * kDeg;
    if (fabsf(roll_deg) > WM_CAL_MAX_ROLL_DEG) {
      if (have_stored) {
        g_R = stored_R;
        g_cal_note = "bias new, tilt from flash (bike not upright at boot)";
        Serial.printf("[imu] bike tilted %.1f deg sideways at boot: kept stored mounting angle\n", roll_deg);
        return;
      }
      // No stored mounting angle: correct the fore-aft tilt only.
      u.y = 0;
      float l = sqrtf(u.x * u.x + u.z * u.z);
      u.x /= l; u.z /= l;
      g_cal_note = "bias new, pitch only (bike not upright, nothing stored)";
      Serial.printf("[imu] bike tilted %.1f deg sideways at boot: corrected pitch only\n", roll_deg);
      g_R = align_to_up(u);
      return;
    }
    g_R = align_to_up(u);
    save_cal(g_R, g_bias);
    g_cal_note = "ok";
    Serial.printf("[imu] calibrated: mount pitch %.1f deg, roll %.1f deg, gyro bias %.2f %.2f %.2f dps\n",
                  atan2f(u.x, u.z) * kDeg, roll_deg, mg.x, mg.y, mg.z);
    return;
  }

  if (have_stored) {
    g_R = stored_R;
    g_bias = stored_bias;
    g_cal_note = "from flash (bike moving at boot)";
    Serial.println("[imu] bike moving at boot: using stored calibration");
  } else {
    g_cal_note = "none (bike moving at boot, nothing stored)";
    Serial.println("[imu] bike moving at boot and no stored calibration: lean may be offset");
  }
}

}  // namespace

bool imu_begin() {
  Wire.begin(WM_PIN_I2C_SDA, WM_PIN_I2C_SCL, WM_I2C_HZ);
  memset(&g_st, 0, sizeof(g_st));

  int id = probe(WM_IMU_ADDR_A);
  if (id < 0) id = probe(WM_IMU_ADDR_B);
  if (id < 0) {
    g_addr = 0;   // imu_update() and imu_arm_wakeup() become no-ops
    Serial.println("[imu] LSM6DSOX not found at 0x6A or 0x6B: lean, heading and brake light disabled");
    return false;
  }
  if (id != WHO_AM_I_DSOX) {
    Serial.printf("[imu] unexpected WHO_AM_I 0x%02X at 0x%02X, continuing as LSM6DSOX\n", id, g_addr);
  }
  if (!configure_run_mode()) {
    g_addr = 0;
    Serial.println("[imu] configuration failed");
    return false;
  }
  delay(100);   // gyro start-up
  Serial.printf("[imu] LSM6DSOX at 0x%02X, hold the bike upright and still for %.0f s\n",
                g_addr, WM_CAL_SECONDS);
  calibrate();

  g_st.ok = true;
  g_st.last_motion_ms = millis();
  g_last_us = micros();
  return true;
}

void imu_update() {
  if (!g_addr) return;
  Vec3 ar, gr;
  if (!read_remapped(ar, gr)) {
    if (++g_read_errors == 20) {
      g_st.ok = false;
      Serial.println("[imu] read errors: lean, heading and brake light disabled");
    }
    return;
  }
  if (!g_st.ok && g_read_errors >= 20) Serial.println("[imu] reading again");
  g_read_errors = 0;
  g_st.ok = true;

  uint32_t now_us = micros();
  float dt = (now_us - g_last_us) * 1e-6f;
  g_last_us = now_us;
  if (dt <= 0 || dt > 0.1f) dt = 1.0f / WM_IMU_RATE_HZ_LOCAL;

  Vec3 a = g_R.mul(ar);
  Vec3 w = g_R.mul({gr.x - g_bias.x, gr.y - g_bias.y, gr.z - g_bias.z});
  float amag = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);

  // Lean (roll about the forward axis, + = left). Positive rotation about +x
  // lifts the left side, so leaning left is -w.x.
  float lean = g_st.lean_deg - w.x * dt;
  float lean_acc = atan2f(-a.y, a.z) * kDeg;
  // In a coordinated turn the accelerometer points along the bike's own up
  // axis and reads ~0 lean, so only use it when going straight at steady speed.
  bool trust = fabsf(g_st.yaw_rate_dps) < WM_LEAN_GATE_YAW_DPS && fabsf(amag - kG) < WM_LEAN_GATE_ACC;
  if (trust) lean += (lean_acc - lean) * (dt / (WM_LEAN_TAU_S + dt));
  g_st.lean_deg = lean;

  // Yaw rate about world vertical: project the body rate onto "up" seen from the leaned frame.
  float lr = lean / kDeg;
  g_st.yaw_rate_dps = -w.y * sinf(lr) + w.z * cosf(lr);
  g_st.heading_deg += g_st.yaw_rate_dps * dt;

  // Longitudinal acceleration, low-passed, with a slow slope estimate removed.
  g_acc_lp += (a.x - g_acc_lp) * (dt / (WM_ACC_LP_TAU_S + dt));
  if (WM_SLOPE_TAU_S > 0 && fabsf(g_acc_lp - g_slope) < WM_SLOPE_FREEZE_MS2) {
    g_slope += (g_acc_lp - g_slope) * (dt / (WM_SLOPE_TAU_S + dt));
  }
  g_st.acc_long_ms2 = g_acc_lp - g_slope;

  float wmag = sqrtf(w.x * w.x + w.y * w.y + w.z * w.z);
  g_st.moving = wmag > WM_MOTION_GYRO_DPS || fabsf(amag - kG) > WM_MOTION_ACC_MS2;
  if (g_st.moving) g_st.last_motion_ms = millis();
}

const FrameState& imu_state() { return g_st; }

void imu_arm_wakeup() {
  if (!g_addr) return;
  wr(REG_CTRL2_G, 0x00);                          // gyro off
  wr(REG_CTRL1_XL, 0x28);                         // accel 26 Hz, +-4 g
  uint8_t c6 = 0;
  rd(REG_CTRL6_C, &c6, 1);
  wr(REG_CTRL6_C, c6 | 0x10);                     // XL_HM_MODE: low-power accel
  wr(REG_INT1_CTRL, 0x00);
  wr(REG_WAKE_UP_DUR, 0x00);
  wr(REG_WAKE_UP_THS, WM_WAKE_THS & 0x3F);        // 1 LSB = FS/64 = 62.5 mg
  wr(REG_TAP_CFG0, 0x41);                         // latched, cleared on reading WAKE_UP_SRC
  wr(REG_TAP_CFG2, 0x80);                         // INTERRUPTS_ENABLE
  wr(REG_MD1_CFG, 0x20);                          // wake-up event -> INT1
  delay(100);                                     // let the slope filter settle
  uint8_t dummy;
  rd(REG_WAKE_UP_SRC, &dummy, 1);                 // release INT1 before sleeping
}

void imu_print_status(Print& out) {
  out.printf("imu: %s addr 0x%02X cal %s | lean %+.1f deg  yaw %+.1f dps  heading %+.0f deg  acc %+.2f m/s2  %s\n",
             g_st.ok ? "ok" : "MISSING", g_addr, g_cal_note, g_st.lean_deg, g_st.yaw_rate_dps,
             g_st.heading_deg, g_st.acc_long_ms2, g_st.moving ? "moving" : "still");
}
