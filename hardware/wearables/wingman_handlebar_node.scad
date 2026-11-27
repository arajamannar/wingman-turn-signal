// SPDX-License-Identifier: CERN-OHL-P-2.0
// Wingman handlebar node v1: XIAO nRF52840, MPR121 grip-pad sensor, DRV2605L haptic driver,
// 10 mm ERM coin motor, 300 mAh LiPo (502030) and two 6 mm IP67 thumb switches, clamped to the
// flat bar inboard of the left grip with a split clamp and 2 x M3 screws.
// Units: millimetres.
// Model axes, as mounted: +X = along the bar toward the stem (the rider's right),
//   +Y = forward, +Z = up. The bar axis is the X axis at y = 0, z = z_c.
// v1 is functional and printable but not weatherproof; sealing is tracked for v2 in GitHub issue #1.
//
// Layout: the three boards lie on the floor (XIAO at the inboard rear with USB-C facing the rider,
// MPR121 front-outboard, DRV2605L rear-outboard), the LiPo lies on top of them on foam tape,
// the thumb switches hang from the lid at the outboard rear, and the coin motor sits in a pocket
// in the floor right above the bar with 1.6 mm of plastic between it and the bar.
//
// part = "base"      shell + upper clamp half.
//                    Print standing on the clamp split face (the flat face at the bar axis), no supports:
//                    the keel under the shell is 45 deg or steeper, the bar bore has a flat top bridge,
//                    the corner screw bosses have 45 deg undersides.
// part = "lid"       lid with switch sockets. Print top face down on the bed, no supports.
// part = "cap"       lower clamp half. Print split face down on the bed, no supports
//                    (the bore has a flat bridge at the bar's lowest line).
// part = "assembly"  closed node on a bar, for viewing
// part = "fit"       lid off, shells cut on y = 0, electronics whole, for viewing
// part = "section"   cut across the bar at x = 0: clamp, bar, coin motor
// part = "check"     intersection of items a and b    (empty result = no collision)
// part = "outside"   item a minus the cavity           (empty result = item is inside)
part = "assembly";
bar_d = 22.2;     // 22.2 mm flat bar; 31.8 for an oversize bar
a = "";
b = "";
$fn = 48;

// ---------------- fit and shell
tol = 0.25;       // FDM clearance per side around each component
wall = 2.0;
floor_t = 2.0;
lid_t = 2.0;
r_out = 2.5;      // plan-view corner radius outside; cavity corners concentric (0.5)

// ---------------- components (conservative envelopes)
xiao = [17.8, 21.0, 4.5];   // XIAO nRF52840 turned so its long edge runs fore-aft; USB-C toward the rider (-Y)
xiao_pcb = 1.2;
usb_w = 9.0;
usb_h = 3.3;
usb_out = 1.0;
mpr = [26, 20, 4];          // Adafruit 1982 MPR121 breakout; size not published, conservative envelope
drv = [26, 18, 4.6];        // Adafruit 2305 DRV2605L breakout, product page 25.8 x 17.8 x 4.6
batt = [31, 21, 5.5];       // 300 mAh 502030 LiPo with protection board
motor_d = 10;               // 10 mm ERM coin motor (Adafruit 1201: 10 x 2.7)
motor_h = 3.0;
sw_body = 6.0;              // 6 x 6 mm IP67 tactile switch
sw_body_h = 3.5;
sw_plunger_d = 3.5;
sw_plunger_h = 1.5;         // 5.0 mm overall with the plunger
sw_legs = [7.6, 6.6, 2.5];  // legs, solder joints and wire ends under the body
tape = 0.3;                 // foam tape under the boards
foam = 0.4;                 // foam tape between the boards and the cell

// ---------------- derived layout
cav_l = tol + mpr[0] + 0.5 + xiao[0] + tol;     // 44.8 along the bar
cav_w = tol + drv[1] + 0.5 + mpr[1] + tol;       // 39.0 fore-aft
rc = r_out - wall;
L = cav_l + 2 * wall;
W = cav_w + 2 * wall;
z1 = tape;                                       // underside of the boards (floor top is z = 0)
lvl1_top = z1 + max(xiao[2], mpr[2], drv[2]);
z_batt = lvl1_top + foam;
z_lid = z_batt + batt[2] + 0.3;                  // lid underside = top of the walls
z_top = z_lid + lid_t;

xiao_pos = [cav_l / 2 - tol - xiao[0], -cav_w / 2 + tol, z1];
drv_pos  = [-cav_l / 2 + tol, -cav_w / 2 + tol, z1];
mpr_pos  = [-cav_l / 2 + tol, cav_w / 2 - tol - mpr[1], z1];
batt_pos = [-cav_l / 2 + 3.8, cav_w / 2 - tol - batt[1], z_batt];
usb_x = xiao_pos[0] + xiao[0] / 2;
z_usb = z1 + xiao_pcb + usb_h / 2;
usb_relief = 0.6;

// thumb switches: outboard = left turn, inboard = right turn
sw_pos = [[-14.5, -13.0], [-3.0, -13.0]];
sw_pocket = 1.0;             // body sits 1 mm up into the lid so the plunger stands 0.5 mm proud
sw_sock_wall = 1.2;
sw_sock_in = sw_body + 0.3;
z_sw_top = z_lid + sw_pocket;
z_sw_bot = z_sw_top - sw_body_h;

// lid screws: 4 x M2 into corner bosses that hang from the walls above the boards
boss_r = 2.8;
boss_c = [for (sx = [-1, 1], sy = [-1, 1]) [sx * (cav_l / 2 - 0.5), sy * (cav_w / 2 - 0.5)]];
z_boss_apex = lvl1_top + tol + 0.05;

// grip cables: thin shielded cable, left one out the outboard end, right one out the inboard end
cable_d = 3.0;
cable_l = [-L / 2, 8];
cable_r = [L / 2, -8];
z_cable = 7.6;

// ---------------- clamp
r_bar = bar_d / 2;
skin = 1.6;                           // plastic between the coin motor and the bar
z_pocket = -(motor_h + tol);
z_bar_top = z_pocket - skin;
z_c = z_bar_top - r_bar;              // bar axis height
split = 0.5;                          // each clamp half stops this far short of the bar axis
clamp_w = 22;                         // clamp width along the bar
ys = r_bar + 3.6;                     // M3 screw offset fore and aft of the bar
clamp_d = 2 * (ys + 3.6);
insert_d = 4.0;                       // M3 heat-set insert (OD 4.6 x 5.7) hole
insert_depth = 7;
shim = 0.5;                           // the cap bore is this much larger for a rubber strip

// ---------------- 2D helpers
module rrect(l, w, r) offset(r = r) square([l - 2 * r, w - 2 * r], center = true);
module outline(inset = 0) rrect(L - 2 * inset, W - 2 * inset, r_out - inset);
module cav2d(inset = 0) rrect(cav_l - 2 * inset, cav_w - 2 * inset, max(rc - inset, 0.01));
// bore with a flat top: circle below the 45 deg points, 45 deg flanks, flat bridge tangent to the bar top
module bore2d(r) union() {
    circle(r = r, $fn = 96);
    polygon([[-r * 0.7071, r * 0.7071], [r * 0.7071, r * 0.7071], [r * 0.4142, r], [-r * 0.4142, r]]);
}
// 2D (u, v) -> (y, z), extruded along x
module along_x(len) rotate([90, 0, 90]) linear_extrude(len, center = true) children();

// ---------------- base
module housing_body() hull() {
    translate([0, 0, -floor_t]) linear_extrude(0.01) outline(1.5);
    translate([0, 0, -floor_t + 1.5]) linear_extrude(z_lid + floor_t - 1.5) outline();
}

module keel() hull() {
    translate([-clamp_w / 2, -clamp_d / 2, z_c + split]) cube([clamp_w, clamp_d, 0.01]);
    translate([0, 0, -floor_t - 0.01]) linear_extrude(0.01) outline(1.5);
}

module corner_bosses() intersection() {
    linear_extrude(z_lid) cav2d();
    for (c = boss_c) translate([c[0], c[1], 0]) {
        translate([0, 0, z_boss_apex]) cylinder(r1 = 0, r2 = boss_r, h = boss_r);
        translate([0, 0, z_boss_apex + boss_r]) cylinder(r = boss_r, h = z_lid - z_boss_apex - boss_r);
    }
}

module usb_cut() {
    translate([usb_x - usb_w / 2 - 0.35, -cav_w / 2 - wall - 1, z_usb - usb_h / 2 - 0.35])
        cube([usb_w + 0.7, wall + 1.5, usb_h + 0.7]);
    translate([usb_x - 5.75, -W / 2 - 1, z_usb - 3.25]) cube([11.5, 1 + usb_relief, 6.5]);
}

module cable_cuts() for (c = [cable_l, cable_r])
    translate([c[0] - 5, c[1] - cable_d / 2 - 0.2, z_cable]) cube([10, cable_d + 0.4, 20]);

module motor_pocket() {
    translate([0, 0, z_pocket]) cylinder(d = motor_d + 0.6, h = -z_pocket + 0.01);
    // groove for the motor leads toward the DRV2605L
    translate([-0.7, -9, -1.0]) cube([1.4, 9, 1.01]);
}

module base() difference() {
    union() {
        housing_body();
        keel();
    }
    // cavity, keeping the corner bosses
    difference() {
        linear_extrude(z_lid + 1) cav2d();
        corner_bosses();
    }
    for (c = boss_c) translate([c[0], c[1], z_lid - 6.5]) cylinder(d = 1.6, h = 7);   // M2 pilots
    usb_cut();
    cable_cuts();
    motor_pocket();
    translate([0, 0, z_c]) along_x(200) bore2d(r_bar);
    // the clamp stops short of the bar axis
    translate([-100, -100, z_c + split - 100]) cube([200, 200, 100]);
    for (s = [-1, 1]) translate([0, s * ys, z_c + split - 0.01]) cylinder(d = insert_d, h = insert_depth);
}

// ---------------- lid
module arrow2d() polygon([[-3, -0.8], [0.5, -0.8], [0.5, -2.2], [3.5, 0], [0.5, 2.2], [0.5, 0.8], [-3, 0.8]]);

module lid() difference() {
    union() {
        hull() {
            translate([0, 0, z_lid]) linear_extrude(lid_t - 0.8) outline();
            translate([0, 0, z_top - 0.01]) linear_extrude(0.01) outline(0.8);
        }
        // switch sockets
        for (p = sw_pos) translate([p[0], p[1], z_sw_bot])
            linear_extrude(z_lid - z_sw_bot + 0.01) square(sw_sock_in + 2 * sw_sock_wall, center = true);
    }
    for (p = sw_pos) translate([p[0], p[1], 0]) {
        translate([0, 0, z_sw_bot - 0.01]) linear_extrude(z_sw_top - z_sw_bot + 0.01) square(sw_sock_in, center = true);
        cylinder(d = sw_plunger_d + 0.5, h = z_top + 1);
    }
    // turn arrows beside the buttons, 0.4 mm deep
    translate([sw_pos[0][0], sw_pos[0][1] + 7.5, z_top - 0.4]) linear_extrude(1) mirror([1, 0]) arrow2d();
    translate([sw_pos[1][0], sw_pos[1][1] + 7.5, z_top - 0.4]) linear_extrude(1) arrow2d();
    // M2 countersunk screws
    for (c = boss_c) translate([c[0], c[1], z_lid - 1]) {
        cylinder(d = 2.4, h = lid_t + 2);
        translate([0, 0, lid_t + 1 - 0.9]) cylinder(d1 = 2.4, d2 = 4.2, h = 0.91);
    }
}

// ---------------- lower clamp half
module cap() difference() {
    intersection() {
        along_x(clamp_w) hull() {
            translate([0, z_c]) circle(r = r_bar + 4.0, $fn = 96);
            translate([-clamp_d / 2, z_c - split - 1]) square([clamp_d, 1]);
            for (s = [-1, 1]) translate([s * ys, z_c - split - 3]) circle(r = 3.6);
        }
        translate([-100, -100, z_c - split - 100]) cube([200, 200, 100]);
    }
    translate([0, 0, z_c]) along_x(clamp_w + 2) mirror([0, 1]) bore2d(r_bar + shim);
    for (s = [-1, 1]) translate([0, s * ys, 0]) {
        translate([0, 0, z_c - 50]) cylinder(d = 3.4, h = 60);
        translate([0, 0, z_c - 50]) cylinder(d = 6.2, h = 50 - split - 5);   // counterbore, 5 mm of plastic left
    }
}

// ---------------- component envelopes
module xiao_env() {
    translate(xiao_pos) cube(xiao);
    translate([usb_x - usb_w / 2, xiao_pos[1] - usb_out, z1 + xiao_pcb]) cube([usb_w, usb_out + 0.01, usb_h]);
}
module mpr_env() translate(mpr_pos) cube(mpr);
module drv_env() translate(drv_pos) cube(drv);
module batt_env() translate(batt_pos) cube(batt);
module motor_env() translate([0, 0, z_pocket + 0.05]) cylinder(d = motor_d, h = motor_h);
module switch_env(i) translate([sw_pos[i][0], sw_pos[i][1], 0]) {
    translate([0, 0, z_sw_bot + (z_sw_top - z_sw_bot) / 2]) cube([sw_body, sw_body, sw_body_h], center = true);
    translate([0, 0, z_sw_top - 0.01]) cylinder(d = sw_plunger_d, h = sw_plunger_h + 0.01);
    translate([0, 0, z_sw_bot - 0.05 - sw_legs[2] / 2]) cube(sw_legs, center = true);
}
module bar(d = bar_d, len = 140) translate([0, 0, z_c]) rotate([0, 90, 0]) cylinder(d = d, h = len, center = true, $fn = 96);
// M3 x 12 socket head from below, into heat-set inserts
module clamp_screws() for (s = [-1, 1]) translate([0, s * ys, z_c - split - 5]) {
    cylinder(d = 3.0, h = 12);
    translate([0, 0, -3]) cylinder(d = 5.5, h = 3);
}
// M2 x 6 countersunk lid screws
module lid_screws() for (c = boss_c) translate([c[0], c[1], z_top - 6]) {
    cylinder(d = 2.0, h = 6);
    translate([0, 0, 6 - 0.9]) cylinder(d1 = 2.0, d2 = 3.8, h = 0.9);
}

module cavity_space() {
    linear_extrude(z_lid + 0.01) cav2d();
    usb_cut();
    motor_pocket();
    for (p = sw_pos) translate([p[0], p[1], 0]) {
        translate([0, 0, z_lid]) linear_extrude(sw_pocket + 0.01) square(sw_sock_in, center = true);
        cylinder(d = sw_plunger_d + 0.5, h = z_top + 3);
    }
}

module item(n) {
    if (n == "base") base();
    else if (n == "lid") translate([0, 0, 0.02]) lid();   // lifted 0.02 so the seating face does not count as overlap
    else if (n == "cap") cap();
    else if (n == "bar") bar(bar_d - 0.04);              // 0.02 under size so the contact faces do not count as overlap
    else if (n == "xiao") xiao_env();
    else if (n == "mpr") mpr_env();
    else if (n == "drv") drv_env();
    else if (n == "batt") batt_env();
    else if (n == "motor") motor_env();
    else if (n == "swL") switch_env(0);
    else if (n == "swR") switch_env(1);
    else if (n == "m3") clamp_screws();
    else if (n == "m2") lid_screws();
    else assert(false, str("unknown item: ", n));
}

module parts() {
    color("#202020") xiao_env();
    color("#2f6fd0") mpr_env();
    color("#d0402c") drv_env();
    color("#e0b020") batt_env();
    color("#c0c0c0") motor_env();
    color("#f0f0f0") { switch_env(0); switch_env(1); }
}

module cut(axis = "y") difference() {
    children();
    if (axis == "y") translate([-40, 0, -50]) cube([80, 40, 80]);
    else translate([0, -40, -50]) cube([40, 80, 80]);
}

if (part == "base") base();
else if (part == "lid") lid();
else if (part == "cap") cap();
else if (part == "parts") parts();
else if (part == "check") intersection() { item(a); item(b); }
else if (part == "outside") difference() { item(a); cavity_space(); }
else if (part == "assembly") {
    color("#2b3038") base();
    color("#4a5260") lid();
    color("#3a3f48") cap();
    color("#9aa0a8") bar(bar_d, 80);
    color("#d8d8d8") { clamp_screws(); lid_screws(); }
    color("#f0f0f0") for (i = [0, 1]) translate([sw_pos[i][0], sw_pos[i][1], z_sw_top]) cylinder(d = sw_plunger_d, h = sw_plunger_h);
}
else if (part == "fit") {
    parts();
    color("#5b6572") cut("y") base();
    color("#3a3f48") cut("y") cap();
    color("#9aa0a8", 0.5) bar(bar_d, 80);
    color("#8090a0", 0.35) translate([0, 0, 25]) lid();
}
else if (part == "section") {
    // shells and bar cut at x = 0 (x > 0 removed), view from +X along the bar
    color("#5b6572") cut("x") base();
    color("#3a3f48") cut("x") cap();
    color("#9aa0a8") cut("x") bar(bar_d, 70);
    color("#c0c0c0") motor_env();
    color("#d8d8d8") clamp_screws();
}
