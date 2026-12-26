# Modern City Scenery (OpenGL / GLUT)

A 2D animated city made with C++ and OpenGL. The city has its own clock, so
morning, afternoon, evening and night change by themselves.

![Morning](scene_morning.png)

![Night](scene_night.png)

## Features

- **Traffic:** cars, buses, truck, CNG, rickshaw and motorbikes that keep distance, stop at red and overtake
- **Traffic light:** automatic or controlled with on-screen buttons; people cross when vehicles stop
- **Metro:** the train stops, the doors open and passengers get on and off
- **School bus:** children go to school in the morning and come home in the afternoon
- **Emergency:** ambulance with priority, police stop and fine, traffic police with hand signals
- **Shops:** burger shop, coffee shop and tea stall with customers
- **Weather and light:** rain, lightning, wet road reflections, sunset, night lights
- **Sound:** all sounds are generated in code, no audio files needed

## Keys

| Key | Action |
|---|---|
| K | Show all keys |
| 5 / 6 / 7 / 8 | Morning / noon / afternoon / night |
| N / D | Night / day |
| T | Stop or start the city clock |
| R / M / H | Rain / sound / horn |
| 1 / 2 / 3 / 4 | Red / yellow / green / automatic light |
| E / C | Call the ambulance / police stops a fast car |
| Z / X / 0 | Zoom in / zoom out / normal view |
| Arrow keys | Move the camera when zoomed |
| + / - / Space | Faster / slower / pause |
| ESC | Exit |

## How to run (Windows, Code::Blocks)

1. Install Code::Blocks with MinGW, and set up GLUT or freeglut.
2. Create a GLUT project and replace its `main.cpp` with the one from this repository.
3. Open **Project > Build options > Linker settings** and add `winmm`.
4. Choose **Build > Rebuild**, then **Run**.

The program uses the Windows sound API, so it runs on Windows only.

## Computer graphics topics used

- Translation, scaling, rotation and reflection
- DDA line, Bresenham line and midpoint circle algorithms (station clock)
- Alpha blending, scissor clipping and a 2D camera
- State machines for people and vehicles
