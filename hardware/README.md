# 3D models

## `case-model/`: metal case, made for this project

- `waveshare-1.43-B-case.step`: detailed model with named parts. It includes parts from Waveshare's board model.
- `waveshare-1.43-B-envelope.step` and `.stl`: one solid at exact size, for cutting a mount pocket. Add your own clearance.
- `build_case.py`: CadQuery source. From `hardware/`, run `python case-model/build_case.py waveshare/ESP32-S3-Touch-AMOLED-1_43.stp <output dir>`.

The outside follows Waveshare's drawing to about 0.2 mm and has not been checked against a real unit. Wall thickness, the interior, and screw size and depth are estimates, so measure them before mounting by the rear screws.

## `waveshare/`: Waveshare's own files, unmodified

- `ESP32-S3-Touch-AMOLED-1_43.stp`: bare board, without the case
- `ESP32-S3-Touch-AMOLED-1.43-B.pdf`: dimensioned drawing of the cased version

Source: [Waveshare wiki](https://www.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.43). These belong to Waveshare. **The MIT license in this repo does not cover them, or the Waveshare parts inside `waveshare-1.43-B-case.step`.** Check Waveshare's terms before redistributing them.
