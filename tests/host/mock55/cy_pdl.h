#pragma once
#include <stdint.h>
typedef struct { volatile uint32_t CYCCNT; } dwt_mock_t;
extern dwt_mock_t g_dwt;
#define DWT (&g_dwt)
extern uint32_t SystemCoreClock;
