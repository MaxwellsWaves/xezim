#include <string.h>
#include "vpi_user.h"

static int round_no = 0;

static PLI_INT32 rw(p_cb_data cb) {
    (void)cb;
    s_vpi_value val;
    val.format = vpiIntVal;
    val.value.integer = ++round_no;
    vpi_put_value(vpi_handle_by_name((PLI_BYTE8 *)"top.a", NULL), &val, NULL, vpiNoDelay);
    return 0;
}

static PLI_INT32 arm(p_cb_data unused) {
    (void)unused;
    s_cb_data cb;
    s_vpi_time t = {vpiSimTime, 0, 0, 0.0};
    if (round_no == 3) return 0;
    memset(&cb, 0, sizeof cb);
    cb.reason = cbReadWriteSynch;
    cb.cb_rtn = rw;
    cb.time = &t;
    vpi_register_cb(&cb);
    return 0;
}

static PLI_INT32 start(p_cb_data unused) {
    s_cb_data cb;
    s_vpi_time t = {vpiSuppressTime, 0, 0, 0.0};
    s_vpi_value v;
    v.format = vpiSuppressVal;
    memset(&cb, 0, sizeof cb);
    cb.reason = cbValueChange;
    cb.cb_rtn = arm;
    cb.time = &t;
    cb.value = &v;
    cb.obj = vpi_handle_by_name((PLI_BYTE8 *)"top.b", NULL);
    vpi_register_cb(&cb);
    return arm(unused);
}

static void boot(void) {
    s_cb_data cb;
    memset(&cb, 0, sizeof cb);
    cb.reason = cbStartOfSimulation;
    cb.cb_rtn = start;
    vpi_register_cb(&cb);
}

void (*vlog_startup_routines[])(void) = {boot, 0};
