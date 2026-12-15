/*
 * controller: PI flow controller on a SCHED_FIFO thread.
 *  - reads /dev/flow, writes /dev/pump (QNX message passing via resource manager)
 *  - applies dose guardrails and occlusion detection (include/guardrails.h)
 *  - sends a heartbeat pulse every tick, and an alarm pulse when occlusion latches
 *  - logs per-tick timing jitter to LATENCY_CSV
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>
#include <time.h>
#include <unistd.h>
#include "guardrails.h"
#include "pump_common.h"

#define CONTROL_PRIORITY 30
#define KP 0.8
#define KI 2.0
#define DT (CONTROL_PERIOD_NS / 1e9)

static void set_fixed_priority(void)
{
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = CONTROL_PRIORITY;
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != 0)
        perror("pthread_setschedparam (run as root?)");
}

static double clampd(double v, double lo, double hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

int main(void)
{
    set_fixed_priority();

    int flow_fd = open(FLOW_DEV, O_RDONLY);
    int pump_fd = open(PUMP_DEV, O_WRONLY);
    if (flow_fd < 0 || pump_fd < 0) {
        perror("open device");
        return 1;
    }

    int wd_coid;
    while ((wd_coid = name_open(WATCHDOG_NAME, 0)) == -1)
        usleep(10000);

    FILE *log = fopen(LATENCY_CSV, "w");
    if (log != NULL)
        fprintf(log, "tick,jitter_us,flow,cmd,target,delivered_ml,alarm\n");

    guard_state_t guard = {0};
    bool alarm_reported = false;
    bool resource_latched = false;
    double integ = 0.0;
    const double target = TARGET_FLOW_ML_H;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);

    for (long tick = 0;; tick++) {
        next.tv_nsec += CONTROL_PERIOD_NS;
        if (next.tv_nsec >= 1000000000L) {
            next.tv_nsec -= 1000000000L;
            next.tv_sec++;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);

        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long long jitter_us =
            ((long long)now.tv_sec - next.tv_sec) * 1000000LL +
            ((long long)now.tv_nsec - next.tv_nsec) / 1000LL;

        char in[64];
        ssize_t n = read(flow_fd, in, sizeof in - 1);
        if (n <= 0)
            continue;            /* no sample: skip heartbeat, watchdog reacts */
        in[n] = '\0';
        double flow = atof(in);

        /* 1. PI control on the requested rate */
        double err = target - flow;
        integ = clampd(integ + KI * err * DT, 0.0, PUMP_MAX_FLOW_ML_H);
        double requested = clampd(KP * err + integ, 0.0, PUMP_MAX_FLOW_ML_H);

        /* 2. Occlusion check on the requested rate vs measured flow */
        bool alarm = guard_check_occlusion(&guard, requested, flow);
        if (alarm && !alarm_reported) {
            alarm_reported = true;
            fprintf(stderr, "[controller] ALARM: occlusion suspected, pump held at 0\n");
            if (MsgSendPulse(wd_coid, -1, PULSE_ALARM, 0) == -1)
                perror("[controller] alarm pulse failed");
        }

        /* 3. Dose guardrails clamp the command actually sent to the pump */
        double cmd = guard_limit_rate(&guard, requested);
        guard_integrate(&guard, flow, DT);

        char out[32];

        /* Once the resource manager reports EPERM, command zero thereafter. */
        if (resource_latched)
            cmd = 0.0;

        int len = snprintf(out, sizeof out, "%.3f", cmd);
        int written = (int)write(pump_fd, out, len);

        if (written != len) {
            if (written < 0 && errno == EPERM) {
                resource_latched = true;
                cmd = 0.0;

                fprintf(stderr,
                        "[controller] Resource manager safety latch active; holding zero flow\n");

                if (write(pump_fd, "0", 1) != 1)
                    continue;
            } else {
                continue;
            }
        }

        if (MsgSendPulse(wd_coid, -1, PULSE_HEARTBEAT, 0) == -1)
            perror("[controller] heartbeat pulse failed");

        if (log != NULL) {
            fprintf(log, "%ld,%lld,%.3f,%.3f,%.3f,%.3f,%d\n",
                    tick, jitter_us, flow, cmd, target,
                    guard.delivered_ml, guard.alarm ? 1 : 0);
            if (tick % 100 == 0)
                fflush(log);
        }
    }
    return 0;
}

