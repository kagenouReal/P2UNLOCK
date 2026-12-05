# P2UNLOCK

**P2UNLOCK** is a Windows x64 utility for NVIDIA P104-100 and P104-101 mining GPUs. It requests PCIe link-width changes, enables PCIe Gen2, reports the active GPU and upstream link, and provides a CUDA bandwidth measurement.

**Status: Beta.** Results depend on the GPU, its PCB and populated components, the motherboard and slot wiring, the CPU/root port, the upstream bridge, firmware, and the NVIDIA driver.

## Features

- Request PCIe link width **x8** or **x16**.
- Request PCIe **Gen2** operation.
- Inspect the GPU and upstream PCIe link, including maximum capability, negotiated speed and width, and link-training state.
- Run a CUDA host/device bandwidth test.
- Use an interactive terminal UI (TUI) or the command-line interface (CLI).
- Optionally install a Windows service that starts with Windows and applies the saved PCIe profile.

Driver compatibility and version-specific Gen2 behavior are documented in the [release notes](https://github.com/kagenouReal/P2UNLOCK/releases).

## Supported GPUs and requirements

- NVIDIA **P104-100** (`10DE:1B87`) or **P104-101** (`10DE:1BC7`).
- Windows 10 or Windows 11, 64-bit.
- Administrator privileges.
- Secure Boot disabled for the documented setup.
- An iGPU or another GPU for display output is recommended because many P104 mining cards do not provide normal display output.

## PCIe width and physical hardware

The `width 8` and `width 16` commands request a negotiated PCIe link width. They do not create physical lanes or add missing components to the card.

Many P104 mining cards are configured for PCIe x4. To reach a wider physical link, the card must have the required PCB routing and AC-coupling components for those additional lanes. From an x4 starting point, the additional-lane requirements are:

| Requested width | Additional lanes over x4 | AC-coupling capacitors for those lanes |
| --- | ---: | ---: |
| **x8** | 4 | 8 |
| **x16** | 12 | 24 |

Each PCIe lane uses a pair of AC-coupling capacitors. These counts describe the additional lanes from an x4 starting point; the exact component layout and populated positions vary by card model and PCB revision. Some ASUS and Inno3D variants may already have components populated from the factory, but the brand name alone does not confirm this. Have the exact PCB inspected by a qualified technician before any board-level work. P2UNLOCK does not inspect the PCB or verify component population.

The motherboard path must also support the requested width. A physical x16 slot is not necessarily wired for x16; the negotiated link is limited by the card, slot wiring, CPU/root port, and upstream bridge. For example, an upstream path whose maximum is x8 cannot negotiate x16.

### Verify the negotiated link

Use `status` after applying a width request and check the **active negotiated width** reported for both the GPU and its upstream bridge. The reported maximum capability is not the same as the active link.

P2UNLOCK also applies a separate x16 capability/declaration value. This declaration is not proof of a physical x16 connection. In GPU-Z, for example, `x16 2.0 @ x8 2.0` means the reported capability is x16 while the active negotiated link is x8. Trust the negotiated/active width shown by `status`, not the declaration alone.

## Download and quick start

Download the Windows x64 application package from [GitHub Releases](https://github.com/kagenouReal/P2UNLOCK/releases/latest).

1. Extract the complete application archive.
2. Keep the bundled `drivers` directory next to `P2UNLOCK.exe`. The application expects `drivers/SvIoCtrlx64.sys` to be present.
3. Open Windows Terminal or PowerShell as Administrator and enter the extracted folder.
4. Run `P2UNLOCK.exe` with no arguments to open the interactive TUI. Use **Up/Down** to move, **Enter** to select, and **Q** to quit.

The TUI provides Status, Enable Gen2, Set width x8, Set width x16, Bandwidth test, Install, and Uninstall.

## Command-line usage

Run the commands from an Administrator terminal:

```powershell
# Show supported commands
.\P2UNLOCK.exe help

# Read the current profile and PCIe link state
.\P2UNLOCK.exe status

# Request Gen2
.\P2UNLOCK.exe gen 2

# Request a PCIe link width
.\P2UNLOCK.exe width 8
.\P2UNLOCK.exe width 16

# Measure CUDA transfer bandwidth
.\P2UNLOCK.exe bw

# Install or remove the auto-start Windows service
.\P2UNLOCK.exe install
.\P2UNLOCK.exe uninstall
```

`width` and `gen` control independent settings: changing the width does not select the link generation, and enabling Gen2 does not force x8 or x16. Gen1 is the stock link-speed state; the CLI exposes `gen 2` to request Gen2.

`status` performs a read-only PCIe scan. It reports the saved profile and the GPU/upstream link state; it does not apply a new width or speed setting. The `bw` command requires a working NVIDIA driver and CUDA-capable GPU environment. It measures transfer bandwidth and is not a stability test.

## Windows service

`P2UNLOCK.exe install` copies the application and bundled Seavo driver into the P2UNLOCK program directory, registers the **P2UNLOCK** Windows service, and configures it to start automatically with Windows. The service uses the saved PCIe profile.

Use `P2UNLOCK.exe uninstall` to stop and remove the service, saved profile, and installed files. **Restart Windows after uninstalling** to complete the return to the stock PCIe state.

## Driver and security notes

P2UNLOCK uses the bundled **Seavo** kernel driver (`SvIoCtrlx64.sys`) for low-level PCIe and physical-memory access. This is separate from the NVIDIA display driver and from any P104-specific NVIDIA driver modification.

Before loading Seavo, P2UNLOCK checks the bundled driver's SHA-256 against the expected value and rejects a mismatch. This is an integrity check; it does not make a third-party kernel driver risk-free. Use packages obtained from the official repository or its releases, and do not replace the bundled Seavo driver with an unrelated copy.

For NVIDIA driver compatibility, the recommended Gen2 driver, and the current release-specific limitations, see the [release notes](https://github.com/kagenouReal/P2UNLOCK/releases).

## Building from source

Build the Windows x64 application with CMake 3.20 or newer and Visual Studio 2022:

```powershell
cmake --preset windows-msvc-x64
cmake --build --preset windows-msvc-x64 --config Release --parallel
```

The Windows build requires `drivers/SvIoCtrlx64.sys`; the build copies it next to `P2UNLOCK.exe`. The repository also provides a portable Linux core build for CI checks. CI build/smoke tests do not verify behavior on physical P104 hardware.

## License

P2UNLOCK is distributed under the [MIT License](LICENSE).
