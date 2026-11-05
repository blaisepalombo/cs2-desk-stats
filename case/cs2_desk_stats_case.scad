// deskpec case (v3 prototype)
// ------------------------------------------------------------
// Two prints:
//   FRONT PANEL  the whole front face, with the screen window. It wraps
//                around the edges so the seam is invisible from the front.
//                The board mounts on locating pins and split snap posts.
//   BACK SHELL   flat bottom, continuously rounded back and a screwless
//                panel-mount USB-C socket low on the rear.
//   RETAINER     slides behind the USB-C socket and clicks into its cradle.
// The front leans back `tilt` degrees. The printed PETG is the final finish.
//
// Board numbers marked MEASURE are estimates until measured (see MEASURE.md).
// Export: part = "front_print" (already lying face-down for printing) / "back", then F6 + Export STL.

/* [What to show] */
part = "assembly";   // [assembly, exploded, front, front_print, back, usb_retainer, pcb_coupon, usb_coupon, print_plate, section, clash]
show_board = true;

/* [Board: ESP32-2432S028R "Cheap Yellow Display"] */
pcb_w      = 86.0;   // board length (published: 86)
pcb_h      = 50.0;   // board height (published: 50)
pcb_t      = 1.5;    // measured
hole_d     = 3.0;    // measured
hole_inset_x = 3.5;  // measured: hole centers from the left/right edges
hole_inset_y = 4.0;  // measured: hole centers from the bottom/top edges
glass_w    = 69.2;   // measured
glass_h    = 50.0;   // measured
glass_x    = 9.0;    // measured: glass left edge from the board's left edge (USB is on the right)
glass_y    = 0.0;    // measured: glass reaches the bottom edge
glass_t    = 3.5;    // measured: glass front above the board front
active_w   = 57.6;   // visible picture width (2.8" panel spec)
active_h   = 43.2;   // visible picture height (2.8" panel spec)
active_x   = 2.3;    // measured: lit picture from the glass left edge
active_y   = 2.4;    // measured: lit picture from the glass bottom edge
back_clear = 4.3;    // measured: tallest part on the back of the board
usb_y      = 22.5;   // measured: USB-C center from the board's bottom edge (right edge of board)

/* [Case] */
tilt       = 15;     // screen leans back this many degrees
bezel      = 2.0;    // minimum structure beyond the board on the tight edge
floor_room = 0.6;    // small optical correction above the flat desk edge
skin       = 1.0;    // thin front over the glass border (slim bezel)
window_margin = 2.0; // even black breathing room around the illuminated picture
wall       = 2.4;
floor_t    = 3.0;
depth      = 47;     // front to back, at the bottom
skirt      = 5.0;    // seam stays on the sides, not the front
lip_h      = 6.0;    // inner lip that slides into the back shell
lip_t      = 1.6;    // lip thickness (thin enough to clear parts on the back of the board)
fit        = 0.30;   // PETG starting clearance between mating parts
groove     = 0.55;   // restrained shadow seam, purely cosmetic
snap_r     = 0.65;   // shell snap bump radius
pin_d      = 2.55;   // tapered PCB locating pins into 3.0 mm holes
post_d     = 3.35;   // split PCB snap-post stem
post_h     = 3.6;    // height above the rear face of the PCB
post_slot  = 0.65;   // lets the two halves flex inward in XY
board_relief = 0.4;  // shallow recess for the board: it sits flat despite solder bumps
corner_relief = 1.6; // round notches in inside corners (printed corners come out rounded)
side_relief = 1.0;   // wall left beside the USB / P1 edge, where connectors sit

/* [Feet] */
foot_d     = 10.5;   // stick-on rubber feet
foot_t     = 1.0;    // foot recess depth

/* [Power: measured ALMOCN USB-C panel socket] */
usb_flange_w = 18.8;
usb_flange_h = 5.2;
usb_flange_t = 2.8;
usb_body_w   = 10.5;
usb_body_h   = 9.6;
usb_body_d   = 5.3;
usb_collar_w = 10.5;
usb_collar_h = 5.2;
usb_metal_w  = 8.6;
usb_metal_h  = 3.0;
usb_fit      = 0.25;
usb_z        = 12.0; // socket center above the desk
retainer_t   = 2.2;

$fn = 48;

// ---------------- derived sizes ----------------
// The visible picture sits dead center on the front: the board is shifted
// inside the panel, keeping at least `bezel` around the board.
act_cx  = glass_x + active_x + active_w / 2;   // picture center on the board
act_cy  = glass_y + active_y + active_h / 2;
face_w  = 2 * (max(act_cx, pcb_w - act_cx) + bezel);
face_h  = 2 * (max(act_cy, pcb_h - act_cy) + bezel + floor_room);
board_x = face_w / 2 - act_cx;                 // board origin on the front, from the left edge
board_y = face_h / 2 - act_cy;                 // ...and from the bottom edge
face_t  = board_relief + glass_t + skin;       // front plate thickness
width   = face_w;                              // the front panel spans the whole width
slope   = face_h;                              // ...and the whole front

// ---------------- shared shape ----------------
function bez(p0, p1, p2, t) = (1 - t) * (1 - t) * p0 + 2 * (1 - t) * t * p1 + t * t * p2;

// Side profile (x = depth toward the back, y = up): flat bottom, tilted front, curved back
module side_profile() {
  ft = [slope * sin(tilt), slope * cos(tilt)];   // top of the front
  ctrl = [depth + 2, ft[1] + 4];
  polygon(concat([[0, 0]], [for (i = [0 : 32]) bez(ft, ctrl, [depth, 0], i / 32)]));
}

// Profile extruded across the width and softened in every visible direction.
// The sphere Minkowski creates real continuous radii instead of gaming-style
// facets. The final intersection restores a perfectly flat print/desk surface.
module solid(inset = 0) {
  radius = max(1.2, 4.0 - inset * 0.18);
  intersection() {
    minkowski() {
      rotate([90, 0, 90]) translate([0, 0, -width / 2 + inset + radius])
        linear_extrude(width - 2 * (inset + radius))
          offset(delta = -(inset + radius)) side_profile();
      sphere(r = radius, $fn = 32);
    }
    translate([-width, -20, 0]) cube([2 * width, depth + 40, 200]);
  }
}

// Front coordinates: x across (0 = center), y up the front (0 = bottom edge),
// z out of the front (0 = front surface, negative = into the case)
module front_frame() { rotate([-tilt, 0, 0]) rotate([90, 0, 0]) children(); }

// Everything within `d` mm behind the front surface
module front_slab(d) { front_frame() translate([-200, -50, -d]) cube([400, 300, d + 50]); }

// The part of the case behind the front piece
module behind(d) { difference() { children(); front_slab(d); } }

// ---------------- FRONT PANEL ----------------
module front_panel() {
  bx = -face_w / 2 + board_x;   // board origin in front coordinates
  by = board_y;
  union() {
    difference() {
      union() {
      // front plate plus the skirt wrapping around the edges
      difference() {
        intersection() { solid(); front_slab(skirt); }
        intersection() { solid(wall); front_frame() translate([-200, -50, -skirt - 1]) cube([400, 300, skirt + 1 - face_t]); }
      }
      // inner lip that slides into the back shell (none along the bottom,
      // where the back shell's thicker floor is), joined to the skirt by a
      // short band at the skirt's back edge so it prints as one piece
      intersection() {
        union() {
          difference() { solid(wall + fit); solid(wall + fit + lip_t); }
          intersection() {
            difference() { solid(wall - 0.01); solid(wall + fit + lip_t); }
            front_frame() translate([-200, -50, -skirt]) cube([400, 300, 1.2]);
          }
        }
        front_frame() translate([-200, -50, -skirt - lip_h]) cube([400, 300, lip_h + 1.2]);
        translate([-200, -50, floor_t + fit]) cube([400, 300, 300]);
      }
      // snap bumps on the lip's left and right sides
      for (sx = [-1, 1], sy = [0.3, 0.7])
        front_frame() translate([sx * (width / 2 - wall - fit), slope * sy, -skirt - lip_h / 2])
          rotate([90, 0, 0]) cylinder(r = snap_r, h = 12, center = true);
    }
    // glass pocket from the back, picture window through the skin
    front_frame() {
      pocket(bx + glass_x - fit, by + glass_y - fit, glass_w + 2 * fit, glass_h + 2 * fit,
             -face_t - 1, board_relief + glass_t + 1);
      // shallow recess the board sits in
      pocket(bx - fit, by - fit, pcb_w + 2 * fit, pcb_h + 2 * fit, -face_t - 1, board_relief + 1);
      translate([bx + glass_x + active_x + active_w / 2, by + glass_y + active_y + active_h / 2, -skin - 0.01])
        hull() {
          cube([active_w + 2 * window_margin, active_h + 2 * window_margin, 0.02], center = true);
          translate([0, 0, skin + 0.02])
            cube([active_w + 2 * window_margin + 2 * skin, active_h + 2 * window_margin + 2 * skin, 0.02], center = true);
        }
    }
    seam_groove();
      connector_relief();
    }
    // Add the board retainers after cutting the glass/PCB pockets so their
    // embedded roots cannot be sliced away by the recess operation.
    front_frame() {
      pcb_locator(bx + hole_inset_x, by + hole_inset_y);
      pcb_locator(bx + pcb_w - hole_inset_x, by + pcb_h - hole_inset_y);
      pcb_snap(bx + hole_inset_x, by + pcb_h - hole_inset_y);
      pcb_snap(bx + pcb_w - hole_inset_x, by + hole_inset_y);
    }
  }
}

module pcb_locator(x, y) {
  embed = 1.0;
  base_z = -face_t + board_relief + embed;
  translate([x, y, base_z]) mirror([0, 0, 1])
    cylinder(h = pcb_t + 1.2 + embed, d1 = pin_d - 0.35, d2 = pin_d, $fn = 28);
}

module pcb_snap(x, y) {
  embed = 1.0;
  base_z = -face_t + board_relief + embed;
  difference() {
    union() {
      translate([x, y, base_z]) mirror([0, 0, 1])
        cylinder(h = pcb_t + post_h + embed, d = post_d, $fn = 32);
      // small lead-in barb above the PCB's rear face
      translate([x, y, base_z - pcb_t - post_h - embed + 0.55])
        sphere(d = post_d + 0.55, $fn = 28);
    }
    translate([x - post_slot / 2, y - post_d, base_z - pcb_t - post_h - 1])
      cube([post_slot, post_d * 2, pcb_t + post_h + 2]);
  }
}

// Rectangular pocket with round notches in its corners, so a sharp-cornered
// part (glass, board) still seats fully even though printed corners are rounded
module pocket(x, y, w, h, z, d) {
  translate([x, y, z]) cube([w, h, d]);
  for (cx = [x, x + w], cy = [y, y + h])
    translate([cx, cy, z]) cylinder(d = corner_relief, h = d, $fn = 24);
}

// Thinner wall beside the board's right edge (USB ports and P1), behind the
// front plate, in both parts, so a connector that pokes past the board edge fits
module connector_relief() {
  inset = wall + fit + lip_t + 0.6;   // reaches past the lip, so the lip stops short here too
  front_frame() translate([width / 2 - inset, board_y + 6, -skirt - lip_h - 20])
    cube([inset - side_relief, 36, skirt + lip_h + 20 - face_t]);
}

// ---------------- BACK SHELL ----------------
module back_shell() {
  difference() {
    behind(skirt) solid();
    // hollow inside, keeping the floor
    difference() {
      solid(wall);
      translate([-width, -10, -1]) cube([2 * width, depth + 20, floor_t + 1]);
    }
    // grooves the snap bumps click into
    for (sx = [-1, 1], sy = [0.3, 0.7])
      front_frame() translate([sx * (width / 2 - wall), slope * sy, -skirt - lip_h / 2])
        rotate([90, 0, 0]) cylinder(r = snap_r + 0.15, h = 13, center = true);
    seam_groove();
    connector_relief();
    // rubber foot recesses underneath
    for (x = [-1, 1], y = [15, depth - 9])
      translate([x * (width / 2 - 9), y, -0.01]) cylinder(d = foot_d, h = foot_t);
    // Only the measured raised collar passes through the rear wall. The wide
    // flange remains hidden inside and takes every cable insertion load.
    translate([0, depth - wall - 3, usb_z]) rotate([-90, 0, 0])
      rounded_slot(usb_collar_w + 2 * usb_fit, usb_collar_h + 2 * usb_fit, wall + 7, 1.8);
  }
  usb_socket_cradle();
}

module rounded_slot(w, h, d, r = 1.2) {
  linear_extrude(d) offset(r = r) offset(delta = -r) square([w, h], center = true);
}

// Rigid seat for the screw-flange socket. A removable vertical plate slides
// into the two rear channels and traps the socket body without using its holes.
module usb_socket_cradle() {
  seat_y = depth - wall - usb_flange_t - 0.4;
  body_back_y = seat_y - usb_body_d - usb_fit;
  rail_x = usb_body_w / 2 + usb_fit + 0.8;
  // flange shelf and side shoulders
  translate([-usb_flange_w / 2 - 1.0, seat_y - 1.4, usb_z - usb_flange_h / 2 - 1.2])
    cube([usb_flange_w + 2.0, depth - 0.8 - (seat_y - 1.4), 1.2]);
  for (sx = [-1, 1])
    translate([sx * (usb_flange_w / 2 + 0.55) - (sx < 0 ? 1.1 : 0), seat_y - 1.4,
               usb_z - usb_flange_h / 2 - 1.2])
      cube([1.1, depth - 0.8 - (seat_y - 1.4), usb_flange_h + 2.4]);
  // continuous side beams transfer insertion force into the rear wall and
  // also connect the retainer channels into one printable body.
  for (sx = [-1, 1])
    translate([sx * (usb_body_w / 2 + usb_fit) - (sx < 0 ? 1.2 : 0), body_back_y - 1.0,
               usb_z - usb_body_h / 2 - 1.0])
      cube([1.2, depth - 0.8 - (body_back_y - 1.0), usb_body_h + 2.0]);
  // retainer slide rails, open at the top
  for (sx = [-1, 1])
    translate([sx * rail_x - (sx < 0 ? 1.3 : 0), body_back_y - 1.2, usb_z - 7.2])
      difference() {
        cube([1.3, 2.8, 14.4]);
        translate([sx < 0 ? 0.55 : -0.05, -0.1, 0.8]) cube([0.8, 1.3, 13.8]);
      }
  // tactile detents near the bottom of each rail
  for (sx = [-1, 1])
    translate([sx * (rail_x - 0.25), body_back_y - 0.1, usb_z - 5.7])
      rotate([90, 0, 0]) cylinder(r = 0.45, h = 0.8, $fn = 20);
}

module usb_retainer() {
  rw = usb_body_w + 2 * usb_fit + 2.2;
  rh = 13.4;
  difference() {
    union() {
      translate([-rw / 2, -retainer_t / 2, 0]) cube([rw, retainer_t, rh]);
      // rounded pull tab stays accessible after the back is removed
      translate([0, 0, rh - 0.55]) rotate([90, 0, 0]) cylinder(d = 8.0, h = retainer_t, center = true, $fn = 32);
    }
    // wires leave upward through this generous U-shaped opening
    translate([-3.1, -retainer_t, 4.0]) cube([6.2, retainer_t * 3, rh + 5]);
  }
}

// Small recessed shadow line: it makes the side seam look deliberate and hides
// minor first-print mismatch. There is no fabric or glue in v3.
module seam_groove() {
  intersection() {
    difference() { solid(-1); solid(groove); }
    front_frame() translate([-200, -50, -skirt - 0.8]) cube([400, 300, 1.6]);
  }
}

// ---------------- board stand-in (preview only) ----------------
module board() {
  bx = -face_w / 2 + board_x;
  by = board_y;
  front_frame() translate([0, 0, -face_t + board_relief]) {
    color("gold") translate([bx, by, -pcb_t]) difference() {
      cube([pcb_w, pcb_h, pcb_t]);
      for (hx = [hole_inset_x, pcb_w - hole_inset_x], hy = [hole_inset_y, pcb_h - hole_inset_y])
        translate([hx, hy, -1]) cylinder(d = hole_d, h = 5);
    }
    color("black") translate([bx + glass_x, by + glass_y, 0]) cube([glass_w, glass_h, glass_t]);
    color([0.01, 0.025, 0.018]) translate([bx + glass_x + active_x, by + glass_y + active_y, glass_t - 0.3])
      cube([active_w, active_h, 0.4]);
    color("dimgray") translate([bx + 12, by + 6, -pcb_t - back_clear]) cube([pcb_w - 24, pcb_h - 12, back_clear]);
    color("silver") translate([bx + pcb_w - 7, by + usb_y - 4.5, -pcb_t - 3.3]) cube([7.5, 9, 3.2]);
  }
}

// Keeps the left half, for the section view
module half() { intersection() { children(); translate([-200, -50, -10]) cube([200, 200, 200]); } }

// Tiny tolerance checks. Print these before the full enclosure when changing
// filament or printer: they use only a few grams and exercise the actual fits.
module pcb_coupon() {
  difference() {
    union() {
      rounded_slot(30, 14, 2.0, 2.5);
      translate([-8, 0, 1.5]) cylinder(h = pcb_t + 1.7, d1 = pin_d, d2 = pin_d - 0.35, $fn = 28);
      difference() {
        union() {
          translate([8, 0, 1.5]) cylinder(h = pcb_t + post_h + 0.5, d = post_d, $fn = 32);
          translate([8, 0, 1.5 + pcb_t + post_h - 0.55]) sphere(d = post_d + 0.55, $fn = 28);
        }
        translate([8 - post_slot / 2, -post_d, 1.5]) cube([post_slot, post_d * 2, pcb_t + post_h + 2]);
      }
    }
    translate([0, 5.3, -0.1]) linear_extrude(0.8) text("P / S", size = 2.2, halign = "center", font = "Arial:style=Bold");
  }
}

module usb_coupon_fixture() {
  difference() {
    union() {
      translate([-14, 0, 0]) cube([28, wall, 20]);
      // floor makes the coupon self-supporting on the print bed
      translate([-14, -11, 0]) cube([28, 11, 2.0]);
      // flange shoulders and retainer rails mirror the full case clearances
      for (sx = [-1, 1])
        translate([sx * (usb_flange_w / 2 + 0.55) - (sx < 0 ? 1.1 : 0), -4.2, 10 - usb_flange_h / 2 - 1.2])
          cube([1.1, 4.5, usb_flange_h + 2.4]);
      // continuous outer beams connect floor, wall and slide rails
      for (sx = [-1, 1])
        translate([sx * (usb_body_w / 2 + usb_fit) - (sx < 0 ? 1.2 : 0), -10.2, 1.8])
          cube([1.2, 10.5, 15.4]);
      for (sx = [-1, 1])
        translate([sx * (usb_body_w / 2 + usb_fit + 0.8) - (sx < 0 ? 1.3 : 0), -10.2, 2.8])
          cube([1.3, 3.0, 14.4]);
    }
    translate([0, -1, 10]) rotate([-90, 0, 0])
      rounded_slot(usb_collar_w + 2 * usb_fit, usb_collar_h + 2 * usb_fit, wall + 2, 1.8);
  }
}

module front_for_print() {
  rotate([180, 0, 0]) rotate([-90, 0, 0]) rotate([tilt, 0, 0]) front_panel();
}

// One upload for a managed/school printer. Every part is already on the bed,
// separated by generous toolhead clearance, inside a 130 x 112 mm footprint.
module complete_print_plate() {
  translate([0, 60, 0]) front_for_print();
  translate([0, 65, 0]) back_shell();
  translate([67, 12, 0]) pcb_coupon();
  translate([67, 40, 0]) usb_coupon_fixture();
  translate([67, 65, 1.1]) rotate([90, 0, 0]) usb_retainer();
}

// ---------------- output ----------------
if (part == "clash") {
  // fit check: anything here is where a part would collide with the board
  intersection() { front_panel(); board(); }
  intersection() { back_shell(); board(); }
} else if (part == "front_print") {
  // print orientation: front face flat on the bed, facing down
  front_for_print();
} else if (part == "front") {
  color([0.13, 0.14, 0.13]) front_panel();
} else if (part == "back") {
  color([0.075, 0.08, 0.075]) back_shell();
} else if (part == "usb_retainer") {
  rotate([90, 0, 0]) usb_retainer();
} else if (part == "pcb_coupon") {
  pcb_coupon();
} else if (part == "usb_coupon") {
  usb_coupon_fixture();
} else if (part == "print_plate") {
  complete_print_plate();
} else if (part == "section") {
  color([0.10, 0.11, 0.105]) half() back_shell();
  color([0.16, 0.17, 0.16]) half() front_panel();
  if (show_board) color("goldenrod") half() board();
} else {
  explode = part == "exploded" ? 35 : 0;
  color([0.075, 0.08, 0.075]) back_shell();
  front_frame() translate([0, 0, explode]) rotate([-90, 0, 0]) rotate([tilt, 0, 0]) {
    color([0.13, 0.14, 0.13]) front_panel();
    if (show_board) board();
  }
}
