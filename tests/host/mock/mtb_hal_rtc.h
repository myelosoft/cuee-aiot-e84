#pragma once
#include "cy_rtc.h"
typedef struct { int dummy; } mtb_hal_rtc_t;
typedef struct { const void *base; } mtb_hal_rtc_configurator_t;
extern struct tm g_rtc_tm; extern int g_rtc_set;
static inline cy_rslt_t mtb_hal_rtc_setup(mtb_hal_rtc_t*r,const void*c){(void)r;(void)c;return 0;}
static inline cy_rslt_t mtb_hal_rtc_read(mtb_hal_rtc_t*r,struct tm*t){(void)r;*t=g_rtc_tm;return 0;}
static inline cy_rslt_t mtb_hal_rtc_write(mtb_hal_rtc_t*r,const struct tm*t){(void)r;g_rtc_tm=*t;g_rtc_set++;return 0;}
