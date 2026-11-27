// SPDX-License-Identifier: CERN-OHL-P-2.0
// Wingman helmet clip v1: the wrist-pod electronics (XIAO nRF52840 Sense + 150 mAh LiPo) in a shell
// with a spring jaw that clips onto a helmet chin strap, 15-25 mm webbing, without tools.
// Units: millimetres. Shares the pod geometry (cavity, lid, screws) with wingman_wrist_pod.scad;
// the lid is the same part as the wrist-pod lid.
// Model axes, as worn on the LEFT helmet strap:
//   +X = down (USB-C end toward the chin buckle), +Z = away from the cheek (lid and LED side),
//   +Y = toward the back of the head. The jaw opens toward +Y, so the strap slides in from behind.
// v1 is functional and printable but not weatherproof; sealing is tracked for v2 in GitHub issue #1.
//
// part = "base"      pod shell with the spring jaw.
//                    Print standing on its -X end face (the top end when worn), no supports:
//                    the jaw and tongue are then vertical walls and the tongue flexes along its layers.
// part = "lid"       same as the wrist-pod lid. Print top face down, no supports.
// part = "assembly"  closed clip with electronics and a 25 mm strap, for viewing
// part = "fit"       cut-away with electronics, for viewing
// part = "check"     intersection of items a and b    (empty result = no collision)
// part = "outside"   item a minus the cavity           (empty result = item is inside)
include <wingman_wrist_pod.scad>
pod_main = false;   // keep the wrist-pod dispatcher quiet
strap = "none";
part = "assembly";
a = "";
b = "";

// ---------------- strap jaw
web_max = 25;       // widest webbing the jaw takes
web_t = 1.5;        // typical helmet webbing thickness (for the assembly view)
gap0 = 0.8;         // jaw gap at rest; 1-2 mm webbing opens the tongue 0.2-1.2 mm
tongue_t = 2.0;
root_t = 2.4;
reach = 28.5;       // from the root to the tongue tip
bump_h = 0.4;       // retention bump near the tip, leaves a 0.4 mm gap
jaw_t = 2.0;        // fixed jaw that extends the floor past the +Y side

z_clamp = -floor_t;                  // underside of the floor = fixed clamping face
z_tongue = z_clamp - gap0 - tongue_t;
y_root = -W / 2 + 1.5;               // inner face of the root
y_tip = y_root + reach;

// YZ profile of the jaw, extruded along X over the full pod length
module jaw2d() {
    difference() {
        union() {
            // root
            translate([y_root - root_t, z_tongue]) square([root_t, -z_tongue - floor_t + 1.6]);
            // tongue with lead-in chamfer at the tip
            polygon([[y_root - 0.01, z_tongue], [y_tip, z_tongue], [y_tip, z_tongue + 0.8],
                     [y_tip - 1.2, z_tongue + tongue_t], [y_root - 0.01, z_tongue + tongue_t]]);
            // retention bump (45 deg flanks)
            translate([y_tip - 3.2, z_tongue + tongue_t - 0.01])
                polygon([[0, 0], [bump_h, bump_h], [1.0, bump_h], [1.0 + bump_h, 0]]);
            // fixed jaw beyond the +Y side, with a lead-in chamfer
            polygon([[W / 2 - 3, z_clamp], [y_tip - 0.8, z_clamp], [y_tip, z_clamp + 0.8],
                     [y_tip, z_clamp + jaw_t], [W / 2 - 3, z_clamp + jaw_t + 1.5]]);
            // flat floor underside between root and jaw
            translate([y_root - 0.01, z_clamp]) square([W / 2 - 3 - y_root + 0.02, 1.6]);
        }
        // round the bottom of the slot to spread the bending stress at the root
        translate([y_root, z_clamp - gap0 / 2]) circle(d = gap0, $fn = 24);
    }
}

module jaw() rotate([90, 0, 90]) translate([0, 0, -L / 2]) linear_extrude(L) jaw2d();

module helmet_base() union() {
    base();
    difference() {
        jaw();
        // keep the cavity, USB-C opening and screw holes clear
        translate([0, 0, 0]) linear_extrude(cav_h + 1) cav2d();
        usb_cut();
        screw_holes();
    }
}

// webbing at full width, thinner than the rest gap so only real interference shows up
module webbing(t = 0.6) translate([-30, y_root + 0.2, z_clamp - 0.1 - t]) cube([60, web_max, t]);

module item(n) {
    if (n == "base") helmet_base();
    else if (n == "web") webbing();
    else pod_item(n);
}

if (part == "base") helmet_base();
else if (part == "lid") lid();
else if (part == "parts") pod_parts();
else if (part == "check") intersection() { item(a); item(b); }
else if (part == "outside") difference() { item(a); cavity_space(); }
else if (part == "assembly") {
    color("#2b3038") helmet_base();
    color("#4a5260") lid();
    pod_parts();
    // 25 mm webbing (drawn thinner than real so it fits the tongue at rest; 1-2 mm webbing opens the tongue)
    color("#c43b3b", 0.7) translate([-28, y_root + 0.2, z_clamp - gap0 + 0.1]) cube([56, web_max, gap0 - 0.2]);
}
else if (part == "fit") {
    pod_parts();
    color("#5b6572") cutaway(true) helmet_base();
    color("#8090a0") cutaway(true) lid();
}
