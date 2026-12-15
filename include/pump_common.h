#ifndef PUMP_COMMON_H
#define PUMP_COMMON_H

#define FLOW_DEV          "/dev/flow"
#define PUMP_DEV          "/dev/pump"
#define WATCHDOG_NAME     "infusion_watchdog"
#define CONTROLLER_PATH   "/proc/boot/controller"
#define LATENCY_CSV       "/tmp/latency.csv"

#define CONTROL_PERIOD_NS    10000000L   /* 10 ms control period */
#define WATCHDOG_DEADLINE_NS 50000000L   /* 50 ms heartbeat deadline */

#define TARGET_FLOW_ML_H   100.0
#define PUMP_MAX_FLOW_ML_H 250.0

/* Pulse codes sent to the watchdog */
#define PULSE_HEARTBEAT    1
#define PULSE_ALARM        2   /* controller latched a safety alarm */

#endif
