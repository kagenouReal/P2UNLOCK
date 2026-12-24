# P2UNLOCK Linux Branch — PCIe x8 + Gen2 for NVIDIA P104-100

This branch adds **Linux support** to P2UNLOCK for NVIDIA P104-100 mining GPUs.

---

## What's new in this branch

### Linux kernel module (`p104x8.ko`)
- Unlocks PCIe x8 width via SBR (Secondary Bus Reset)
- Enables Gen2 speed (5.0 GT/s)
- Multi-card support (tested with 3× P104-100)

### Automation scripts
- `p104-x8-rescan-multi.sh` — full recipe: SBR → remove/rescan → rmmod/modprobe nvidia
- `p104-gen2-up.sh` — hold-loop: re-upgrades Gen2 every 5 minutes if dropped

### Systemd services
- `p104-x8-rescan.service` — runs recipe at boot (oneshot)
- `p104-gen2-up.service` — hold-loop service (runs indefinitely)

### Udev + modprobe rules
- Prevent nvidia from claiming P104 before the x8 recipe runs
- Ensure clean initialization on every boot

---

## Quick start

```bash
# Clone this branch
git clone -b linux-x8-gen2 https://github.com/YOUR_USERNAME/P2UNLOCK.git
cd P2UNLOCK/linux

# Install (as root)
sudo cp bin/p104x8.ko /lib/modules/$(uname -r)/kernel/drivers/video/
sudo cp bin/*.sh /usr/local/bin/
sudo cp systemd/*.service /etc/systemd/system/
sudo cp udev/*.rules /etc/udev/rules.d/
sudo cp modprobe.d/*.conf /etc/modprobe.d/

# Reload and enable
sudo systemctl daemon-reload
sudo udevadm control --reload-rules
sudo systemctl enable p104-x8-rescan.service
sudo systemctl enable p104-gen2-up.service

# Reboot
sudo reboot
```

After reboot, all P104-100 cards should be at **x8 + Gen2**.

---

## What works

| Feature | Status | Notes |
|---------|--------|-------|
| **PCIe x8 width** | ✅ Stable | All cards maintain 8 lanes |
| **PCIe Gen2 speed** | ⚠️ Unstable | Drops to Gen1 after ~5 min (hold-loop fixes) |
| **Multi-card** | ✅ Tested | 3× P104-100 + 1× GTX 1080 |
| **Auto-start** | ✅ Works | systemd services at boot |
| **Handle alive** | ✅ After rescan | SBR kills handle, remove/rescan rebirths |

---

## Known issues

### Gen2 instability (Pascal limitation)
- **Problem**: Gen2 speed drops back to Gen1 after ~5 minutes
- **Cause**: PCIe link training instability on Pascal architecture
- **Workaround**: `p104-gen2-up.service` re-upgrades every 5 minutes

### Xid 79 after SBR
- **Problem**: `nvidia-smi` shows "GPU has fallen off the bus"
- **Cause**: SBR kills nvidia handle on a bound card
- **Solution**: remove/rescan cycle rebirths the card with x8 preserved

---

## Documentation

See [`linux/README-LINUX.md`](linux/README-LINUX.md) for:
- Detailed installation instructions
- Manual usage (without systemd)
- Kernel module parameters and actions
- Troubleshooting guide
- Testing environment details

---

## Differences from Windows P2UNLOCK

| Feature | Windows | Linux (this branch) |
|---------|---------|---------------------|
| **Interface** | TUI/CLI (`P2UNLOCK.exe`) | Kernel module + scripts |
| **Driver** | Seavo (`SvIoCtrlx64.sys`) | `p104x8.ko` (custom) |
| **Auto-start** | Windows service | systemd services |
| **Multi-card** | ✅ Supported | ✅ Supported |
| **Gen2 stability** | ⚠️ Same issue | ⚠️ Same issue |

---

## Credits

- **Original P2UNLOCK (Windows)**: [kagenouReal/P2UNLOCK](https://github.com/kagenouReal/P2UNLOCK)
- **Linux port**: Илья + Hermes Agent (December 2026)
- **Tested on**: Debian 13, kernel 6.12.113, NVIDIA driver 580.196.07

---

## License

MIT License (same as original P2UNLOCK)