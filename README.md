# Safety-Monitored Infusion Pump Simulator on QNX 8.0

A simulated medical infusion pump controller that runs on QNX 8.0 in QEMU. No hardware needed.

Category: Robotics & Medical

## What it demonstrates

- **Resource manager (`pump_resmgr`)**: one process that exposes two device paths, `/dev/flow` (simulated flow sensor, read-only) and `/dev/pump` (simulated pump motor, writable). Built on `dispatch_create`, `resmgr_attach`, and `iofunc`. QNX evidence: `src/pump_resmgr.c` (`resmgr_attach`, `resmgr_msgread`, `iofunc_read_verify`).
- **Control loop (`controller`)**: a PI controller on a `SCHED_FIFO` thread (priority 30) with a 10 ms period, using absolute `clock_nanosleep`. It reads `/dev/flow` and writes `/dev/pump` through QNX message passing. Evidence: `src/controller.c` (`set_fixed_priority`, `name_open`, `MsgSendPulse`).
- **Safety watchdog (`watchdog`)**: a separate process that receives heartbeat pulses on the named channel `infusion_watchdog`. If no heartbeat arrives within 50 ms, it writes 0 to `/dev/pump` (safe state), kills any hung controller, and restarts it. Evidence: `src/watchdog.c` (`name_attach`, `MsgReceive` with `TimerTimeout`, `spawn`).
- **Fault injection**: `scripts/inject_faults.sh` kills the controller, then starts CPU hogs at a lower priority.
- **Latency logging**: the controller writes per-tick jitter to `/tmp/latency.csv`. `tools/plot_latency.py` produces the chart.

## Versions and toolchain

- QNX Neutrino RTOS 8.0 (QNX SDP 8.0, obtained via QNX Everywhere)
- Target: QEMU x86_64 virtual machine (a Raspberry Pi 5 also works, with `-Vgcc_ntoaarch64le`)
- Toolchain: `qcc` from SDP 8.0, `-Vgcc_ntox86_64`

## Build

From a shell with the SDP environment sourced (`source ~/qnx800/qnxsdp-env.sh`):

```sh
make            # builds build/pump_resmgr, build/controller, build/watchdog, build/cpu_hog
```

## Run in QEMU

1. Add the four binaries and the fault script to your QNX image buildfile, following the layout in the SDP 8.0 Quick Start Guide. Place them in `/proc/boot` (or `/bin`) and start `pump_resmgr` and `watchdog` at boot. Start `controller` from `watchdog`, not from the buildfile, so it can be restarted.
2. Boot the image in QEMU, following the Quick Start Guide.
3. Check the devices:
   ```sh
   cat /dev/flow
   echo 100 > /dev/pump
   ```
4. Run the demo:
   ```sh
   sh /scripts/inject_faults.sh
   ```
5. Copy the latency log out of the target, then plot it on the host:
   ```sh
   python3 tools/plot_latency.py latency.csv
   ```

## Expected behavior

- Flow settles near the target (100 ml/h) despite the sensor's slow drift and noise.
- When the controller is killed, the watchdog drives the pump to 0 within about 50 ms and restarts the controller. The pump does not run unsupervised.
- When the CPU is overloaded, the controller keeps its 10 ms period, because it runs at a higher fixed priority than the hogs.

## Scope limits

This is a simulator. The sensor is simulated with a slow sine disturbance plus noise, and the pump motor is a first-order model. It is not a certified medical device and must not be used as one.

## Codelab

`docs/codelab-first-resource-manager.md` explains how `pump_resmgr.c` is built step by step. It is written so a reader can follow the resource manager pattern on its own.

## License

MIT. See `LICENSE`.

## Safety features

- **Rate ceiling.** Requests above 250 ml/h are clamped to 250 ml/h (`include/guardrails.h`).
- **Session volume stop.** Once 50 ml has been delivered, the pump is held at zero.
  The volume is integrated from measured flow every tick.
- **Occlusion alarm.** If the controller requests at least 20 ml/h while the sensor
  reads 2 ml/h or less for 30 consecutive ticks (300 ms), the alarm latches. The
  controller sends an alarm pulse, and the watchdog holds the pump at zero. The alarm
  stays latched until the session is restarted.

Thresholds are compile-time constants in `include/guardrails.h`. Sources and
rationale are in `docs/INSPIRATION.md`.
