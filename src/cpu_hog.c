/*
 * cpu_hog: busy loop at a priority below the controller (30).
 * Used by the fault injection script to overload the CPU.
 */
#include <pthread.h>
#include <sched.h>
#include <string.h>

int main(void) {
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = 10;
    pthread_setschedparam(pthread_self(), SCHED_RR, &sp);

    volatile unsigned long spin = 0;
    for (;;) {
        spin++;
    }
    return 0;
}
