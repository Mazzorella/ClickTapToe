# Next Steps

These items are deferred for future firmware and hardware revisions.

## Software

- Validate PMW3610 recovery when the XIAO boots with the slipper cable
  unplugged: plug it in afterward and check the pointer resumes in the right
  direction. Cable replug while running is already validated.

## Hardware

- Validate the input hub pedal-jack jumper revision with the v0.4.0 UF2 and
  normally closed pedals. Check that both pedals click as expected and each
  jack stays idle with its pedal unplugged.
- Integrate the XIAO battery access footprint in a future input hub hardware
  update. The footprint is in the input hub's KiCad library.
- Export the enclosure and wheel STEP files when the mechanical revision is
  complete.
