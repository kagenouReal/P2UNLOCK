#!/bin/bash
# Variant D multi-card: SBR→rebirth→rmmod/modprobe nvidia→gen2
# Works for 1-3 P104-100 cards on any CPU socket.
# PREREQ: udev rule 10-p104-no-nvidia.rules keeps P104 unbound at boot.
set -u
LOG=/home/moesmo/p104-rescan.log
exec >>"$LOG" 2>&1
echo "=== $(date -Is) p104-x8-rescan-multi-vD start ==="
MOD=/home/moesmo/p104-unlock/bin/p104x8.ko

# wait for system to stabilize before SBR (prevent boot hang)
echo "waiting 60s for system stabilization..."
sleep 60

# wait for PCI
for i in $(seq 1 30); do
    N=$(lspci -d 10de:1b87 -D 2>/dev/null | wc -l)
    [ "$N" -ge 1 ] && break
    sleep 1
done

P104_CARDS=$(lspci -d 10de:1b87 -D 2>/dev/null | awk '{print $1}')
NCARDS=$(echo "$P104_CARDS" | wc -l)
echo "found $NCARDS P104 cards: $(echo $P104_CARDS | tr '\n' ' ')"

# ─── Phase 1: SBR recipe on each card (sequential, bound→x8+Xid79) ───
for BDF in $P104_CARDS; do
    BUS_HEX=$(echo "$BDF" | sed 's/0000:\(..\):.*/\1/')
    BUS_DEC=$((16#$BUS_HEX))
    SYS=/sys/bus/pci/devices/$BDF

    echo "--- [$BDF] bus=$BUS_DEC phase1: SBR ---"
    sudo -n rmmod p104x8 2>/dev/null
    sleep 1
    sudo -n insmod "$MOD" p104_bus=$BUS_DEC 2>&1
    sleep 1
    A=/sys/class/p104x8/p104x8/action
    echo "p2width8_nogate" | sudo -n tee $A >/dev/null; sleep 12
    echo "gen2live"        | sudo -n tee $A >/dev/null; sleep 8
    echo "retrain"         | sudo -n tee $A >/dev/null; sleep 8
    echo "restorecfg"      | sudo -n tee $A >/dev/null; sleep 4
    echo "[$BDF] after SBR: $(cat $SYS/current_link_speed 2>/dev/null)/$(cat $SYS/current_link_width 2>/dev/null)"
    sudo -n rmmod p104x8 2>/dev/null
    sleep 1
done

# ─── Phase 2: unbind ALL P104 + remove ALL P104 ───
echo "=== phase 2: unbind + remove all P104 ==="
for BDF in $P104_CARDS; do
    SYS=/sys/bus/pci/devices/$BDF
    if [ -e "$SYS/driver" ]; then
        printf "$BDF\n" | sudo -n tee /sys/bus/pci/drivers/nvidia/unbind >/dev/null 2>&1
        sleep 2
    fi
    echo 1 | sudo -n tee "$SYS/remove" >/dev/null 2>&1
    sleep 2
    echo "[$BDF] removed"
done

# ─── Phase 3: global rescan (all removed → safe) ───
echo "=== phase 3: global rescan ==="
echo 1 | sudo -n tee /sys/bus/pci/rescan >/dev/null 2>&1
sleep 10
for BDF in $P104_CARDS; do
    SYS=/sys/bus/pci/devices/$BDF
    echo "[$BDF] back? $([ -e "$SYS/config" ] && echo YES || echo NO) link=$(cat $SYS/current_link_speed 2>/dev/null)/$(cat $SYS/current_link_width 2>/dev/null)"
done

# ─── Phase 4: clear driver_override + rmmod nvidia + modprobe ───
echo "=== phase 4: rmmod nvidia + modprobe (RM re-init) ==="
sudo -n systemctl stop gdm 2>/dev/null
sleep 3
sudo -n rmmod nvidia_uvm nvidia_drm nvidia_modeset nvidia 2>/dev/null
sleep 2
echo "nvidia unloaded: $(lsmod | grep -c '^nvidia')"
for BDF in $P104_CARDS; do
    echo "" | sudo -n tee /sys/bus/pci/devices/$BDF/driver_override >/dev/null 2>&1
done
sudo -n modprobe nvidia 2>&1
sleep 5
echo "nvidia reloaded: $(lsmod | grep -c '^nvidia')"

# ─── Phase 5: gen2+retrain on each card ───
echo "=== phase 5: gen2+retrain ==="
for BDF in $P104_CARDS; do
    BUS_HEX=$(echo "$BDF" | sed 's/0000:\(..\):.*/\1/')
    BUS_DEC=$((16#$BUS_HEX))
    SYS=/sys/bus/pci/devices/$BDF
    S=$(cat $SYS/current_link_speed 2>/dev/null)
    if [ "${S%%.*}" != "5" ]; then
        echo "[$BDF] gen2+retrain (was $S)"
        sudo -n insmod "$MOD" p104_bus=$BUS_DEC 2>&1
        sleep 2
        A=/sys/class/p104x8/p104x8/action
        # retry insmod if action file not created
        for try in 1 2 3; do
            [ -f "$A" ] && break
            echo "[$BDF] action file missing, retry insmod ($try/3)"
            sudo -n rmmod p104x8 2>/dev/null; sleep 1
            sudo -n insmod "$MOD" p104_bus=$BUS_DEC 2>&1
            sleep 2
        done
        if [ -f "$A" ]; then
            echo "gen2live" | sudo -n tee $A >/dev/null; sleep 8
            echo "retrain"  | sudo -n tee $A >/dev/null; sleep 12
            S2=$(cat $SYS/current_link_speed 2>/dev/null)
            # retry if Gen2 not yet up (card may need more time)
            if [ "${S2%%.*}" != "5" ]; then
                echo "[$BDF] retry gen2 (was $S2)"
                echo "gen2live" | sudo -n tee $A >/dev/null; sleep 8
                echo "retrain"  | sudo -n tee $A >/dev/null; sleep 12
            fi
        else
            echo "[$BDF] FAILED: no action file after 3 insmod tries"
        fi
        echo "[$BDF] after gen2: $(cat $SYS/current_link_speed)/$(cat $SYS/current_link_width)"
        sudo -n rmmod p104x8 2>/dev/null
        sleep 1
    fi
done

# ─── Final ───
echo "=== FINAL CHECK ==="
sleep 3
timeout 25 nvidia-smi --query-gpu=index,name,pcie.link.gen.current,pcie.link.width.current,uuid --format=csv,noheader 2>&1
echo "Xid count: $(journalctl -k -b 0 --no-pager 2>/dev/null|grep -c 'Xid')"

# Restart GDM so screen comes back after script stops it in phase 4
sudo -n systemctl start gdm 2>/dev/null
echo "gdm restarted: $(systemctl is-active gdm)"

echo "=== $(date -Is) done ==="
