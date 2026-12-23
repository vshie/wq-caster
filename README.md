# WQ Caster

A small water profiler that logs temperature and depth as it is lowered and raised, with conductivity planned for later. It runs on a Waveshare ESP32-S3-Touch-AMOLED-1.43 (metal case, "-B" version) with Blue Robotics sensors.

**Status:** cast recording, clock sync, Wi-Fi, the web page and the API are written and compile. Computer tests pass, but nothing has been run on hardware.

| Path | Contents |
|---|---|
| [planning.md](planning.md) | Firmware specification and build order |
| [firmware/](firmware/) | PlatformIO project, wiring and flashing steps, and prebuilt images |
| [firmware/assets/br-logo.png](firmware/assets/br-logo.png) | Blue Robotics logo shown during a cast |
| [hardware/](hardware/) | 3D models of the board and its case |
