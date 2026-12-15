/*
 * watchdog: supervises the controller.
 *  - heartbeat pulses on WATCHDOG_NAME; no heartbeat within the deadline means
 *    the controller is dead or hung: pump -> 0, kill if hung, restart.
 *  - alarm pulses (occlusion): pump -> 0 and log; the controller stays up in
 *    alarm state until an operator restarts the session.
 *  - restarting the controller does not touch pump_resmgr or the rest of the system.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "pump_common.h"

extern char **environ;

static pid_t ctrl_pid = -1;
static unsigned long heartbeats = 0;
static unsigned long missed = 0;
static unsigned long restarts = 0;
static unsigned long alarms = 0;

static void pump_safe_state(void)
{
    int fd = open(PUMP_DEV, O_WRONLY);
    if (fd >= 0) {
        if (write(fd, "0", 1) < 0)
            perror("write safe state");
        close(fd);
    } else {
        perror("open " PUMP_DEV " for safe state");
    }
}
static void pump_latch_alarm(void)
{
    int fd = open(PUMP_DEV, O_WRONLY);
    if (fd >= 0) {
        if (write(fd, "ALARM", 5) != 5)
            perror("write alarm latch");
        close(fd);
    } else {
        perror("open " PUMP_DEV " for alarm latch");
    }
}

static void start_controller(void)
{
    char *argv[] = { (char *)CONTROLLER_PATH, NULL };
    ctrl_pid = spawn(CONTROLLER_PATH, 0, NULL, NULL, argv, environ);
    if (ctrl_pid == -1) {
        perror("spawn controller");
        ctrl_pid = -1;
    } else {
        restarts++;
        fprintf(stderr, "[watchdog] controller started, pid %d (start #%lu)\n",
                (int)ctrl_pid, restarts);
    }
}

/* Remove a dead or hung controller and start a new one. */
static void recover_controller(void)
{
    int status;
    if (ctrl_pid > 0) {
        if (waitpid(ctrl_pid, &status, WNOHANG) != ctrl_pid) {
            kill(ctrl_pid, SIGKILL);       /* alive but missing deadlines: hung */
            waitpid(ctrl_pid, &status, 0);
        }
        ctrl_pid = -1;
    }
    start_controller();
}

int main(void)
{
    name_attach_t *attach = name_attach(NULL, WATCHDOG_NAME, 0);
    if (attach == NULL) {
        perror("name_attach");
        return 1;
    }

    start_controller();

    struct _pulse pulse;
    for (;;) {
        uint64_t deadline = WATCHDOG_DEADLINE_NS;
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &deadline, NULL);

        int rcvid = MsgReceive(attach->chid, &pulse, sizeof pulse, NULL);

        if (rcvid == 0) {
            if (pulse.code == PULSE_HEARTBEAT) {
                heartbeats++;
                if (heartbeats % 100 == 0)
                    fprintf(stderr, "[watchdog] received %lu heartbeats\n", heartbeats);
            } else if (pulse.code == PULSE_ALARM) {
                alarms++;
                fprintf(stderr, "[watchdog] ALARM #%lu: pump held at 0 by controller\n",
                        alarms);
                pump_latch_alarm();
            }
            continue;
        }

        if (rcvid == -1 && errno == ETIMEDOUT) {
            missed++;
            fprintf(stderr, "[watchdog] DEADLINE MISSED (#%lu): safe state, restarting\n",
                    missed);
            pump_safe_state();
            recover_controller();
            continue;
        }

        if (rcvid > 0)
            MsgError(rcvid, ENOSYS);
    }
    return 0;
}



