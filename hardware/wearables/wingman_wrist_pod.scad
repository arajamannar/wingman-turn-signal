// SPDX-License-Identifier: CERN-OHL-P-2.0
// Wingman wrist pod v1: holds a Seeed XIAO nRF52840 Sense above a 150 mAh LiPo.
// Two are needed; left and right pods are identical.
// Units: millimetres.
// Model axes, as worn on the back of the wrist:
//   +X = toward the fingers (the USB-C end), +Z = away from the skin (lid and LED side),
//   +Y = completes a right-handed frame.
// v1 is functional and printable but not weatherproof; sealing is tracked for v2 in GitHub issue #1.
//
// part = "base"      floor, walls, strap slots, USB-C opening.
//                    Print floor down on the bed, no supports (the underside profile stays within 45 deg).
// part = "lid"       flat lid with LED window, orientation arrow and the screw block.
//                    Print top face down on the bed, no supports.
// part = "assembly"  closed pod with electronics, for viewing
// part = "fit"       cut-away (half removed at y > 0) with the electronics, for viewing
// part = "parts"     electronics envelopes only
// part = "check"     intersection of items a and b    (empty result = no collision)
// part = "outside"   item a minus the cavity           (empty result = item is inside)
// check_fit.sh runs every pair.
//
// strap = "slot"      two 21 x 2.6 mm slots for a 20 mm hook-and-loop or NATO-style strap
//         "springbar" lugs for standard 20 mm spring bars (1.1 mm pin holes) and any 20 mm watch strap
//         "none"      plain sides (used by the helmet clip)
part = "assembly";
strap = "slot";
a = "";
b = "";
pod_main = true;   // helmet_clip.scad includes this file and sets this to false
$fn = 48;

// ---------------- fit and shell
tol = 0.25;       // FDM clearance per side around each component
wall = 1.8;       // side and end walls
floor_t = 2.0;
lid_t = 1.6;
r_out = 2.4;      // plan-view corner radius outside; the cavity corners are concentric (0.6)

// ---------------- components (conservative envelopes)
// Seeed XIAO nRF52840 Sense: 21.0 x 17.8 board, 1.2 mm PCB, 4.5 mm overall with the USB-C receptacle
xiao_l = 21.0;
xiao_w = 17.8;
xiao_pcb = 1.2;
xiao_h = 4.5;
usb_w = 9.0;      // USB-C receptacle shell width
usb_h = 3.3;      // receptacle height above the PCB
usb_out = 1.0;    // receptacle front overhangs the board edge by this much
led_from_edge = 2.6;   // the RGB and charge LEDs sit beside the receptacle, about this far in from the USB edge
led_slot = [2.4, 14];  // lid window (x by y); spans both sides of the receptacle
// 150 mAh LiPo including protection board and wires
batt = [30, 17, 4.5];
tape = 0.3;       // double-sided foam tape between the cell and the XIAO underside

// ---------------- derived layout
cav_l = batt[0] + 2 * tol;                    // 30.5
cav_w = max(xiao_w, batt[1]) + 2 * tol;       // 18.3
z_batt = 0.1;                                 // the cell lies on the floor (0.1 keeps the check from seeing touching faces)
z_xiao = z_batt + batt[2] + tape;             // XIAO underside
cav_h = z_xiao + xiao_h + tol;                // lid underside
z_top = cav_h + lid_t;
L = cav_l + 2 * wall;                         // 34.1 along the forearm
W = cav_w + 2 * wall;                         // 21.9 across the wrist
rc = r_out - wall;                            // cavity corner radius
xiao_x1 = cav_l / 2 - tol;                    // USB edge of the board
xiao_x0 = xiao_x1 - xiao_l;
z_usb = z_xiao + xiao_pcb + usb_h / 2;        // receptacle centre height
usb_relief = 0.6;                             // shallow pocket so the plug overmould reaches the receptacle

// lid screw block (hangs from the lid into the free space above the cell at the elbow end)
blk_l = 5.5;
blk_z0 = z_batt + batt[2] + tol;
screw_y = 5.0;
screw_z = (blk_z0 + cav_h) / 2;

// strap slots
slot_len = 21.0;
slot_w = 2.6;
bar_t = 2.0;
post = 2.0;
loop_top = 3.0;
// spring-bar lugs
lug_gap = 20.4;
lug_t = 2.4;
lug_reach = 5.4;
pin_d = 1.1;
pin_y = W / 2 + 3.4;
pin_z = 0.6;

// ---------------- 2D helpers
module rrect(l, w, r) offset(r = r) square([l - 2 * r, w - 2 * r], center = true);
module outline(inset = 0) rrect(L - 2 * inset, W - 2 * inset, r_out - inset);
module cav2d(inset = 0) rrect(cav_l - 2 * inset, cav_w - 2 * inset, max(rc - inset, 0.01));

// underside profile [inset, z]: each step is 45 deg or steeper, so it prints without supports
profile = [[1.5, -floor_t], [0.6, -floor_t + 0.9], [0.15, -floor_t + 1.6], [0, -floor_t + 2.4]];

module body(h = cav_h) hull() {
    for (p = profile) translate([0, 0, p[1]]) linear_extrude(0.01) outline(p[0]);
    translate([0, 0, h - 0.01]) linear_extrude(0.01) outline();
}

module cavity_space() {
    translate([0, 0, 0]) linear_extrude(cav_h + 0.01) cav2d();
    usb_cut();
}

module usb_cut() {
    // opening for the plug shell
    translate([cav_l / 2 - 0.5, -usb_w / 2 - 0.35, z_usb - usb_h / 2 - 0.35])
        cube([wall + 1.5, usb_w + 0.7, usb_h + 0.7]);
    // relief for the plug overmould, open through the top edge
    translate([L / 2 - usb_relief, -5.75, z_usb - 3.25]) cube([usb_relief + 1, 11.5, 20]);
}

module strap_features() {
    if (strap == "slot") for (s = [-1, 1]) mirror([0, s < 0 ? 1 : 0, 0]) difference() {
        hull() {
            translate([0, 0, -floor_t]) linear_extrude(0.01) offset(delta = -1)
                translate([-(slot_len / 2 + post), W / 2 - 1]) square([slot_len + 2 * post, 1 + slot_w + bar_t]);
            translate([0, 0, -floor_t + 1]) linear_extrude(loop_top + floor_t - 1.5)
                translate([-(slot_len / 2 + post), W / 2 - 1]) square([slot_len + 2 * post, 1 + slot_w + bar_t]);
            translate([0, 0, loop_top - 0.01]) linear_extrude(0.01) offset(delta = -0.5)
                translate([-(slot_len / 2 + post), W / 2 - 1]) square([slot_len + 2 * post, 1 + slot_w + bar_t]);
        }
        translate([-slot_len / 2, W / 2, -floor_t - 1]) cube([slot_len, slot_w, loop_top + floor_t + 2]);
    }
    if (strap == "springbar") for (s = [-1, 1]) mirror([0, s < 0 ? 1 : 0, 0])
        for (x = [-1, 1]) translate([x * (lug_gap / 2 + lug_t / 2), 0, 0]) difference() {
            hull() {
                translate([-lug_t / 2, W / 2 - 1, -floor_t + 1]) cube([lug_t, 1, loop_top + 0.5 + floor_t - 1]);
                translate([-lug_t / 2, W / 2 - 1, -floor_t]) cube([lug_t, 0.5, 0.01]);
                translate([0, pin_y, pin_z]) rotate([0, 90, 0]) cylinder(d = 3.6, h = lug_t, center = true);
            }
            translate([0, pin_y, pin_z]) rotate([0, 90, 0]) cylinder(d = pin_d, h = lug_t + 2, center = true);
        }
}

module screw_holes() {
    for (s = [-1, 1]) translate([-L / 2, s * screw_y, screw_z]) rotate([0, 90, 0]) {
        translate([0, 0, -1]) cylinder(d = 2.4, h = wall + 2);            // M2 clearance
        translate([0, 0, -0.01]) cylinder(d1 = 4.2, d2 = 2.4, h = 0.9);   // countersink for M2 DIN 965
    }
}

module base() difference() {
    union() {
        body();
        strap_features();
    }
    translate([0, 0, 0]) linear_extrude(cav_h + 1) cav2d();
    usb_cut();
    screw_holes();
}

// arrow on the lid points toward the USB-C end (toward the fingers on the wrist, down on the helmet)
module arrow2d() polygon([[-5, -1], [1, -1], [1, -2.6], [5, 0], [1, 2.6], [1, 1], [-5, 1]]);

module lid() difference() {
    union() {
        hull() {
            translate([0, 0, cav_h]) linear_extrude(lid_t - 0.6) outline();
            translate([0, 0, z_top - 0.01]) linear_extrude(0.01) outline(0.6);
        }
        // screw block hanging into the free space above the cell at the elbow end
        intersection() {
            translate([0, 0, blk_z0]) linear_extrude(cav_h - blk_z0 + 0.01) cav2d(0.1);
            translate([-cav_l / 2 + 0.1, -cav_w / 2, blk_z0]) cube([blk_l - 0.1, cav_w, cav_h - blk_z0 + 0.01]);
        }
    }
    // M2 pilot holes, 1.6 mm, 5 mm deep from the end wall
    for (s = [-1, 1]) translate([-cav_l / 2 - 0.01, s * screw_y, screw_z]) rotate([0, 90, 0]) cylinder(d = 1.6, h = 5);
    // LED window
    translate([xiao_x1 - led_from_edge, 0, cav_h - 1]) linear_extrude(lid_t + 2) square(led_slot, center = true);
    // orientation arrow, 0.4 mm deep
    translate([-3, 0, z_top - 0.4]) linear_extrude(1) arrow2d();
    usb_cut();
}

// ---------------- component envelopes
module xiao() {
    translate([xiao_x0, -xiao_w / 2, z_xiao]) cube([xiao_l, xiao_w, xiao_h]);
    translate([xiao_x1 - 0.01, -usb_w / 2, z_xiao + xiao_pcb]) cube([usb_out + 0.01, usb_w, usb_h]);
}
module battery() translate([-batt[0] / 2, -batt[1] / 2, z_batt]) cube(batt);
// M2 x 6 countersunk screws, head flush with the end wall
module screws() for (s = [-1, 1]) translate([-L / 2, s * screw_y, screw_z]) rotate([0, 90, 0]) {
    cylinder(d1 = 3.8, d2 = 2.0, h = 0.9);
    cylinder(d = 2.0, h = 6);
}

module pod_item(n) {
    if (n == "base") base();
    else if (n == "lid") translate([0, 0, 0.02]) lid();   // lifted 0.02 so the designed seating face does not count as overlap
    else if (n == "xiao") xiao();
    else if (n == "batt") battery();
    else if (n == "screws") screws();
    else assert(false, str("unknown item: ", n));
}

// keep only y < cut_y (section view)
module cutaway(cut = false, cut_y = 0) {
    if (cut) difference() { children(); translate([-40, cut_y, -30]) cube([80, 40, 60]); }
    else children();
}

module pod_parts(cut = false) {
    color("#202020") cutaway(cut) xiao();
    color("#c0c0c0") cutaway(cut) translate([xiao_x1, -usb_w / 2, z_xiao + xiao_pcb]) cube([usb_out, usb_w, usb_h]);
    color("#3d7be0") cutaway(cut) battery();
    color("#d8d8d8") cutaway(cut) screws();
}

module pod_dispatch() {
    if (part == "base") base();
    else if (part == "lid") lid();
    else if (part == "parts") pod_parts();
    else if (part == "check") intersection() { pod_item(a); pod_item(b); }
    else if (part == "outside") difference() { pod_item(a); cavity_space(); }
    else if (part == "assembly") {
        color("#2b3038") base();
        color("#4a5260") lid();
        pod_parts();
    }
    else if (part == "fit") {
        // shells cut on the long axis (y > 0 removed), electronics whole; view from +Y
        pod_parts();
        color("#5b6572") cutaway(true) base();
        color("#8090a0") cutaway(true) lid();
    }
}

if (pod_main) pod_dispatch();
