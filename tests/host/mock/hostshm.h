#pragma once
#include <stdint.h>
#define APP_SHARED_HOST_TEST
#define _GNU_SOURCE
#define __DMB() __sync_synchronize()
extern unsigned char g_shm[];
extern unsigned char g_prev[];
#define APP_SHARED_ADDR ((uintptr_t)g_shm)
#define VIS_PREVIEW_ADDR ((uintptr_t)g_prev)
extern unsigned char g_xbuf[];
#define AI_XBUF_ADDR ((uintptr_t)g_xbuf)
