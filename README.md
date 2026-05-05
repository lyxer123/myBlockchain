# LeapChain ESP32 Demo

This project implements the core LeapChain construction from
`LeapChain: Efficient Blockchain Verification for Embedded IoT`.

It is a PlatformIO Arduino project for ESP32. The reusable C++ library in
`lib/LeapChain` implements:

- SHA-256 hashing for block data and block headers.
- The LeapChain block header: `prev_hash`, `leap_hash`, `data_hash`, `nonce`.
- Deterministic leap width selection from block height and base `b`.
- Infix proof construction and verification for block inclusion.
- Suffix proof construction and verification for constant-difficulty PoW.
- A small mined demo chain for embedded testing.

## Run on ESP32

```powershell
pio run -t upload
pio device monitor -b 115200
```

Default settings are in `platformio.ini`:

- `LEAPCHAIN_BASE=4`
- `LEAPCHAIN_DEMO_BLOCKS=96`
- `LEAPCHAIN_POW_BITS=10`

Increase `LEAPCHAIN_POW_BITS` for a stronger demo PoW. Keep it small on
microcontrollers, because the demo mines blocks locally at boot.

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

