# Mini Pick-to-Light Cabinet (ESP32)

A prototype of a **pick-to-light tool cabinet**: the operator selects a tool, the LED of its slot lights up, and an RFID badge confirms that the tool was taken or returned. Every event is logged in a database.

It reproduces, at small scale, the kind of guidance system used in industrial workshops to find the right tool quickly and avoid mistakes.

**Simulation (Wokwi):** https://wokwi.com/projects/483425579185216513

## How it works

1. The operator requests a tool (serial command in the simulation, web page in the final version).
2. The LED of the matching slot lights up: **green** to take a tool, **blue** to return it.
3. The operator scans the tool's RFID tag.
4. A correct tag turns the LED off and logs the event. A wrong tag triggers a red blink and a buzzer.
5. If nobody scans a tag within 30 s, the request times out.

## State machine

| State | What happens | Next state |
| --- | --- | --- |
| IDLE | All LEDs off, waiting for a request | REQUESTED |
| REQUESTED | LED of the slot on, waiting for a badge | IDLE (correct tag or timeout), ERROR (wrong tag) |
| ERROR | Red blink and buzzer for 2 s | REQUESTED |

## Hardware (planned)

| Component | Role |
| --- | --- |
| ESP32 DevKit (WROOM-32) | Controller and WiFi |
| WS2812B LED strip, 5 V | One LED per slot |
| RC522 RFID reader + MIFARE tags | Tool identification |
| 5 V / 3 A power supply | LED power (common ground with the ESP32) |
| Buzzer, push buttons | Audio feedback, manual inputs |

The RC522 runs on **3.3 V only**.

## Pinout (simulation)

| Signal | GPIO |
| --- | --- |
| LED strip data | 4 |
| Button "Badge OK" | 13 |
| Button "Mauvais badge" | 14 |
| Buzzer | 27 |

## Run the simulation

1. Open the Wokwi project and press Play.
2. Open the serial monitor and use these commands:

| Command | Effect |
| --- | --- |
| `take N` | Request tool N (green LED) |
| `return N` | Request the return of tool N (blue LED) |
| `scan N` | Simulate scanning the tag of tool N |
| `cancel` | Cancel the current request |
| `status` | Show the state of every tool |

The **Badge OK** button simulates a correct scan, and **Mauvais badge** simulates a wrong tag. The RFID reader is replaced by these inputs in the simulation.

Example: `take 3`, press **Mauvais badge** (error), then press **Badge OK**. The log shows `tool=3 action=RETRAIT result=OK`.

## Repository structure

| File | Content |
| --- | --- |
| `sketch.ino` | ESP32 firmware (Arduino framework) |
| `diagram.json` | Wokwi circuit |
| `libraries.txt` | Libraries used by the Wokwi project |

## Roadmap

- [x] Specification (cahier des charges)
- [x] GitHub repository and Wokwi project
- [ ] Phase 1: state machine validated in the simulation
- [ ] Phase 2: WiFi and HTTP requests
- [ ] Phase 3: RFID reading (RC522) and tag-to-tool mapping
- [ ] Phase 4: PHP / MySQL backend and web page
- [ ] Phase 5: full integration and error handling
- [ ] Phase 6: cabinet construction and demo
- [ ] Phase 7: wiring diagram, photos and demo video

## Author

[@yasmeensaad-cell](https://github.com/yasmeensaad-cell), student in Embedded Systems & IoT at ISSAT Sousse.
