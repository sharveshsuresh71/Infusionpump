#!/bin/sh
# Fault injection for the infusion pump demo. Run on the QNX target shell.
#  Phase 1: kill the controller. The watchdog should drive the pump to 0 and restart it.
#  Phase 2: overload the CPU. The controller should keep its period (fixed priority 30).

find_pid() {
    pidin | grep "$1" | grep -v grep | head -1 | awk '{print $1}'
}

echo "[inject] phase 1: killing controller"
PID=$(find_pid controller)
if [ -z "$PID" ]; then
    echo "[inject] controller not running"
    exit 1
fi
kill -9 "$PID"
sleep 3

echo "[inject] phase 2: starting two CPU hogs"
/proc/boot/cpu_hog &
/proc/boot/cpu_hog &
sleep 10

echo "[inject] stopping CPU hogs"
for HOG in $(pidin | grep cpu_hog | grep -v grep | awk '{print $1}'); do
    kill -9 "$HOG"
done

echo "[inject] done. Latency log: /tmp/latency.csv"
