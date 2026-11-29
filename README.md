# P2UNLOCK

[![Build](https://github.com/kagenouReal/P2UNLOCK/actions/workflows/build.yml/badge.svg)](https://github.com/kagenouReal/P2UNLOCK/actions/workflows/build.yml)

P2UNLOCK is a Windows utility and auto-start service for NVIDIA P104-100 and P104-101 cards. It configures PCIe link width (x8 or x16) and link speed (Gen1 or Gen2).

**Status: Beta**

## Download

Download `P2UNLOCK-windows-x64-v0.2.0.zip` from the [Releases](https://github.com/kagenouReal/P2UNLOCK/releases) page. The ZIP contains `P2UNLOCK.exe` and the required Seavo driver.

## Requirements

- Windows 10 or 11, 64-bit.
- One supported P104-100 or P104-101 card.
- Administrator privileges and Secure Boot disabled.
- An iGPU or another GPU for display output.
- **Gen2 requires NVIDIA 582.99 DCH with Qi Fix 0.2.** Do not run `gen 2` with an unpatched driver.

## Gen2 driver setup

1. Remove the previous NVIDIA driver with DDU in Safe Mode, then restart.
2. Download the [NVIDIA 582.99 DCH driver](https://us.download.nvidia.com/Windows/Quadro_Certified/582.99/582.99-quadro-rtx-desktop-notebook-win10-win11-64bit-international-dch-whql.exe) and extract it with 7-Zip.
3. Download `582.99-qi-p104-gen2-minimal.zip` (Qi Fix 0.2) from the release assets and extract it into the same folder, replacing the existing files. If the patch is not listed in the release assets, do not proceed with Gen2.
4. Run `setup.exe` and restart Windows.
5. Device Manager should show the P104 with **Qi Fix 0.2**, driver version **32.0.15.8299**.

## Quick start

Open an Administrator terminal in the extracted folder:

```powershell
.\P2UNLOCK.exe scan
.\P2UNLOCK.exe install
.\P2UNLOCK.exe width 8
.\P2UNLOCK.exe gen 2
.\P2UNLOCK.exe status
.\P2UNLOCK.exe bw
```

`install` copies P2UNLOCK to Program Files and registers and starts the auto-start service. The `width` and `gen` commands save and apply the selected profile.

## Commands

| Command | Description |
| --- | --- |
| `scan` | Inspect the P104 and its upstream PCIe link. |
| `install` | Install P2UNLOCK and start the service. |
| `width 8\|16` | Set the requested PCIe link width. |
| `gen 1\|2` | Set the PCIe link generation. |
| `status` | Show the saved profile and current link state. |
| `bw` | Measure CUDA transfer bandwidth. |
| `uninstall` | Remove the service, profile, and installed files. |

## Notes

- Software cannot create PCIe lanes. x8 and x16 require the additional lanes to be physically enabled and electrically sound. The slot and upstream port also limit the negotiated width.
- GPU-Z may show x16 as the card's declared maximum. The value after `@` is the actual negotiated link.
- Restart Windows after uninstalling to return fully to the stock link configuration.
- `bw` requires a working NVIDIA CUDA driver.

## Build from source

Requires CMake 3.20 or newer and Visual Studio 2022.

```powershell
cmake --preset windows-msvc-x64
cmake --build --preset windows-msvc-x64 --config Release
```

## Safety

P2UNLOCK uses a kernel driver with physical-memory access and changes PCIe configuration registers. These operations carry system and hardware risks. Use the tool only on hardware you own and at your own risk.

The bundled `SvIoCtrlx64.sys` is a third-party driver from the [LOLDrivers catalog](https://www.loldrivers.io/drivers/8d2f15a5-e71a-47ba-a391-55d1a1962368/); it is not developed by this project.

## Credits

Thanks to Qi, Hinata, GreenDamTan, and Rain Candy for their related research and contributions.

## License

[MIT License](LICENSE)
