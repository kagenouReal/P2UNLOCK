# P2UNLOCK

[![Build](https://github.com/kagenouReal/P2UNLOCK/actions/workflows/build.yml/badge.svg)](https://github.com/kagenouReal/P2UNLOCK/actions/workflows/build.yml)

P2UNLOCK is a Windows CLI tool and auto-start service for NVIDIA P104-100 and P104-101 cards. It can request a wider PCIe link (x8/x16) and, independently, Gen2 link speed.

**Status: Beta**

## Download

Get `P2UNLOCK-windows-x64-v0.2.0.zip` from the [latest release](https://github.com/kagenouReal/P2UNLOCK/releases). It contains `P2UNLOCK.exe` and the bundled Seavo driver.

## Requirements

- Windows 10 or 11, 64-bit.
- One NVIDIA P104-100 or P104-101 card.
- Administrator privileges and Secure Boot disabled.
- An iGPU or another GPU for display output.

Gen2 is optional. **To use `gen 2`, install NVIDIA 582.99 DCH with Qi Fix 0.2 first.** Width changes can be used at Gen1 without enabling Gen2.

## Gen2 driver

1. Remove the current NVIDIA driver with DDU in Safe Mode, then restart.
2. Download [NVIDIA 582.99 DCH](https://us.download.nvidia.com/Windows/Quadro_Certified/582.99/582.99-quadro-rtx-desktop-notebook-win10-win11-64bit-international-dch-whql.exe) and extract it with 7-Zip.
3. Download `582.99-qi-p104-gen2-minimal.zip` (Qi Fix 0.2) from the release assets. Extract it into the same folder and replace the existing files.
4. Run `setup.exe` and restart Windows.
5. Device Manager should show the P104 with **Qi Fix 0.2**, driver version **32.0.15.8299**.

[NVIDIA-patcher](https://github.com/dartraiden/NVIDIA-patcher) has a different purpose: its Windows instructions provide 3D-acceleration patches for mining cards, including P1XX driver builds such as 582.66. That is not the same as the WDDM changes used by this Gen2 setup. **Do not use the 582.66 3D patch as a replacement for Qi Fix 0.2 when running `gen 2`.**

## Quick start

Run from an Administrator terminal in the extracted folder:

```powershell
.\P2UNLOCK.exe scan
.\P2UNLOCK.exe install
.\P2UNLOCK.exe width 16
.\P2UNLOCK.exe gen 2
.\P2UNLOCK.exe status
.\P2UNLOCK.exe bw
```

The width and generation settings are independent. To use x8/x16 at Gen1, run `width 8` or `width 16` and skip `gen 2`.

`install` copies P2UNLOCK to Program Files and registers the auto-start service.

## Commands

| Command | Description |
| --- | --- |
| `scan` | Inspect the GPU and upstream PCIe link. |
| `install` | Install P2UNLOCK and start the service. |
| `width 8\|16` | Request x8 or x16 link width. |
| `gen 1\|2` | Set Gen1 or Gen2 link speed. |
| `status` | Show the saved profile and link state. |
| `bw` | Measure CUDA transfer bandwidth. |
| `uninstall` | Remove the service, profile, and installed files. |

## PCIe width

P104 cards commonly start at PCIe Gen1 x4. P2UNLOCK can request x8 or x16, but software cannot create physical lanes. The negotiated width depends on the card's PCB, lane routing, AC-coupling capacitors, and the upstream PCIe slot.

Each additional lane needs two AC-coupling capacitors. If the pads are unpopulated, the common x16 modification uses **24 × 0402, 220 nF, X7R, 16 V capacitors** across the 12 additional lanes. The x8 modification needs four additional lanes (eight capacitors).

Some board variants, including certain ASUS and Inno3D cards, may already have the required capacitors fitted. Check the actual PCB and revision before modifying anything; do not solder components that are already present. Hardware work is not covered by this project.

GPU-Z may show x16 as the declared maximum. The value after `@` is the negotiated link width and speed.

## Supported GPUs

This build accepts NVIDIA P104-100 (`10DE:1B87`) and P104-101 (`10DE:1BC7`) only. Other GPUs are rejected by device validation.

The register-level approach may be useful as a starting point for other hardware. Fork the project and adapt it for your own GPU; support for other devices is outside the scope of this build.

## Build

Requires CMake 3.20 or newer and Visual Studio 2022.

```powershell
cmake --preset windows-msvc-x64
cmake --build --preset windows-msvc-x64 --config Release
```

## Safety

P2UNLOCK uses a third-party kernel driver with physical-memory access and modifies PCIe configuration registers. The bundled Seavo driver is SHA-256 checked before loading, but it is not developed by this project. Use the tool only on hardware you own and at your own risk.

## Credits

**Driver patch:** Qi Fix 0.2 is a separate NVIDIA 582.99 DCH driver modification. Thanks to **Qi, Hinata, GreenDamTan, and Rain Candy** for their work on that driver patch. These credits refer to the driver patch, not to P2UNLOCK's source code.

## License

[MIT License](LICENSE)
