// Wingman rear unit — parametric housing for the turn-signal proof of concept.
// Units: millimetres. Model axes: +X = rider's right, +Y = up, +Z = toward the rear (the lit face).
// Print: PETG or ASA, 0.2 mm layers, lit face down on the bed. Fill the chevron windows with
// clear PETG inserts or a frosted lens sheet glued from inside.
//
// part = "housing"   front shell with chevron windows and two angled projector bores
// part = "backplate" lid with seat-post cradle and strap slots
// part = "assembly"  both, for viewing
part = "assembly";

L = 150;        // overall width
H = 45;         // overall height
D = 38;         // depth front to back
wall = 2.2;
r_round = 3;    // edge rounding of the outline
post_d = 27.2;  // seat-post diameter (27.2 / 30.9 / 31.6)
post_tilt = 17; // seat-post lean from vertical (73 deg seat-tube angle); the lit face stays vertical

chev_s = 8;     // chevron half-height
chev_y = 4;     // chevrons and brake bar sit in the upper band
chev_t = 4;     // chevron stroke width
chev_x = [22, 34, 46];     // centre distance of the three chevrons per side
proj_x = 52;    // projector bores sit in the lower corners
proj_y = -12;
proj_d = 9;     // aperture; a 12 mm optic seats against it from inside
proj_out = 25;  // aim outward (deg)
proj_down = 35; // aim downward (deg)
screw_d = 2.6;  // M3 self-tapping into plastic
$fn = 48;

module outline(l = L, h = H) {
    k = h / 2 * 0.62;
    offset(r = r_round) offset(delta = -r_round)
        polygon([[-l/2, 0], [-l/2 + k, h/2], [l/2 - k, h/2],
                 [ l/2, 0], [ l/2 - k, -h/2], [-l/2 + k, -h/2]]);
}

// dir = 1 points toward -X (left), dir = -1 points toward +X (right)
module chevron(s = chev_s, t = chev_t, dir = 1) {
    polygon([[-s*dir, 0], [0, s], [t*dir, s], [(-s+t)*dir, 0], [t*dir, -s], [0, -s]]);
}

module windows() {
    for (x = chev_x) {
        translate([-x, chev_y]) chevron(dir = 1);
        translate([ x, chev_y]) chevron(dir = -1);
    }
    translate([0, chev_y]) square([26, 7], center = true);  // brake bar
    translate([0, -13]) square([76, 2.8], center = true);   // tail strip
}

boss_pts = [[-66, 0], [66, 0]];  // bosses at the two pointed ends, webbed to the end walls

module housing() {
    difference() {
        union() {
            difference() {
                linear_extrude(D) outline();
                // hollow, open at the back (z = 0), front wall at z = D
                translate([0, 0, -0.01]) linear_extrude(D - wall + 0.01) offset(delta = -wall) outline();
            }
            // screw bosses for the backplate
            for (p = boss_pts) {
                translate([p[0], p[1], 0]) cylinder(d = 8, h = D - wall);
                // web from boss to the pointed end wall
                intersection() {
                    linear_extrude(D - wall) outline();
                    translate([sign(p[0]) * 70.5, p[1], (D - wall) / 2]) cube([9, 5, D - wall], center = true);
                }
            }
        }
        // light windows through the front wall
        translate([0, 0, D - wall - 0.5]) linear_extrude(wall + 1) windows();
        // angled projector bores, aimed out and down
        for (s = [-1, 1])
            translate([s * proj_x, proj_y, D])
                rotate([0, s * proj_out, 0]) rotate([proj_down, 0, 0])
                    translate([0, 0, -14]) cylinder(d = proj_d, h = 28);
        // pilot holes
        for (p = boss_pts) translate([p[0], p[1], -0.01]) cylinder(d = screw_d, h = D - wall - 2);
        // USB-C port on the underside
        translate([20, -H/2, D/2]) cube([10, 8, 4.5], center = true);
    }
}

module backplate() {
    plate_t = 3;
    drop = (H - 6) / 2 * tan(post_tilt);  // extra depth so the leaned post clears the plate
    difference() {
        union() {
            translate([0, 0, -plate_t]) linear_extrude(plate_t) outline();
            // seat-post cradle behind the plate (toward -Z, the bike)
            translate([0, 0, -plate_t]) mirror([0, 0, 1])
                linear_extrude(post_d / 2 + 4 + drop) square([44, H - 6], center = true);
        }
        // post saddle: cylinder along Y, leaned back by post_tilt
        translate([0, 0, -plate_t - post_d / 2 - 5 - drop])
            rotate([post_tilt, 0, 0]) rotate([90, 0, 0]) cylinder(d = post_d + 0.6, h = H + 30, center = true);
        // two strap slots for a rubber O-ring strap
        for (y = [-12, 12])
            translate([0, y, -plate_t - 14]) cube([60, 5, 4], center = true);
        // screw clearance
        for (p = boss_pts) translate([p[0], p[1], -plate_t - 0.01]) cylinder(d = 3.4, h = plate_t + 0.02);
    }
}

if (part == "housing") housing();
else if (part == "backplate") backplate();
else if (part == "assembly") {
    color("#22262d") housing();
    color("#3a3f48") translate([0, 0, -8]) backplate();
}
