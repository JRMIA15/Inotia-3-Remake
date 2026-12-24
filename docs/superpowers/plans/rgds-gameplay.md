# RG DS gameplay and menu regression plan

Keep the dual-screen HUD and original assets. Use the original animation tables for
skill effects. Hold B during manual movement for 1.5x speed, leaving actions unchanged.

- [ ] Compare Lasiel animation triggers with CHAR_Process and test the directional chunks in native_check.
- [ ] Check neutral AI at melee range, the HP bar and target marker on one mob.
- [ ] Check all six pause tabs, title and class selection against atlas bounds and input.
- [ ] Check audio after mute, resume and device reset. Audit display scaling.
- [ ] After build approval run native_check and test on hardware.
