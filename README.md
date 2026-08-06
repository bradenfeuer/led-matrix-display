# Smart LED Matrix Display

> ESP32-S3 · C++ · FreeRTOS · 2× chained 64×32 HUB75 P5 panels · custom KiCad PCB

![Demo](docs/images/demo.gif)

A Wi-Fi desk dashboard on a 128×32 RGB LED matrix: **Spotify now-playing** with a live progress bar and scrolling track/artist, **weather** (Open-Meteo), **Todoist tasks**, **stock quotes** (Finnhub), and an NTP-synced clock. Falls back to an animated aurora with a twinkling starfield when nothing is playing.

**📂 Source code:** [`firmware/matrix_dashboard/matrix_dashboard.ino`](firmware/matrix_dashboard/matrix_dashboard.ino) — FreeRTOS tasks, API clients, render loop, watchdogs · [`firmware/matrix_dashboard/images.h`](firmware/matrix_dashboard/images.h) — bitmap icons
**🔌 Hardware:** [`docs/images/schematic.png`](docs/images/schematic.png) · [`docs/images/pcb-layout.png`](docs/images/pcb-layout.png)

## Architecture

- **One FreeRTOS task per API**, all pinned to core 0, so the render loop on core 1 never blocks on network I/O
- **Mutex-protected shared state:** one mutex for data, one for HTTP, since the TLS client can't handle concurrent requests
- **Dirty-region rendering:** each screen zone repaints only when its data changes, eliminating flicker
- **Self-healing watchdogs:** Wi-Fi auto-reconnect, stale TLS connection reset, and a full `ESP.restart()` if no network call succeeds for 15 minutes

```
```mermaid
flowchart LR
    subgraph C0["CORE 0 — network tasks"]
        S["spotifyTask<br/>every 5 s"]
        W["weatherTask<br/>every 10 min"]
        T["todoTask<br/>every 60 s"]
        K["stockTask<br/>every 60 s"]
    end
    M{{"mutex-guarded<br/>shared state"}}
    subgraph C1["CORE 1 — render loop"]
        R["clock / date · weather<br/>Spotify (progress + scroll)<br/>tasks / stocks<br/>aurora + starfield idle"]
    end
    S --> M
    W --> M
    T --> M
    K --> M
    M --> R
```
```

## Hardware

| Part | Role |
|---|---|
| ESP32-S3 | Wi-Fi + dual-core MCU |
| 2× 64×32 HUB75 P5 panels | chained into one 128×32 display |
| 5V PSU | panel power (these panels pull real current) |
| Custom PCB (KiCad → JLCPCB) | replaces the jumper-wire prototype |

### The hard parts

This project's best lessons came from hardware failures, not code:

- **Sagging supply rails** — full-white frames browned out the panels; diagnosed supply sag under load and resized the power budget
- **Burned-out barrel connector** — the stock connector couldn't carry sustained panel current and cooked itself; replaced with screw terminals rated for the job
- **Signal integrity on jumper wires** — glitching pixels traced to crosstalk/ringing on loose HUB75 jumpers, which motivated designing a proper PCB

### Custom PCB

First board I've designed — KiCad, fabricated by JLCPCB. ESP32 socket, HUB75 header, screw-terminal power input with bulk decoupling (2× 470 µF + 100 nF), barrel-jack option, and 17 labeled test points for bring-up.

| Layout | 3D render | Schematic |
|---|---|---|
| ![](docs/images/pcb-layout.png) | ![](docs/images/pcb-3d-render.png) | ![](docs/images/schematic.png) |

## Build & flash

1. Arduino IDE with ESP32 board support
2. Libraries: `ESP32-HUB75-MatrixPanel-I2S-DMA`, `SpotifyArduino`, `ArduinoJson`
3. Fill in the credential `#define`s at the top of `matrix_dashboard.ino` (Wi-Fi, Spotify client ID/secret/refresh token, Todoist token, Finnhub key) — placeholders ship in the repo, keys never get committed
4. Flash and watch it boot

## Roadmap

- [ ] Assemble and validate the fabricated PCB (in transit from JLCPCB)
- [ ] Enclosure

---
*Braden Feuer · ECE @ UT Austin · [bradenfeuer.github.io](https://bradenfeuer.github.io)*
