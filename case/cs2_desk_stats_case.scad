// CS2 Desk Stats case (draft 2)
// ------------------------------------------------------------
// Two prints:
//   FRONT PANEL  the whole front face, with the screen window. It wraps
//                `skirt` mm around the edges, so the seam with the back sits
//                on the sides, top and bottom and can't be seen from the front.
//                The board screws onto it from behind; an inner lip with snap
//                bumps clicks into the back shell.
//   BACK SHELL   flat bottom, curved back, weights in the floor, cable out low
//                on the back.
// The front leans back `tilt` degrees. Everything gets wrapped in gray
// speaker-grille fabric; the seam groove takes the fabric edges.
//
// Board numbers marked MEASURE are estimates until measured (see MEASURE.md).
// Export: part = "front" / "back", then F6 + Export STL.

/* [What to show] */
part = "assembly";   // [assembly, exploded, front, back, section]
show_board = true;

/* [Board: ESP32-2432S028R "Cheap Yellow Display"] */
pcb_w      = 86.0;   // board length (published: 86)
pcb_h      = 50.0;   // board height (published: 50)
pcb_t      = 1.6;    // MEASURE board thickness
hole_d     = 3.2;    // MEASURE mounting hole diameter
hole_inset = 3.5;    // MEASURE hole centers from each board edge
glass_w    = 69.6;   // MEASURE display glass width
glass_h    = 50.0;   // MEASURE display glass height
glass_x    = 6.0;    // MEASURE glass left edge from the board's left edge (USB is on the right)
glass_y    = 0.0;    // MEASURE glass bottom edge from the board's bottom edge
glass_t    = 4.2;    // MEASURE display stack height above the board front
active_w   = 57.6;   // visible picture width (2.8" panel spec)
active_h   = 43.2;   // visible picture height (2.8" panel spec)
active_x   = 3.6;    // MEASURE picture left edge from the glass left edge
active_y   = 3.4;    // MEASURE picture bottom edge from the glass bottom edge
back_clear = 6.0;    // MEASURE tallest part on the back of the board
usb_y      = 25.0;   // MEASURE USB-C center from the board's bottom edge (right edge of board)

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
fit        = 0.25;   // print clearance between parts
groove     = 1.0;    // seam groove depth for the fabric edges
snap_r     = 0.7;    // snap bump radius
pilot_d    = 2.4;    // screw pilot holes in the front panel (M2.5 self-tapping)

/* [Weight and feet] */
washer_d   = 30.5;   // steel fender washer
washer_t   = 3.2;    // pocket depth (one or two washers)
foot_d     = 10.5;   // stick-on rubber feet
foot_t     = 1.0;    // foot recess depth
cable_w    = 12;     // cable exit, low on the back
cable_h    = 8;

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
face_t  = glass_t + skin;                      // front plate thickness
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
      // inner lip that slides into the back shell
      intersection() {
        difference() { solid(wall + fit); solid(2 * wall + fit); }
        front_frame() translate([-200, -50, -skirt - lip_h]) cube([400, 300, lip_h]);
      }
      // snap bumps on the lip's left and right sides
      for (sx = [-1, 1], sy = [0.3, 0.7])
        front_frame() translate([sx * (width / 2 - wall - fit), slope * sy, -skirt - lip_h / 2])
          rotate([90, 0, 0]) cylinder(r = snap_r, h = 12, center = true);
    }
    // glass pocket from the back, picture window through the skin
    front_frame() {
      translate([bx + glass_x - fit, by + glass_y - fit, -face_t - 1])
        cube([glass_w + 2 * fit, glass_h + 2 * fit, glass_t + 1]);
      translate([bx + glass_x + active_x + active_w / 2, by + glass_y + active_y + active_h / 2, -skin - 0.01])
        hull() {
          cube([active_w + 2 * window_margin, active_h + 2 * window_margin, 0.02], center = true);
          translate([0, 0, skin + 0.02])
            cube([active_w + 2 * window_margin + 2 * skin, active_h + 2 * window_margin + 2 * skin, 0.02], center = true);
        }
      // screw pilots (screws come from behind, through the board)
      for (hx = [hole_inset, pcb_w - hole_inset], hy = [hole_inset, pcb_h - hole_inset])
        translate([bx + hx, by + hy, -face_t - 1]) cylinder(d = pilot_d, h = face_t - 0.8 + 1);
    }
    seam_groove();
  }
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
    // weight pocket in the floor
    translate([0, depth * 0.55, floor_t - washer_t]) cylinder(d = washer_d + 0.6, h = washer_t + 1);
    // rubber foot recesses underneath
    for (x = [-1, 1], y = [8, depth - 9])
      translate([x * (width / 2 - 9), y, -0.01]) cylinder(d = foot_d, h = foot_t);
    // cable exit, low on the back
    translate([-cable_w / 2, depth - 12, floor_t]) cube([cable_w, 20, cable_h]);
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
  front_frame() translate([0, 0, -face_t]) {
    color("gold") translate([bx, by, -pcb_t]) difference() {
      cube([pcb_w, pcb_h, pcb_t]);
      for (hx = [hole_inset, pcb_w - hole_inset], hy = [hole_inset, pcb_h - hole_inset])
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
if (part == "front") {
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
