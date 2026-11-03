// CS2 Desk Stats case (draft 2)
// ------------------------------------------------------------
// Two prints:
//   FRONT PANEL  the whole front face, with the screen window. It wraps
//                `skirt` mm around the edges, so the seam with the back sits
//                on the sides, top and bottom and can't be seen from the front.
//                The board screws onto it from behind; an inner lip with snap
//                bumps clicks into the back shell.
//   BACK SHELL   flat bottom, curved back, weights in the floor, and a USB-C
//                power port low on the back (a small USB-C breakout board in a
//                cradle, wired to the display board's power connector).
// The front leans back `tilt` degrees. Everything gets wrapped in gray
// speaker-grille fabric; the seam groove takes the fabric edges.
//
// Board numbers marked MEASURE are estimates until measured (see MEASURE.md).
// Export: part = "front_print" (already lying face-down for printing) / "back", then F6 + Export STL.

/* [What to show] */
part = "assembly";   // [assembly, exploded, front, front_print, back, section, clash]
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
bezel      = 2.6;    // minimum front border around the board (wall + clearance)
floor_room = 2.0;    // extra border at the bottom so the board clears the floor
skin       = 1.0;    // thin front over the glass border (slim bezel)
window_margin = 0.6; // extra around the visible picture
wall       = 2.2;
floor_t    = 4.0;    // floor of the back shell (holds the weights)
depth      = 47;     // front to back, at the bottom
skirt      = 8.0;    // how far the front panel wraps around the edges
lip_h      = 6.0;    // inner lip that slides into the back shell
lip_t      = 1.6;    // lip thickness (thin enough to clear parts on the back of the board)
fit        = 0.25;   // print clearance between parts
groove     = 1.0;    // seam groove depth for the fabric edges
snap_r     = 0.7;    // snap bump radius
pilot_d    = 2.3;    // screw pilot holes in the front panel (M2.5 x 5 mm self-tapping)
pilot_stop = 0.8;    // pilots stop this far behind the front, so screw tips never show
board_relief = 0.4;  // shallow recess for the board: it sits flat despite solder bumps
corner_relief = 1.6; // round notches in inside corners (printed corners come out rounded)
side_relief = 1.0;   // wall left beside the USB / P1 edge, where connectors sit

/* [Weight and feet] */
washer_d   = 25.4;   // 1" steel fender washers, in two pockets side by side
washer_t   = 3.2;    // pocket depth (one or two washers each)
foot_d     = 10.5;   // stick-on rubber feet
foot_t     = 1.0;    // foot recess depth

/* [Power: USB-C port on the back] */
// A small power-only USB-C breakout board (with 5.1k CC resistors so USB-C
// chargers give it 5 V) sits in a cradle on the floor; its socket fills a hole
// in the back wall. A short wire runs to the display board's power connector.
usbc_pcb_w = 12.0;   // MEASURE breakout board width
usbc_pcb_l = 10.0;   // MEASURE breakout board length (socket end to back end)
usbc_pcb_t = 1.6;    // MEASURE breakout board thickness
usbc_sock_h = 3.3;   // USB-C socket height above the breakout board
plug_w     = 12.5;   // hole for the cable plug's plastic grip
plug_h     = 6.8;

$fn = 64;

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

// Profile extruded across the width, shrunk by `inset` on every side
module solid(inset = 0) {
  rotate([90, 0, 90]) translate([0, 0, -width / 2 + inset])
    linear_extrude(width - 2 * inset) offset(delta = -inset) side_profile();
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
      // screw pilots (screws come from behind, through the board)
      for (hx = [hole_inset_x, pcb_w - hole_inset_x], hy = [hole_inset_y, pcb_h - hole_inset_y])
        translate([bx + hx, by + hy, -face_t - 1]) cylinder(d = pilot_d, h = face_t - pilot_stop + 1);
    }
    seam_groove();
    connector_relief();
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
    // weight pocket in the floor
    for (x = [-1, 1])
      translate([x * (washer_d / 2 + 8), 23, floor_t - washer_t]) cylinder(d = washer_d + 0.6, h = washer_t + 1);
    // rubber foot recesses underneath
    for (x = [-1, 1], y = [15, depth - 9])
      translate([x * (width / 2 - 9), y, -0.01]) cylinder(d = foot_d, h = foot_t);
    // USB-C port: hole for the plug, centered on the socket
    translate([0, depth - wall - 1, sock_z]) rotate([-90, 0, 0])
      linear_extrude(wall + 3) offset(r = plug_h / 2 - 0.01) offset(delta = -(plug_h / 2 - 0.01))
        square([plug_w, plug_h], center = true);
  }
  usbc_cradle();
}

// Height of the USB-C socket's center above the ground
sock_z = floor_t + 0.8 + usbc_pcb_t + usbc_sock_h / 2;   // board rests 0.8 mm up, in the rail slots

// Two rails on the floor with slots that hold the breakout board's edges; the
// socket end sits in the back wall hole, flush with the outside.
module usbc_cradle() {
  rail_l = usbc_pcb_l - 1;
  rail_t = 1.6;
  rail_h = usbc_pcb_t + 2.2;
  front = depth - wall - rail_l;              // rails start here and run to the back wall
  for (sx = [-1, 1])
    translate([sx * (usbc_pcb_w / 2 + rail_t / 2 - 0.6) - rail_t / 2, front, floor_t - 0.01])
      difference() {
        cube([rail_t, rail_l + 0.5, rail_h]);
        // slot the board edge slides into
        translate([sx > 0 ? -0.01 : rail_t - 0.6 - 0.01, -1, 0.8]) cube([0.62, rail_l + 3, usbc_pcb_t + 0.25]);
      }
}

// Small groove around the outside where the two parts meet; the fabric edges tuck in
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
    color("steelblue") translate([bx + glass_x + active_x, by + glass_y + active_y, glass_t - 0.3])
      cube([active_w, active_h, 0.4]);
    color("dimgray") translate([bx + 12, by + 6, -pcb_t - back_clear]) cube([pcb_w - 24, pcb_h - 12, back_clear]);
    color("silver") translate([bx + pcb_w - 7, by + usb_y - 4.5, -pcb_t - 3.3]) cube([7.5, 9, 3.2]);
  }
}

// Keeps the left half, for the section view
module half() { intersection() { children(); translate([-200, -50, -10]) cube([200, 200, 200]); } }

// ---------------- output ----------------
if (part == "clash") {
  // fit check: anything here is where a part would collide with the board
  intersection() { front_panel(); board(); }
  intersection() { back_shell(); board(); }
} else if (part == "front_print") {
  // print orientation: front face flat on the bed, facing down
  rotate([180, 0, 0]) rotate([-90, 0, 0]) rotate([tilt, 0, 0]) front_panel();
} else if (part == "front") {
  front_panel();
} else if (part == "back") {
  back_shell();
} else if (part == "section") {
  color("lightgray") half() back_shell();
  color("gainsboro") half() front_panel();
  if (show_board) color("goldenrod") half() board();
} else {
  explode = part == "exploded" ? 35 : 0;
  color("lightgray") back_shell();
  front_frame() translate([0, 0, explode]) rotate([-90, 0, 0]) rotate([tilt, 0, 0]) {
    color("gainsboro") front_panel();
    if (show_board) board();
  }
}
