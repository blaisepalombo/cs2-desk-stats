# deskpec case v3 design brief

**Visual design approved 2026-11-04.** The current STL package remains a
physical-fit prototype until the PCB and USB coupons have been test-printed.

## Character

- Smooth, calm and approachable; no sharp, jagged or visibly faceted edges.
- Rounded front corners and a continuous curved back.
- Soft transitions around the screen, base, rear cable opening and side seam.
- Use real CAD fillets/radii rather than approximating curves with obvious flat segments.
- Keep the screen visually centered with a slim, even-looking bezel.

## Assembly

- Fully screwless final assembly.
- PCB uses two tapered locating pins and two releasable split snap standoffs through the 3 mm mounting holes.
- Snap features retain the PCB gently without loading the glass or bending the board.
- Front and rear shells click together with the seam hidden on the sides.
- All service clips must be reachable from inside after the rear shell is removed.

## USB-C power socket

- Socket installs from inside the rear shell.
- Flange seats against a recessed interior ledge so cable insertion force transfers into the shell.
- A slide-in, snap-latched retainer captures the rear body without screws.
- Retainer is removable for servicing and includes wire/strain-relief clearance.
- Use the completed socket measurements in `MEASURE.md`, including the 10.5 x 5.2 mm raised collar.

## Finish and printing

- Design for FDM printing without supports where practical.
- Prefer PETG for flexible snap features; validate PLA behavior separately.
- Hide layer-sensitive seams and latch geometry from the normal viewing angle.
- The printed shell is the finished exterior; no fabric wrap.
- Use smooth radiused faces, clean recessed seams and restrained surface detail that looks intentional directly off the printer.
- Avoid fabric grooves, glue steps or cosmetic coverings.
- Prototype the PCB snap and USB-C retainer as inexpensive test coupons before printing the full enclosure.

## User workflow

- The user does not need to perform any 3D modeling.
- Deliver rendered previews for approval, then STEP and STL exports.
- User involvement is limited to measurements, approving previews and reporting physical test-fit results.
