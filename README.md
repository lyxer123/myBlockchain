# LeapChain ESP32 Demo

This project implements the core LeapChain construction from
`LeapChain: Efficient Blockchain Verification for Embedded IoT`.

It is an ESP-IDF project targeting ESP32-S3 boards with 16 MB flash and PSRAM
such as ESP32-S3 N16R8. The reusable C++ component in
`components/leapchain` implements:

- SHA-256 hashing for block data and block headers.
- The LeapChain block header: `prev_hash`, `leap_hash`, `data_hash`, `nonce`.
- Deterministic leap width selection from block height and base `b`.
- Infix proof construction and verification for block inclusion.
- Suffix proof construction and verification for constant-difficulty PoW.
- A small mined demo chain for embedded testing.

The ESP-IDF app is split into focused components under `components/`:

- `EnergyTrade`: smart-grid energy trade records serialized into LeapChain block bodies.
- `RollingBlockStore`: a rolling LittleFS block store backed by a custom 16 MB partition table.
- `WifiExchange`: optional LAN block announcements over WiFi UDP broadcast.
- `LeapChain`: the reusable blockchain proof and hashing core.

## Run on ESP32

```powershell
powershell -ExecutionPolicy Bypass -NoProfile -Command `
  "`$env:IDF_TOOLS_PATH='C:\Espressif\tools'; `
  . 'C:\esp\v6.0.1\esp-idf\export.ps1'; `
  python 'C:\esp\v6.0.1\esp-idf\tools\idf.py' set-target esp32s3; `
  python 'C:\esp\v6.0.1\esp-idf\tools\idf.py' build"
```

To flash and monitor, run the same ESP-IDF environment setup and then:

```powershell
idf.py -p COMx flash monitor
```

Replace `COMx` with the serial port for your board.

Default settings are in `main/app_main.cpp` and `sdkconfig.defaults`:

- `LEAPCHAIN_BASE=4`
- `LEAPCHAIN_POW_BITS=10`
- `LEAPCHAIN_STORE_CAPACITY=512`
- `LEAPCHAIN_PSRAM_BATCH=16`
- `LEAPCHAIN_WIFI_PORT=33333`
- `LEAPCHAIN_WIFI_SSID=""`
- `LEAPCHAIN_WIFI_PASS=""`

Increase `LEAPCHAIN_POW_BITS` for a stronger demo PoW. Keep it small on
microcontrollers, because the demo mines blocks locally at boot.

WiFi exchange is disabled unless `LEAPCHAIN_WIFI_SSID` is set at compile time.
For example, add compile definitions in `main/CMakeLists.txt` or pass them from
your local build configuration.

## Run the Reference Script

The Python script mirrors the C++ proof logic and can be run without an ESP32:

```powershell
python .\tools\reference_demo.py
```

It prints the infix proof path, suffix proof path, and verification result.

## Notes

The paper discusses variable PoW difficulty as an extension by counting blocks
proportional to difficulty. This demo follows the paper's evaluation
simplification: a constant target represented by a fixed number of leading zero
bits in the SHA-256 block-header hash.
