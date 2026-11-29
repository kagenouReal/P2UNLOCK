# P2UNLOCK

[![Build](https://github.com/kagenouReal/P2UNLOCK/actions/workflows/build.yml/badge.svg)](https://github.com/kagenouReal/P2UNLOCK/actions/workflows/build.yml)

P2UNLOCK is a Windows x64 CLI utility and auto-start service for NVIDIA P104-100 and P104-101 mining GPUs. It requests PCIe link widths of x8 or x16 and link speeds of Gen1 or Gen2.

**Status: Beta**

## Download

Download the Windows x64 package from the [Releases page](https://github.com/kagenouReal/P2UNLOCK/releases). The tool ZIP contains `P2UNLOCK.exe` and the bundled Seavo driver.

The Qi Fix driver package is a separate release asset. It is only required when using Gen2. The corrected package is named `582.99-qi-p104-gen2-simple.zip`.

## Two independent settings

P2UNLOCK controls link width and link speed separately:

- **Width** (`width 8` or `width 16`) requests the number of PCIe lanes.
- **Generation** (`gen 1` or `gen 2`) requests the PCIe link speed.

Changing width does not enable Gen2. Changing generation does not add PCIe lanes. You can use x8 or x16 at Gen1 and leave the Gen2 setting untouched.

## Requirements

- Windows 10 or Windows 11, 64-bit.
- NVIDIA P104-100 or P104-101.
- Administrator privileges.
- Secure Boot disabled.
- An iGPU or another GPU for display output.

## Quick start

Extract the ZIP, open an Administrator terminal in the extracted folder, then run:

```powershell
.\P2UNLOCK.exe scan
.\P2UNLOCK.exe install
.\P2UNLOCK.exe width 16
.\P2UNLOCK.exe gen 2
.\P2UNLOCK.exe status
.\P2UNLOCK.exe bw
```

For x16 at Gen1, run `width 16` and **skip** `gen 2`. Use `width 8` instead if your card, capacitors, or upstream slot only support x8.

`install` copies P2UNLOCK to Program Files and registers its auto-start Windows service.

## Gen2 driver requirement

**The `gen 2` command requires NVIDIA 582.99 DCH with Qi Fix 0.2 installed.** Do not run `gen 2` with an unpatched driver or with a different mining-card 3D patch.

1. Use DDU in Safe Mode to remove the current NVIDIA driver, then restart Windows.
2. Download the official [NVIDIA 582.99 DCH driver](https://us.download.nvidia.com/Windows/Quadro_Certified/582.99/582.99-quadro-rtx-desktop-notebook-win10-win11-64bit-international-dch-whql.exe).
3. Extract the driver package with 7-Zip.
4. Download `582.99-qi-p104-gen2-simple.zip` (Qi Fix 0.2) from the P2UNLOCK release assets. Extract it into the extracted NVIDIA driver folder and choose **Replace all**. The archive uses the driver folder structure, so it overlays the original files.
5. Run `setup.exe` from that folder and restart Windows.
6. In Device Manager, confirm that the P104 driver identifies **Qi Fix 0.2** and reports version **32.0.15.8299**.

The previous Qi archive could cause the installer error **“Required files are missing”** because it omitted four files referenced by `DisplayDriver.nvi`: `flxconnect64.dll`, `flxcore64.dll`, `grid-proxy-credentials.ps1`, and `grid-third-party-licenses.txt`. The corrected `simple` archive includes these files and the required `setup.cfg` configuration. Keep the original NVIDIA driver folder intact and apply the archive as an overlay; do not replace the `Display.Driver` folder itself.

The Qi driver modification is separate from P2UNLOCK. It provides the WDDM driver path required by this project's Gen2 workflow. Width-only use at Gen1 does not require enabling Gen2.

## Why Qi Fix 0.2 is required (not NVIDIA-patcher)

[NVIDIA-patcher](https://github.com/dartraiden/NVIDIA-patcher) has a different goal: its published project description is to add 3D acceleration support to mining GPUs. Its Windows guide selects patched driver versions according to the GPU used for display output. That 3D-enablement path is not interchangeable with the WDDM changes required by P2UNLOCK's Gen2 workflow.

The difference is visible in the specific driver packages compared for this project:

| Area | NVIDIA-patcher 582.66 P1XX 3D patch | Qi Fix 0.2 on NVIDIA 582.99 |
| --- | --- | --- |
| INF entry | `nvaci.inf:483-484` and `18471-18472` register P104 as GTX 1070/1080. | `nvac.inf:2389` calls `raincandy_unlock_wddm_mode_addreg`. |
| WDDM settings | `nvaci.inf:9992-9993` sets `AdapterType=1` and `EnableMsHybrid=1`. It does not set `GridLicensedFeatures=15`; the `11219` block is only a `DelReg`. | `nvac.inf:18723-18726` sets `AdapterType=1`, `EnableMsHybrid=1`, and `GridLicensedFeatures=15`. |
| Display INF | No P104 entry in `nv_dispi.inf`. | `nv_disp.inf:338-361` comments the P104 entries out of the normal display path. |
| Kernel patch | Uses a different `nvlddmkm.sys` patch (signature begins `89617F75`). | Uses the Qi WDDM-related `nvlddmkm.sys` patch (signature begins `5414A7C1`). |

In the 582.66 package examined here, the 3D patch could enable rendering, but the PCIe link still retrained to Gen1 x4 under rendering load. It did not provide the WDDM behavior needed to keep the Gen2 link in this P2UNLOCK setup. Qi Fix 0.2 changes that driver path, which is why **P2UNLOCK requires the 582.99 + Qi Fix 0.2 combination for `gen 2`**.

An original-driver workaround was also examined, but it was not retained: the driver and link-control paths could compete, and watchdog/retraining during rendering could drop the link back to Gen1 x4. This project documents the Qi 582.99 path for Gen2 rather than recommending that unreliable route.

The INF paths and line numbers above refer to the specific 582.66 and 582.99 packages inspected; they can change in other builds. NVIDIA-patcher's published driver matrix also changes between releases and display configurations. NVIDIA-patcher remains useful for its 3D-acceleration purpose, but it is not a substitute for Qi Fix 0.2 in this P2UNLOCK Gen2 workflow.

## PCIe width and hardware requirements

P104 mining cards are commonly encountered running at **PCIe Gen1 x4**. P2UNLOCK can request x8 or x16, but software cannot create physical PCIe lanes. The final negotiated width depends on the card's PCB routing, populated AC-coupling capacitors, motherboard/slot wiring, and other parts of the PCIe link.

Each additional PCIe lane requires two AC-coupling capacitors:

| Target width from x4 | Additional lanes | Capacitors needed |
| --- | ---: | ---: |
| x8 | 4 | 8 |
| x16 | 12 | 24 |

For boards with empty capacitor positions, the commonly used component is **0402, 220 nF, X7R, 16 V**. The x16 modification requires 24 capacitors across the 12 additional lanes; x8 requires eight across four lanes.

Some ASUS and Inno3D board variants may already have the required capacitors populated from the factory. Check the exact card model and PCB revision before doing any hardware work. **Do not solder capacitors onto positions that are already populated.** P2UNLOCK does not perform or verify this physical modification.

The motherboard and slot must also provide enough electrically connected lanes. A physical x16 slot is not necessarily wired for x16 operation. In GPU-Z, the value before `@` is the reported link capability; the value after `@` shows the current negotiated link width and speed.

## Commands

| Command | Description |
| --- | --- |
| `scan` | Inspect the GPU and upstream PCIe link. |
| `install` | Install P2UNLOCK and register/start its service. |
| `width 8` / `width 16` | Request x8 or x16 link width. |
| `gen 1` / `gen 2` | Request Gen1 or Gen2 link speed. |
| `status` | Show the saved profile and link state. |
| `bw` | Measure CUDA transfer bandwidth. |
| `uninstall` | Remove the service, profile, and installed files. |

## Supported GPUs and forks

This build accepts only these PCI device IDs:

- **P104-100** — `10DE:1B87`
- **P104-101** — `10DE:1BC7`

Other GPUs are intentionally rejected by device validation. The register-level approach may be adaptable to other hardware, but this project does not claim compatibility with other GPUs. You are welcome to fork the source, research the target card, and maintain a separate build for other devices.

## Build

Requires CMake 3.20 or newer and Visual Studio 2022.

```powershell
cmake --preset windows-msvc-x64
cmake --build --preset windows-msvc-x64 --config Release
```

## Security

P2UNLOCK uses the third-party Seavo kernel driver for low-level physical-memory access. Its SHA-256 is checked before loading so the tool can reject a file that does not match the expected driver. Hash verification checks file integrity; it does not make a third-party driver risk-free. Review the driver and use P2UNLOCK only on hardware you own.

## Qi driver patch credits

Gen2 support depends on the separate **NVIDIA 582.99 DCH + Qi Fix 0.2** driver modification. Thanks to **Qi, Hinata, GreenDamTan, and Rain Candy** for creating and contributing to that driver patch.

These credits apply **only to the Qi driver patch**. They are not credits for P2UNLOCK's source code or software development.

## License

[MIT License](LICENSE)
