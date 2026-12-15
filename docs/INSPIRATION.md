# Inspiration, References, and Originality

This file records where the ideas in this project come from. It is a sourcing
record for reviewers: which concepts were studied, which standards set the
requirements, and which platform APIs are used.

## Originality statement

Every line in `src/` and `include/` was written for this project from the
requirements in `README.md`. No code was copied from another project, and no
third-party source files are included in this repository.

If code is ever borrowed or adapted from an open-source project, add an entry to
the "Borrowed code" table below before submitting. Include the project name, URL,
license, and the exact files affected, and keep the original copyright notice in
those files.

## Borrowed code

| Project | URL | License | Files affected |
|---------|-----|---------|----------------|
| *(none)* | | | |

## Concepts studied

These are general engineering ideas. They are described in textbooks and
standards, so the project implements its own versions.

- **Proportional-integral (PI) control.** Feedback that combines the current
  error with its accumulated history. The integrator is clamped (anti-windup) so
  it cannot grow while the output is saturated.
  Reference: Åström and Murray, *Feedback Systems* (free online edition at fbswiki.org).
- **Watchdog supervision.** The supervised component must send heartbeats within a
  deadline. A missed deadline moves the actuator to a known safe state, and the
  supervisor recovers the component. This is a common pattern in embedded and
  safety-critical software.
- **Rate and volume limits.** A hard rate ceiling and a session volume stop are the
  basic dose-safety functions of an infusion pump.
- **Occlusion detection.** A blocked line shows up as commanded flow with almost no
  measured flow. The alarm requires the condition to persist for several ticks, so
  sensor noise does not trigger it.
- **Fixed-priority scheduling.** A real-time thread at a higher priority than
  background load keeps its period under CPU contention. This is the reason the
  control loop runs at a higher priority than the CPU hogs in the fault demo.

## Standards used for requirements

- **IEC 60601-2-24**: particular requirements for the basic safety and essential
  performance of infusion pumps and controllers. Used as context for the rate,
  volume, and alarm behavior. This project is a simulator. It does not claim
  compliance with the standard.
- **IEC 62304** (medical device software lifecycle): context for the planned
  requirements, risk, and verification structure. Not formally applied here.

## Platform documentation (QNX SDP 8.0)

These are the APIs the project depends on, grouped by the file that uses them.

| Area | APIs | Used in |
|------|------|---------|
| Resource managers | `dispatch_create`, `resmgr_attach`, `resmgr_msgread`, `iofunc_*` | `src/pump_resmgr.c` |
| Message passing | `name_attach`, `name_open`, `MsgSendPulse`, `MsgReceive`, `MsgError` | `src/controller.c`, `src/watchdog.c` |
| Timers | `TimerTimeout` with `_NTO_TIMEOUT_RECEIVE` | `src/watchdog.c` |
| Scheduling | `pthread_setschedparam` with `SCHED_FIFO` | `src/controller.c` |
| Process control | `spawn`, `waitpid`, `kill` | `src/watchdog.c` |
| Clocks | `clock_nanosleep` with `TIMER_ABSTIME`, `CLOCK_MONOTONIC` | `src/controller.c`, `src/pump_resmgr.c` |

Source: QNX SDP 8.0 documentation at qnx.com/developers/docs/8.0.

## Planned tools (not yet used)

- **Unity** (ThrowTheSwitch, MIT license): host-side unit tests for the guardrail
  and PI logic. Not added to the repository yet.
- **matplotlib** (PSF-style license): plotting in `tools/plot_latency.py`.
