# P2UNLOCK

**P2UNLOCK** is a Windows x64 utility for NVIDIA P104-100 and P104-101 mining GPUs. It can request PCIe link widths of x8 or x16, enable PCIe Gen2, inspect the negotiated link, and run a CUDA bandwidth test.

**Status: Beta.** Results depend on the GPU, the card's PCB layout, populated components, motherboard, PCIe slot, upstream bridge, firmware, and NVIDIA driver in use.

## Features

- Request PCIe link width: **x8** or **x16**.
- Request PCIe link speed: **Gen2**.
- Inspect the GPU and upstream PCIe link, including negotiated speed, width, and link-training state.
- Run a CUDA host/device bandwidth test.
- Use the interactive terminal UI or the command-line interface.
- Optionally install a Windows service that starts with Windows and reapplies the saved profile.

Driver compatibility and the recommended Gen2 setup are documented in the [latest release notes](https://github.com/kagenouReal/P2UNLOCK/releases/latest).

## Supported hardware and system requirements

- NVIDIA **P104-100** (`10DE:1B87`) or **P104-101** (`10DE:1BC7`).
- Windows 10 or Windows 11, 64-bit.
- Administrator privileges.
- Secure Boot disabled for the documented setup.
- An iGPU or another GPU for display output is recommended because many P104 mining cards do not provide normal display output.

## PCIe width and physical card requirements

The `width 8` and `width 16` commands request a PCIe link width. They do **not** create physical PCIe lanes or add missing components to the graphics card.

Many P104 mining cards are encountered operating at **PCIe x4**. On a card whose PCB is populated only for x4, enabling the additional lanes requires the corresponding PCB routing and AC-coupling capacitors to be present and functional. The additional-lane requirements from an x4 starting point are:

| Requested width | Additional lanes over x4 | AC-coupling capacitors for those lanes |
| --- | ---: | ---: |
| **x8** | 4 | 8 |
| **x16** | 12 | 24 |

Each additional PCIe lane uses two AC-coupling capacitors. The v0.2 hardware notes list **0402, 220 nF, X7R, 16 V** as the commonly used component specification for these positions. Exact board requirements can vary by card model and PCB revision.

Some ASUS and Inno3D board variants may already have the required capacitors populated from the factory. Do not assume this from the brand name alone: the exact card model and PCB revision matter. **Do not add components to positions that are already populated.** P2UNLOCK does not inspect the PCB, detect capacitor population, or verify any physical card modification. This README is not a board-rework or soldering guide; have any required PCB inspection or repair handled by a qualified technician.

The motherboard side must also provide enough electrically connected lanes. A physical x16 slot is not necessarily wired for x16 operation. The final negotiated width is limited by the complete PCIe path, including the card, slot wiring, CPU/root port, and upstream bridge. For example, an upstream path limited to x8 cannot negotiate x16 even when `width 16` is requested.

Use `status` after applying a width request and check the negotiated width reported for **both the GPU and its upstream bridge**. A requested width is not proof that the link trained at that width.

## Download

Get the Windows application package from [GitHub Releases](https://github.com/kagenouReal/P2UNLOCK/releases/latest).

Extract the complete archive before running the program. Keep the `drivers` directory next to `P2UNLOCK.exe`; the application expects the bundled `drivers/SvIoCtrlx64.sys` file to be available there.

## Quick start

1. Download and extract the P2UNLOCK Windows x64 package.
2. Open the extracted folder in Windows Terminal, PowerShell, or Command Prompt.
3. Run `P2UNLOCK.exe` as Administrator.
4. With no command-line arguments, P2UNLOCK opens its interactive terminal UI. Use **Up/Down** to select an action, **Enter** to run it, and **Q** to quit.
5. Choose **Status** to inspect the current link, **Enable Gen2** to request Gen2, or **Set width x8/x16** to request a link width.

You can also run commands directly from an Administrator terminal.

## Command-line usage

```powershell
# Show available commands
.\P2UNLOCK.exe help

# Read the current PCIe profile and link status
.\P2UNLOCK.exe status

# Request Gen2
.\P2UNLOCK.exe gen 2

# Request a PCIe link width
.\P2UNLOCK.exe width 8
.\P2UNLOCK.exe width 16

# Run the CUDA bandwidth test
.\P2UNLOCK.exe bw

# Install or remove the auto-start Windows service
.\P2UNLOCK.exe install
.\P2UNLOCK.exe uninstall
```

`width` and `gen` control independent settings. A width request does not select the link generation, and enabling Gen2 does not force x8 or x16. Width can be requested independently of Gen2. Use `status` to check the actual negotiated link on both the GPU and its upstream bridge.

The `bw` command requires a working NVIDIA driver and CUDA-capable GPU environment. It is a measurement tool, not a stability test.

## Windows service

`P2UNLOCK.exe install` copies the application and its bundled Seavo driver into the P2UNLOCK program directory, registers the **P2UNLOCK** Windows service, and configures it to start automatically with Windows. The service uses the saved PCIe profile.

Use `P2UNLOCK.exe uninstall` to stop and remove the service, saved profile, and installed files. **Restart Windows after uninstalling** to return to the stock PCIe state.

## Driver notes

P2UNLOCK uses the bundled **Seavo** kernel driver (`SvIoCtrlx64.sys`) for low-level PCIe and physical-memory access. This is separate from the NVIDIA display driver and any P104-specific NVIDIA driver patch.

The application checks the bundled Seavo driver's SHA-256 before loading it. This detects an unexpected or modified driver file; it does not make a third-party kernel driver risk-free. Only use P2UNLOCK packages obtained from the official repository or its releases, and do not replace the bundled Seavo driver with an unrelated copy.

For the NVIDIA driver version, Qi Fix package, and current Gen2 compatibility notes, see the [latest release](https://github.com/kagenouReal/P2UNLOCK/releases/latest). Do not assume that every NVIDIA driver modification behaves the same way.

## Building from source

Build the Windows x64 application with CMake 3.20 or newer and Visual Studio 2022:

```powershell
cmake --preset windows-msvc-x64
cmake --build --preset windows-msvc-x64 --config Release
```

The build places `P2UNLOCK.exe` in the build output and copies the bundled Seavo driver into the adjacent `drivers` directory.

## License

P2UNLOCK is distributed under the [MIT License](LICENSE).
