#!/bin/bash
# P104-100 Gen2 upgrade: wait for all cards to be x8/Gen1, then upgrade to Gen2
LOG=/home/moesmo/p104-gen2-up.log
MOD=/home/moesmo/p104-unlock/bin/p104x8.ko

exec >>"$LOG" 2>&1
echo "=== $(date -Is) p104-gen2-up start ==="

# Wait for all 3 P104 cards to appear and be at x8
MAX_WAIT=300  # 5 minutes max wait
WAITED=0

while [ $WAITED -lt $MAX_WAIT ]; do
    CARDS=$(lspci -d 10de:1b87 -D 2>/dev/null | awk '{print $1}')
    NCARDS=$(echo "$CARDS" | wc -l)
    
    if [ "$NCARDS" -ne 3 ]; then
        echo "[$(date -Is)] waiting for 3 P104 cards (found $NCARDS)..."
        sleep 5
        WAITED=$((WAITED + 5))
        continue
    fi
    
    # Check if all cards are at x8 width
    ALL_X8=true
    for BDF in $CARDS; do
        WIDTH=$(cat /sys/bus/pci/devices/$BDF/current_link_width 2>/dev/null)
        if [ "$WIDTH" != "8" ]; then
            ALL_X8=false
            break
        fi
    done
    
    if [ "$ALL_X8" = true ]; then
        echo "[$(date -Is)] all 3 cards at x8, proceeding to Gen2 upgrade"
        break
    else
        echo "[$(date -Is)] waiting for all cards to reach x8..."
        sleep 5
        WAITED=$((WAITED + 5))
    fi
done

if [ $WAITED -ge $MAX_WAIT ]; then
    echo "[$(date -Is)] TIMEOUT: not all cards reached x8 after ${MAX_WAIT}s"
    exit 1
fi

# Now upgrade each card to Gen2
for BDF in $CARDS; do
    BUS_HEX=$(echo "$BDF" | sed 's/0000:\(..\):.*/\1/')
    BUS_DEC=$((16#$BUS_HEX))
    SYS=/sys/bus/pci/devices/$BDF
    
    SPEED=$(cat "$SYS/current_link_speed" 2>/dev/null)
    WIDTH=$(cat "$SYS/current_link_width" 2>/dev/null)
    
    echo "[$(date -Is)] [$BDF] current: $SPEED/$WIDTH, upgrading to Gen2..."
    
    # Load module and do gen2+retrain
    sudo -n rmmod p104x8 2>/dev/null
    sleep 1
    sudo -n insmod "$MOD" p104_bus=$BUS_DEC 2>&1
    sleep 2
    
    A=/sys/class/p104x8/p104x8/action
    if [ ! -f "$A" ]; then
        echo "[$(date -Is)] [$BDF] ERROR: action file not created"
        continue
    fi
    
    # Try gen2+retrain with retry
    for try in 1 2 3; do
        echo "gen2live" | sudo -n tee $A >/dev/null 2>&1
        sleep 8
        echo "retrain" | sudo -n tee $A >/dev/null 2>&1
        sleep 12
        
        NEW_SPEED=$(cat "$SYS/current_link_speed" 2>/dev/null)
        NEW_WIDTH=$(cat "$SYS/current_link_width" 2>/dev/null)
        
        echo "[$(date -Is)] [$BDF] after attempt $try: $NEW_SPEED/$NEW_WIDTH"
        
        if [ "${NEW_SPEED%%.*}" = "5" ] && [ "$NEW_WIDTH" = "8" ]; then
            echo "[$(date -Is)] [$BDF] SUCCESS: Gen2 x8 achieved"
            break
        fi
        
        if [ $try -lt 3 ]; then
            echo "[$(date -Is)] [$BDF] retrying..."
            sleep 2
        fi
    done
    
    sudo -n rmmod p104x8 2>/dev/null
    sleep 1
done

echo "=== $(date -Is) p104-gen2-up done ==="

# ─── HOLD LOOP: keep checking and re-upgrading to Gen2 ───
while true; do
    sleep 300  # check every 5 minutes
    
    echo "[$(date -Is)] hold-loop check..."
    
    CARDS=$(lspci -d 10de:1b87 -D 2>/dev/null | awk '{print $1}')
    NCARDS=$(echo "$CARDS" | wc -l)
    
    if [ "$NCARDS" -ne 3 ]; then
        echo "[$(date -Is)] hold-loop: only $NCARDS cards visible, skipping"
        continue
    fi
    
    NEED_UPGRADE=false
    for BDF in $CARDS; do
        SYS=/sys/bus/pci/devices/$BDF
        SPEED=$(cat "$SYS/current_link_speed" 2>/dev/null)
        
        if [ "${SPEED%%.*}" != "5" ]; then
            NEED_UPGRADE=true
            echo "[$(date -Is)] hold-loop: [$BDF] dropped to $SPEED, will upgrade"
            break
        fi
    done
    
    if [ "$NEED_UPGRADE" = false ]; then
        echo "[$(date -Is)] hold-loop: all cards at Gen2 x8, OK"
        continue
    fi
    
    # Upgrade each card that needs it
    for BDF in $CARDS; do
        BUS_HEX=$(echo "$BDF" | sed 's/0000:\(..\):.*/\1/')
        BUS_DEC=$((16#$BUS_HEX))
        SYS=/sys/bus/pci/devices/$BDF
        
        SPEED=$(cat "$SYS/current_link_speed" 2>/dev/null)
        WIDTH=$(cat "$SYS/current_link_width" 2>/dev/null)
        
        if [ "${SPEED%%.*}" = "5" ] && [ "$WIDTH" = "8" ]; then
            continue  # already at Gen2 x8
        fi
        
        echo "[$(date -Is)] hold-loop: [$BDF] current: $SPEED/$WIDTH, upgrading..."
        
        sudo -n rmmod p104x8 2>/dev/null
        sleep 1
        sudo -n insmod "$MOD" p104_bus=$BUS_DEC 2>&1
        sleep 2
        
        A=/sys/class/p104x8/p104x8/action
        if [ ! -f "$A" ]; then
            echo "[$(date -Is)] hold-loop: [$BDF] ERROR: action file not created"
            continue
        fi
        
        for try in 1 2 3; do
            echo "gen2live" | sudo -n tee $A >/dev/null 2>&1
            sleep 8
            echo "retrain" | sudo -n tee $A >/dev/null 2>&1
            sleep 12
            
            NEW_SPEED=$(cat "$SYS/current_link_speed" 2>/dev/null)
            NEW_WIDTH=$(cat "$SYS/current_link_width" 2>/dev/null)
            
            echo "[$(date -Is)] hold-loop: [$BDF] after attempt $try: $NEW_SPEED/$NEW_WIDTH"
            
            if [ "${NEW_SPEED%%.*}" = "5" ] && [ "$NEW_WIDTH" = "8" ]; then
                echo "[$(date -Is)] hold-loop: [$BDF] SUCCESS: Gen2 x8 achieved"
                break
            fi
            
            if [ $try -lt 3 ]; then
                sleep 2
            fi
        done
        
        sudo -n rmmod p104x8 2>/dev/null
        sleep 1
    done
    
    echo "[$(date -Is)] hold-loop: upgrade cycle complete"
done