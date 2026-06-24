# WSN Sensor Node — RIOT OS

A wireless sensor network application built on top of [RIOT OS](https://www.riot-os.org/). The node reads temperature and pressure data from a BME688 sensor, compresses it, and sends it over IPv6/UDP to a peer node. Incoming messages are acknowledged and trigger LED feedback.

---

## What it does

- Reads temperature and barometric pressure from a **BME688** sensor on startup
- Compresses the measurement data before transmission to reduce packet size
- Sends the compressed reading over **UDP/IPv6** (6LoWPAN) to a configured destination address
- Listens for incoming messages in a dedicated receiver thread and toggles an LED on receipt
- A button interrupt triggers an immediate send of the last reading

The `util/` folder contains two shared modules used by the application:

- **`packet_compression`** — compresses and decompresses temperature and pressure values into compact fixed-width representations, with three selectable resolution modes
- **`udp`** — a multi-hop UDP forwarding engine supporting a linear chain topology (Sink → Node2 → Node3 → Node4), with whitelist-based packet filtering, measurement aggregation, and command forwarding

---

## Hardware

| Component | Detail |
|---|---|
| Board | Custom WSN node |
| Sensor | BME688 (temperature, pressure, humidity, gas) |
| Radio | IEEE 802.15.4 (via RIOT's `gnrc` network stack) |
| Interface | Button (`BTN0`) for manual send trigger, LEDs for visual feedback |

---

## Project Structure

```
good/
├── Makefile                  # Build configuration
├── main.c                    # Application entry point
└── util/
    ├── Makefile
    ├── packet_compression.c  # Data compression / decompression
    ├── packet_compression.h
    ├── udp.c                 # Multi-hop UDP forwarding engine
    └── udp.h
```

---

## Building

Make sure `RIOTBASE` points to your local RIOT installation. It defaults to:

```
$(CURDIR)/../../RIOT
```

To build:

```bash
make
```

To flash onto the board:

```bash
make flash
```

To open a serial monitor:

```bash
make term
```

---

## Configuration

A few things you may want to adjust before building:

**Destination address** — set in `main.c`:
```c
#define DEST_ADDR "fe80::ec96:abd2:72af:8a00"
```

**UDP port** — also in `main.c`:
```c
#define PORT 8234
```

**Compression resolution** — pass a flag at compile time to trade off packet size vs. precision:

| Flag | Temp bits | Pressure bits | Total |
|---|---|---|---|
| *(default)* | 14 | 17 | ~31 bits |
| `-DRES_MODE_2` | 11 | 13 | ~24 bits |
| `-DRES_MODE_3` | 7 | 10 | ~17 bits |

Example:
```bash
make CFLAGS="-DRES_MODE_2"
```

**Node role** in `util/udp.c` — define one of `SINK`, `NODE2`, `NODE3`, or `NODE4` to set the node's position in the forwarding chain and configure the correct neighbour addresses.

---

## How the UDP module works

The `util/udp` module runs a background event loop (`_fwd_eventloop`) that handles all incoming packets. Each node only accepts packets from its immediate neighbours (whitelisted by IPv6 address). When a measurement packet arrives, the node appends its own sensor reading and forwards the bundle toward the sink. Commands (like `START_MEASUREMENT`) flow in the opposite direction, from sink to leaf nodes.

Duplicate detection is handled via a `message_counter` field in the packet header — packets with the same or older counter values are silently dropped.

---

## Notes

- The BME688 is initialised once at startup before the receiver thread is launched. If the sensor fails to initialise or read, the program exits early with an error code.
- The receiver thread runs at `THREAD_PRIORITY_MAIN - 1`, giving it higher priority than the main loop.
- `DEBUG_OWN` can be defined at compile time to enable verbose debug output from the UDP module.
