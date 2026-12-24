# WQ Caster

A small water profiler that logs temperature and depth as it is lowered and raised, with conductivity planned for later. It runs on a Waveshare ESP32-S3-Touch-AMOLED-1.43 (metal case, "-B" version) with Blue Robotics sensors.

**Status:** cast recording, clock sync, Wi-Fi, the web page and the API are written and compile. Computer tests pass, but nothing has been run on hardware.

| Path | Contents |
|---|---|
| [planning.md](planning.md) | Firmware specification and build order |
| [firmware/](firmware/) | PlatformIO project, wiring and flashing steps, and prebuilt images |
| [firmware/assets/br-logo.png](firmware/assets/br-logo.png) | Blue Robotics logo shown during a cast |
| [hardware/](hardware/) | 3D models of the board, its case, a carrier board, and the display in a 2" enclosure |

## License

[MIT](LICENSE), except for third-party material:

- Waveshare's files in `hardware/waveshare/`, and the Waveshare parts inside the detailed case model, belong to Waveshare.
- Blue Robotics' files in `hardware/blue-robotics/`, and the copies inside the enclosure assembly, belong to Blue Robotics.
- The connector and coin cell holder models in `hardware/carrier-board/kicad-models/` come from KiCad, under CC-BY-SA 4.0 with an exception for use in designs.
- The Blue Robotics logo belongs to Blue Robotics.
- The prebuilt images and screen fonts include third-party libraries and the Roboto font under their own licenses. See [firmware/README.md](firmware/README.md#libraries).
