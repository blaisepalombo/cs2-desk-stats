// CS2 Desk Stats case (draft 1)
// ------------------------------------------------------------
// Two prints: a FRONT PIECE the board screws onto from behind, and the BODY
// (flat bottom, curved back, front tilted back 15 deg). Both get wrapped in gray
// speaker-grille fabric; the seam between them hides in a groove.
//
// Board numbers marked MEASURE are estimates from published specs and photos.
// Replace them with caliper measurements before printing.
//
// Export:  part = "front" / "body"  then F6 + Export STL.
// Preview: part = "assembly" or "exploded"; show_board = true shows the board.

/* [What to show] */
part = "assembly";   // [assembly, exploded, front, body, section]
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
bezel      = 4.0;    // front border around the board
corner_r   = 4.0;
skin       = 1.0;    // thin front lip over the glass border (slim bezel)
window_margin = 0.6; // extra around the visible picture
wall       = 2.2;
floor_t    = 4.0;    // body floor (holds the weights)
depth      = 47;     // front to back
top_gap    = 3.0;    // body above the front piece
fabric     = 0.6;    // fabric thickness allowance at the seam
lip_h      = 5.0;    // front piece lip that slides into the body
fit        = 0.25;   // print clearance between parts
pilot_d    = 2.4;    // screw pilot holes in the front piece (M2.5 self-tapping)

/* [Weight and feet] */
washer_d   = 30.5;   // steel fender washer
washer_t   = 3.2;    // pocket depth (one or two washers)
foot_d     = 10.5;   // stick-on rubber feet
foot_t     = 1.0;    // foot recess depth
cable_w    = 12;     // cable exit, low on the back
cable_h    = 8;

$fn = 64;

// ---------------- derived sizes ----------------
// The picture sits dead center on the front: the board is shifted inside the
// front piece, and the border is at least `bezel` on every side of the board.
act_cx  = glass_x + active_x + active_w / 2;   // picture center on the board
act_cy  = glass_y + active_y + active_h / 2;
face_w  = 2 * (max(act_cx, pcb_w - act_cx) + bezel);
face_h  = 2 * (max(act_cy, pcb_h - act_cy) + bezel);
board_x = face_w / 2 - act_cx;                 // board origin on the front piece
board_y = face_h / 2 - act_cy;
face_t = glass_t + skin;                 // glass sits in a pocket, flush under the skin
body_w = face_w + 2 * (wall + fabric + fit);
seat   = (floor_t + 2) / cos(tilt);      // where the front piece starts along the slope
slope  = seat + face_h + top_gap;        // length of the front slope

module rrect(w, h, t, r) {
  linear_extrude(t)
    offset(r = r) offset(delta = -r) square([w, h]);
}

// ---------------- FRONT PIECE ----------------
// Local coordinates: x across, y up the screen, z = 0 is the back face
// (board side), z = face_t is the front.
module front_piece() {
  bx = board_x;
  by = board_y;
  difference() {
    union() {
      rrect(face_w, face_h, face_t, corner_r);
      // lip that slides into the body opening
      translate([wall, wall, -lip_h])
        difference() {
          rrect(face_w - 2 * wall, face_h - 2 * wall, lip_h, max(corner_r - wall, 0.5));
          translate([wall, wall, -1])
            rrect(face_w - 4 * wall, face_h - 4 * wall, lip_h + 2, max(corner_r - 2 * wall, 0.5));
        }
    }
    // glass pocket from the back
    translate([bx + glass_x - fit, by + glass_y - fit, -1])
      cube([glass_w + 2 * fit, glass_h + 2 * fit, glass_t + 1]);
    // picture window through the skin, chamfered so the edge doesn't shade the image
    translate([bx + glass_x + active_x + active_w / 2, by + glass_y + active_y + active_h / 2, glass_t - 0.01])
      hull() {
        cube([active_w + 2 * window_margin, active_h + 2 * window_margin, 0.02], center = true);
        translate([0, 0, skin + 0.02])
          cube([active_w + 2 * window_margin + 2 * skin, active_h + 2 * window_margin + 2 * skin, 0.02], center = true);
      }
    // screw pilots (screws come from behind, through the board)
    for (hx = [hole_inset, pcb_w - hole_inset], hy = [hole_inset, pcb_h - hole_inset])
      translate([bx + hx, by + hy, -lip_h - 1]) cylinder(d = pilot_d, h = face_t - 0.8 + lip_h + 1);
    // room for the board itself inside the lip
    translate([bx - fit, by - fit, -lip_h - 1]) cube([pcb_w + 2 * fit, pcb_h + 2 * fit, lip_h + 1]);
  }
}

// ---------------- BODY ----------------
// Side profile (y = depth back, z = up): flat bottom, tilted front, curved back.
function bez(p0, p1, p2, t) = (1 - t) * (1 - t) * p0 + 2 * (1 - t) * t * p1 + t * t * p2;

module side_profile() {
  ft = [slope * sin(tilt), slope * cos(tilt)];        // top of the front slope
  back = [depth, 0];
  ctrl = [depth + 2, ft[1] + 4];
  curve = [for (i = [0 : 32]) bez(ft, ctrl, back, i / 32)];
  polygon(concat([[0, 0]], curve));
}

module body() {
  difference() {
    // solid shape, extruded across the width
    rotate([90, 0, 90]) translate([0, 0, -body_w / 2]) linear_extrude(body_w) side_profile();
    // hollow inside, keeping the floor and walls
    rotate([90, 0, 90]) translate([0, 0, -body_w / 2 + wall]) linear_extrude(body_w - 2 * wall)
      difference() {
        offset(delta = -wall) side_profile();
        square([depth * 2, floor_t]);
      }
    // the front piece sits flush in this opening...
    place_front() translate([-fit, -fit, 0])
      rrect(face_w + 2 * fit, face_h + 2 * fit, face_t + 1, corner_r + fit);
    // ...and its lip slides in behind it
    place_front() translate([wall - fit, wall - fit, -lip_h - 1])
      rrect(face_w - 2 * wall + 2 * fit, face_h - 2 * wall + 2 * fit, lip_h + 2, max(corner_r - wall, 0.5));
    // seam groove at the surface: fabric from both parts tucks in here
    place_front() translate([-fabric - fit, -fabric - fit, face_t - 1.2])
      rrect(face_w + 2 * (fabric + fit), face_h + 2 * (fabric + fit), 2.4, corner_r + fabric);
    // weight pocket in the floor
    translate([0, depth * 0.52, floor_t - washer_t]) cylinder(d = washer_d + 0.6, h = washer_t + 1);
    // rubber foot recesses underneath
    for (x = [-1, 1], y = [8, depth - 9])
      translate([x * (body_w / 2 - 9), y, -0.01]) cylinder(d = foot_d, h = foot_t);
    // cable exit, low on the back
    translate([-cable_w / 2, depth - 12, floor_t]) cube([cable_w, 20, cable_h]);
  }
}

// Puts front-piece coordinates onto the tilted front of the body
module place_front() {
  translate([0, 0, 0]) rotate([-tilt, 0, 0]) translate([0, 0, seat]) rotate([90, 0, 0])
    translate([-face_w / 2, 0, -face_t]) children();
}

// ---------------- board stand-in (preview only) ----------------
module board() {
  bx = board_x;
  by = board_y;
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

// Keeps the left half, for the section view
module half() { intersection() { children(); translate([-200, -50, -10]) cube([200, 200, 200]); } }

// ---------------- output ----------------
if (part == "front") {
  front_piece();
} else if (part == "body") {
  body();
} else if (part == "section") {
  // cut down the middle; each part keeps its own color
  color("lightgray") half() body();
  color("gainsboro") half() place_front() front_piece();
  if (show_board) color("goldenrod") half() place_front() board();
} else {
  explode = part == "exploded" ? 40 : 0;
  color("lightgray") body();
  rotate([-tilt, 0, 0]) translate([0, -explode, 0]) rotate([tilt, 0, 0]) {
    color("gainsboro") place_front() front_piece();
    if (show_board) place_front() translate([0, 0, -explode * 0.5]) board();
  }
}
