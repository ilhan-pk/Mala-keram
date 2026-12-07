# Offroad Jeep

3D off-road jeep game for Android. Pure C++17/20 on **NativeActivity** (no Java/Kotlin), rendered with **bgfx** (OpenGL ES 3), landscape and fullscreen (sticky immersive, notch aware).

## Features
- Infinite procedural terrain: hills, ridged mountains with snow, lakes, beaches, dirt patches; streamed in 64 m chunks on a worker thread with 3 levels of detail
- Pine / broadleaf trees and boulders (solid, the jeep collides with them)
- Raycast-suspension 4x4 rigid-body physics: independent springs and dampers, friction-circle tyres, automatic 5-speed gearbox, 4-LO low range, handbrake drifting, water drag, roll-over recovery
- Detailed low-poly jeep (right-hand drive): grille, light bar, roll cage, snorkel, spare wheel; wheels turn, steer and compress
- Lighting: sun + sky ambient, specular, rim, exp2 fog, animated water, filmic tone-map; blob shadow, dust and water splash particles
- Synthesised engine / wind / tyre / crash audio via AAudio (no asset files)
- Multi-touch HUD: steering, gas, brake, handbrake, 4LO, camera (chase / far / driver), reset, speedometer + RPM ring, gear, trip meter

## Build with GitHub Actions
Push to `main`, open **Actions → Build Android APK**, download the `OffroadJeep-apk` artifact (arm64, debug-signed, installs directly).
The workflow clones bgfx, builds `shaderc` for the runner, compiles the shaders to GLES 3.0 and runs Gradle.

## Build in Android Studio
```bash
bash scripts/setup_local.sh   # one-time: fetch bgfx, build shaderc, compile shaders (Linux/macOS/WSL)
```
Then open the folder in Android Studio (it installs NDK 26.1 / CMake 3.22 on request) and press Run.

## Controls
| Control | Action |
|---|---|
| Left / right arrows (bottom-left) | steer |
| GAS / BRAKE (bottom-right) | accelerate / brake, hold brake when stopped to reverse |
| HAND | handbrake (rear wheels lock, for drifting) |
| 4LO | low range: much more torque, lower top speed, for climbs |
| CAM | cycle chase / far / driver camera |
| RST | put the jeep back on its wheels (also automatic after 4 s upside down) |

## Layout
```
app/src/main/cpp/
  main.cpp       NativeActivity loop, input, immersive mode
  game.*         world streaming, camera, particles, render orchestration
  vehicle.*      suspension + tyre + gearbox physics
  terrain.*      procedural heightfield, props, chunk mesher
  models.*       jeep / wheel meshes      meshbuilder.*  mesh primitives
  renderer.*     bgfx wrapper             hud.*          2D HUD + bitmap font
  audio.*        AAudio synth             shaders/       bgfx shaders (.sc)
```

## Tuning
Constants live at the top of `vehicle.cpp` (spring, damping, gear ratios), `terrain.cpp::height` (terrain amplitude), `game.cpp` (`kViewChunks` draw distance) and `renderer.cpp` (`kResetFlags` for MSAA).
