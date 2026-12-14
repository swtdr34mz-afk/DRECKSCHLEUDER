# DRECKSCHLEUDER

A free stereo overdrive pedal plugin (VST3, AU, LV2, Standalone): a tape machine, an overdrive and a web of masses
that moves them. The harder you push it, the further the dirt is flung across the stereo field - the bass stays mono.

- **PUSH**: drive, chaos and spread on one knob
- **TAPE / AGE**: tape saturation, head bump, wow and flutter
- **DRIVE / TONE**: tight lows, fat mids, an asymmetric clipper
- **MASS / CHAOS**: five masses on springs, pushed by every hit (light: nervous, heavy: slow and dirtier)
- **SPREAD / MIX / LEVEL**: overtones out to the sides, the bands flying apart past ~60 % drive; level-matched
- Footswitches **ON** and **COLLAPSE** (hold: the web goes wild)

Build: `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release`
Tests: `cmake -S tests -B build-tests && cmake --build build-tests && build-tests/engine_tests`

By swtdr34mz. MPL-2.0.
