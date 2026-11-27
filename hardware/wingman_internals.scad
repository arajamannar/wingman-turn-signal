// Wingman rear unit — electronics fit check inside the approved housing.
// Every part is a conservative envelope (board + tallest component) of the item in bom.csv.
// Housing geometry comes from wingman_rear_unit.scad and is not changed here.
//
// part = "fit"      housing with the top cut away + all parts, for viewing
// part = "parts"    parts only
// part = "check"    intersection of items a and b   (empty result = no collision)
// part = "outside"  item a minus the housing cavity (empty result = item is inside)
// check_fit.sh runs every pair.
include <wingman_rear_unit.scad>
part = "fit";
a = "";
b = "";

pcb_t = 2.2;                         // 1.0 mm FR4 + 2020 LEDs
z_led = D - wall - 0.15 - pcb_t;     // LED boards sit just behind the front wall
proj_len = 22;                       // lens 5 + focal gap 10 + LED on 10 mm MCPCB 2 + bracket/driver 5
proj_body_d = 11;                    // 10 mm aspheric lens in a 0.5 mm wall tube

// --- LED carrier boards: one chevron-shaped PCB per window, brake bar, tail strip
module led_boards() {
    translate([0, 0, z_led]) linear_extrude(pcb_t) {
        for (x = chev_x) {
            translate([-x, chev_y]) offset(r = 1.0) chevron(dir = 1);
            translate([ x, chev_y]) offset(r = 1.0) chevron(dir = -1);
        }
        translate([0, chev_y]) square([30, 11], center = true);
        translate([0, -13]) square([80, 6], center = true);          // centre board: tail strip
        translate([0, -5.75]) square([16, 9.5], center = true);      // centre board: bridge to the brake bar
    }
}

// --- road projector: lens tube + amber LED on 10 mm MCPCB + aluminium bracket + AMC7135 driver,
//     on the bore axis, its front end trimmed parallel to the wall
module on_axis(s) translate([s * proj_x, proj_y, D]) rotate([0, s * proj_out, 0]) rotate([proj_down, 0, 0]) children();
// space the LED boards and their light path to the windows need
module led_keepout() translate([0, 0, z_led - 0.3]) linear_extrude(D - z_led + 0.3) offset(r = 1.2) windows();
// holder is flattened where it passes under the outer chevron; the lens itself must stay whole
module projector(s) {
    difference() {
        intersection() {
            on_axis(s) translate([0, 0, -proj_len]) cylinder(d = proj_body_d, h = proj_len);
            translate([-100, -100, -1]) cube([200, 200, D - wall - 0.2 + 1]);
        }
        led_keepout();
    }
}
// 10 mm lens, 3 mm thick, seated against the inside of the aperture
module lens(s) intersection() {
    on_axis(s) translate([0, 0, -wall / cos(proj_down) - 4.5]) cylinder(d = 10, h = 3);
    translate([-100, -100, -1]) cube([200, 200, D - wall - 0.2 + 1]);
}

// --- power
module cell()    translate([-56, -10.4, 10]) rotate([0, 90, 0]) cylinder(d = 18.8, h = 67);   // 18650 + nickel tabs
module charger() translate([11.5, -20.1, 16.5]) cube([17, 28, 5]);                            // TP4056 USB-C + DW01 module, USB-C at the bottom cut-out
module boost()   translate([28, 2.0, 0.5]) cube([20.5, 15.5, 5.5]);                           // 5 V step-up (Pololu U3V40F5 class), upper right

// --- logic
// carrier board (hardware/pcb/carrier): 60 x 18 x 1.6 mm on the back plate, upper half; housing x = board x - 4, y = 10.6 - board y
module carrier() translate([-34, 1.6, 0.3]) cube([60, 18, 1.6]);
module xiao()    translate([-33, 1.7, 1.95]) cube([21, 17.8, 15]);                            // XIAO ESP32S3 Sense on 8.5 mm sockets
module cparts()  translate([-11, 1.7, 1.95]) cube([37, 17.8, 3.0]);                           // SMD parts and wire stubs on the carrier
module imu()     translate([12, -19.6, 0.3]) cube([25.6, 17.8, 3.2]);                        // LSM6DSOX breakout on the back plate, lower right

module cavity() translate([0, 0, -0.01]) linear_extrude(D - wall + 0.01) offset(delta = -wall) outline();

module item(n) {
    if (n == "housing") housing();
    else if (n == "leds") led_boards();
    else if (n == "projL") projector(-1);
    else if (n == "projR") projector(1);
    else if (n == "cell") cell();
    else if (n == "charger") charger();
    else if (n == "boost") boost();
    else if (n == "carrier") carrier();
    else if (n == "xiao") xiao();
    else if (n == "cparts") cparts();
    else if (n == "imu") imu();
    else if (n == "lensL") lens(-1);
    else if (n == "lensR") lens(1);
    else if (n == "keepout") led_keepout();
}

module parts() {
    color("#ffb020") led_boards();
    color("#e0e0e0") { projector(-1); projector(1); }
    color("#3d7be0") cell();
    color("#2f9e5a") charger();
    color("#8a4fd1") boost();
    color("#1f6f3a") carrier();
    color("#202020") xiao();
    color("#5a8f6a") cparts();
    color("#d0402c") imu();
}

if (part == "check") intersection() { item(a); item(b); }
else if (part == "outside") difference() { item(a); cavity(); }
else if (part == "parts") parts();
else if (part == "fit") {
    parts();
    // housing with the top wall and the front wall's upper half removed so the inside is visible
    color("#5b6572", 0.35) difference() {
        housing();
        translate([-100, 6, -1]) cube([200, 50, D + 2]);
    }
}
