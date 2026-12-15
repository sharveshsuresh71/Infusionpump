/*
 * pump_resmgr: one resource manager process exposing two device paths.
 *   /dev/flow  read-only simulated flow sensor (pump output + drift + noise)
 *   /dev/pump  writable pump command (ml/h); first-order motor response
 */
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#include <sys/resmgr.h>
#include <sys/stat.h>
#include <time.h>
#include "pump_common.h"

static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER;
static double pump_flow = 0.0;   /* actual pump output, ml/h */
static double pump_cmd  = 0.0;   /* commanded flow, ml/h */
static const double pump_tau = 0.3;  /* first-order time constant, s */

static iofunc_attr_t flow_attr;
static iofunc_attr_t pump_attr;

/* Plant: pump output follows the command with a first-order lag. */
static void *plant_thread(void *arg) {
    (void)arg;
    const double dt = CONTROL_PERIOD_NS / 1e9;
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    for (;;) {
        next.tv_nsec += CONTROL_PERIOD_NS;
        if (next.tv_nsec >= 1000000000L) {
            next.tv_nsec -= 1000000000L;
            next.tv_sec++;
        }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);

        pthread_mutex_lock(&state_lock);
        pump_flow += dt / pump_tau * (pump_cmd - pump_flow);
        pthread_mutex_unlock(&state_lock);
    }
    return NULL;
}

/* Flow sensor: pump output plus a slow sinusoidal drift and noise. */
static double sensor_sample(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    double t = ts.tv_sec + ts.tv_nsec / 1e9;
    double drift = 5.0 * sin(2.0 * M_PI * 0.2 * t);
    double noise = ((double)rand() / RAND_MAX - 0.5) * 2.0;

    pthread_mutex_lock(&state_lock);
    double v = pump_flow + drift + noise;
    pthread_mutex_unlock(&state_lock);
    return v;
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, void *ocb_arg) {
    iofunc_ocb_t *ocb = (iofunc_ocb_t *)ocb_arg;
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK) {
        return status;
    }

    char buf[64];
    int n;
    if (ocb->attr == &flow_attr) {
        n = snprintf(buf, sizeof buf, "%.3f\n", sensor_sample());
    } else {
        pthread_mutex_lock(&state_lock);
        n = snprintf(buf, sizeof buf, "%.3f\n", pump_flow);
        pthread_mutex_unlock(&state_lock);
    }
    if ((size_t)n > msg->i.nbytes) {
        n = (int)msg->i.nbytes;
    }

    _IO_SET_READ_NBYTES(ctp, n);
    SETIOV(ctp->iov, buf, n);
    return _RESMGR_NPARTS(1);
}

static int io_write(resmgr_context_t *ctp, io_write_t *msg, void *ocb_arg) {
    iofunc_ocb_t *ocb = (iofunc_ocb_t *)ocb_arg;
    int status = iofunc_write_verify(ctp, msg, ocb, NULL);
    if (status != EOK) {
        return status;
    }
    if (ocb->attr != &pump_attr) {
        return ENOTSUP;
    }

    char buf[64] = {0};
    size_t n = msg->i.nbytes < sizeof buf - 1 ? msg->i.nbytes : sizeof buf - 1;
    if (resmgr_msgread(ctp, buf, n, sizeof(msg->i)) < 0) {
        return errno;
    }

    double cmd = atof(buf);
    if (cmd < 0.0) cmd = 0.0;
    if (cmd > PUMP_MAX_FLOW_ML_H) cmd = PUMP_MAX_FLOW_ML_H;

    pthread_mutex_lock(&state_lock);
    pump_cmd = cmd;
    pthread_mutex_unlock(&state_lock);

    _IO_SET_WRITE_NBYTES(ctp, msg->i.nbytes);
    return _RESMGR_NPARTS(0);
}

int main(void) {
    dispatch_t *dpp = dispatch_create();
    if (dpp == NULL) {
        perror("dispatch_create");
        return 1;
    }

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    iofunc_attr_init(&flow_attr, S_IFCHR | 0444, NULL, NULL);
    iofunc_attr_init(&pump_attr, S_IFCHR | 0666, NULL, NULL);

    resmgr_connect_funcs_t cfuncs;
    resmgr_io_funcs_t ifuncs;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cfuncs, _RESMGR_IO_NFUNCS, &ifuncs);
    ifuncs.read = io_read;
    ifuncs.write = io_write;

    if (resmgr_attach(dpp, &rattr, FLOW_DEV, _FTYPE_ANY, 0,
                      &cfuncs, &ifuncs, &flow_attr) == -1) {
        perror("attach " FLOW_DEV);
        return 1;
    }
    if (resmgr_attach(dpp, &rattr, PUMP_DEV, _FTYPE_ANY, 0,
                      &cfuncs, &ifuncs, &pump_attr) == -1) {
        perror("attach " PUMP_DEV);
        return 1;
    }

    pthread_t plant;
    pthread_create(&plant, NULL, plant_thread, NULL);

    resmgr_context_t *ctp = resmgr_context_alloc(dpp);
    if (ctp == NULL) {
        perror("resmgr_context_alloc");
        return 1;
    }
    fprintf(stderr, "[pump_resmgr] serving %s and %s\n", FLOW_DEV, PUMP_DEV);
    for (;;) {
        ctp = resmgr_block(ctp);
        resmgr_handler(ctp);
    }
    return 0;
}

