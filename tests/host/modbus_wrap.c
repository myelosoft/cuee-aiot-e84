/* Exposes the Modbus task's internals to the PC tests. */
#include "../../proj_cm33_ns/services/modbus.c"
void test_mb_step(void) { mb_step(); }
bool test_mb_pending(void) { return s_req_pending; }
