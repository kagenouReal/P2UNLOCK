# P2UNLOCK for Linux — PCIe x8 + Gen2 unlock for NVIDIA P104-100

**Linux port of P2UNLOCK** — kernel module and automation scripts to unlock PCIe x8 width and Gen2 speed on NVIDIA P104-100 mining GPUs.

---

## What works

### ✅ PCIe x8 width
- **Stable**: all 3 cards maintain x8 (8 lanes) consistently
- **Method**: SBR (Secondary Bus Reset) + `p2width8_nogate` action
- **Result**: `nvidia-smi` shows `pcie.link.width.current = 8`

### ✅ PCIe Gen2 speed (5.0 GT/s)
- **Achievable**: cards reach Gen2 after remove/rescan cycle
- **Stability**: Gen2 may drop back to Gen1 after ~5 minutes (known Pascal issue)
- **Solution**: hold-loop service re-upgrades every 5 minutes

### ✅ Multi-card support
- **Tested**: 3× P104-100 + 1× GTX 1080 on dual Xeon E5-2620
- **Method**: sequential SBR → remove ALL → global rescan → rmmod/modprobe nvidia

### ✅ Auto-start at boot
- **systemd services**: `p104-x8-rescan.service` (oneshot) + `p104-gen2-up.service` (hold-loop)
- **udev rules**: prevent nvidia from claiming P104 before recipe runs
- **modprobe blacklist**: prevent auto-load of nvidia for P104 modalias

---

## What doesn't work (yet)

### ❌ Stable Gen2 without hold-loop
- Gen2 speed drops back to Gen1 after ~5 minutes
- Root cause: Pascal PCIe link training instability
- Workaround: `p104-gen2-up.service` re-upgrades every 5 minutes

### ❌ x8 + live handle without remove/rescan
- SBR kills the nvidia handle (Xid 79)
- Solution: remove/rescan cycle "rebirths" the card with x8 preserved

### ❌ Binary patch to nvidia.ko
- Tested: NOP patch in `rm_init_adapter` @ 0xd8cd70
- Result: broke both P104 and GTX 1080
- Conclusion: remove/rescan solves the problem without patching

---

## Installation

### Prerequisites
- Linux kernel 6.x (tested on 6.12.113)
- NVIDIA driver 580.x (tested on 580.196.07)
- `sudo` access

### Quick install

```bash
# 1. Copy files to system
sudo cp linux/bin/p104x8.ko /lib/modules/$(uname -r)/kernel/drivers/video/
sudo cp linux/bin/p104-x8-rescan-multi.sh /usr/local/bin/
sudo cp linux/bin/p104-gen2-up.sh /usr/local/bin/

# 2. Install systemd services
sudo cp linux/systemd/*.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable p104-x8-rescan.service
sudo systemctl enable p104-gen2-up.service

# 3. Install udev rules
sudo cp linux/udev/10-p104-no-nvidia.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules

# 4. Install modprobe blacklist
sudo cp linux/modprobe.d/99-p104-no-autoload.conf /etc/modprobe.d/

# 5. Reboot
sudo reboot
```

### Manual usage (without systemd)

```bash
# Load kernel module for a specific card
sudo insmod p104x8.ko p104_bus=130  # 130=82:00.0, 132=84:00.0, 133=85:00.0

# Apply x8 width (SBR)
echo "p2width8_nogate" | sudo tee /sys/class/p104x8/p104x8/action

# Apply Gen2 speed
echo "gen2live" | sudo tee /sys/class/p104x8/p104x8/action
echo "retrain" | sudo tee /sys/class/p104x8/p104x8/action

# Remove/rescan cycle (if handle died)
echo 1 | sudo tee /sys/bus/pci/devices/0000:82:00.0/remove
echo 1 | sudo tee /sys/bus/pci/rescan
sudo rmmod nvidia && sudo modprobe nvidia
```

---

## How it works

### Phase 1: SBR recipe (x8 width)
```bash
for each P104-100 card:
  insmod p104x8.ko p104_bus=<DEC>
  echo "p2width8_nogate" > action  # SBR + x8 width
  echo "gen2live" > action         # Gen2 speed
  echo "retrain" > action          # link retrain
  rmmod p104x8
```

**Result**: card reaches x8 + Gen2, but nvidia handle dies (Xid 79).

### Phase 2: Remove ALL cards
```bash
for each P104-100 card:
  echo "<BDF>" > /sys/bus/pci/drivers/nvidia/unbind
  echo 1 > /sys/bus/pci/devices/<BDF>/remove
```

**Result**: all P104 cards removed from PCI bus, RM crash state cleared.

### Phase 3: Global rescan
```bash
echo 1 > /sys/bus/pci/rescan
sleep 10
```

**Result**: cards return on x8 (lane-map preserved in hardware), but Gen1 speed.

### Phase 4: Reload nvidia driver
```bash
sudo rmmod nvidia_uvm nvidia_drm nvidia_modeset nvidia
for each card: echo "" > driver_override
sudo modprobe nvidia
```

**Result**: RM re-initializes cards on clean x8 state, handle alive.

### Phase 5: Gen2 upgrade (if needed)
```bash
for each card:
  if speed < 5.0 GT/s:
    insmod p104x8.ko p104_bus=<DEC>
    echo "gen2live" > action
    echo "retrain" > action
    rmmod p104x8
```

**Result**: cards reach Gen2 x8, handle alive.

---

## Kernel module: `p104x8.ko`

### Parameters
- `p104_bus=<DEC>` — PCI bus number (decimal): 130=82:00.0, 132=84:00.0, 133=85:00.0

### Actions (write to `/sys/class/p104x8/p104x8/action`)
- `p2width8_nogate` — SBR + x8 width (P2UNLOCK-style)
- `gen2live` — enable Gen2 speed (5.0 GT/s)
- `retrain` — trigger PCIe link retrain
- `restorecfg` — restore PCI config space
- `decl8` — declare x8 capability in LNKCAP (without SBR)

### Example
```bash
sudo insmod p104x8.ko p104_bus=130
echo "p2width8_nogate" | sudo tee /sys/class/p104x8/p104x8/action
sleep 12
echo "gen2live" | sudo tee /sys/class/p104x8/p104x8/action
sleep 8
echo "retrain" | sudo tee /sys/class/p104x8/p104x8/action
```

---

## Systemd services

### `p104-x8-rescan.service` (oneshot)
- **Purpose**: run x8 + Gen2 recipe at boot
- **Script**: `/usr/local/bin/p104-x8-rescan-multi.sh`
- **Timing**: after `systemd-udev-settle.service`, before `multi-user.target`

### `p104-gen2-up.service` (hold-loop)
- **Purpose**: re-upgrade Gen2 every 5 minutes if dropped
- **Script**: `/usr/local/bin/p104-gen2-up.sh`
- **Timing**: after `p104-x8-rescan.service`, runs indefinitely

---

## Udev rules

### `10-p104-no-nvidia.rules`
```udev
ACTION=="add", SUBSYSTEM=="pci", ATTR{vendor}=="0x10de", ATTR{device}=="0x1b87", ATTR{driver_override}="unbound"
```

**Purpose**: prevent nvidia driver from claiming P104 before the x8 recipe runs.  
**Why**: SBR on a card that nvidia already owns always kills the handle.

---

## Modprobe blacklist

### `99-p104-no-autoload.conf`
```conf
blacklist pci:v000010DEd00001B87*
```

**Purpose**: prevent auto-load of nvidia module for P104 modalias.  
**Note**: the module itself is NOT blacklisted — it's still loaded explicitly by the recipe.

---

## Known issues

### Gen2 instability
- **Symptom**: Gen2 speed drops back to Gen1 after ~5 minutes
- **Cause**: Pascal PCIe link training instability (hardware limitation)
- **Workaround**: `p104-gen2-up.service` re-upgrades every 5 minutes

### Xid 79 after SBR
- **Symptom**: `nvidia-smi` shows "GPU has fallen off the bus"
- **Cause**: SBR kills the nvidia handle on a bound card
- **Solution**: remove/rescan cycle "rebirths" the card with x8 preserved

### Global rescan hang (rare)
- **Symptom**: server becomes unresponsive during `echo 1 > /sys/bus/pci/rescan`
- **Cause**: RM crash state not fully cleared
- **Workaround**: wait 2-3 minutes, or hard reboot

---

## Testing environment

- **CPU**: 2× Intel Xeon E5-2620 @ 2.00GHz (12 threads each)
- **RAM**: 60 GB DDR4 ECC
- **GPU**: 3× NVIDIA P104-100 + 1× GTX 1080
- **OS**: Debian 13 (kernel 6.12.113)
- **NVIDIA driver**: 580.196.07
- **CUDA**: 12.4

---

## Credits

- **Original P2UNLOCK**: [kagenouReal/P2UNLOCK](https://github.com/kagenouReal/P2UNLOCK) (Windows)
- **Linux port**: Илья + Hermes Agent (December 2026)
- **RAG documentation**: full experiment history in `P104_PROJECT_RAG.md`

---

## License

MIT License (same as original P2UNLOCK)

---

## References

- [P2UNLOCK original](https://github.com/kagenouReal/P2UNLOCK)
- [NVIDIA P104-100 device ID](https://pci-ids.ucw.cz/read/PC/10DE/1B87)
- [PCIe link training spec](https://pcisig.com/specifications/pcie_base)