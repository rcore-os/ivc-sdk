#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define K_MSEC(ms) (ms)

static inline int64_t k_uptime_get(void) { return 0; }
static inline uint64_t k_cycle_get_64(void) { return 0; }
static inline uint64_t k_cyc_to_us_floor64(uint64_t cycles) { return cycles; }

static inline void k_sleep(int timeout) { (void)timeout; }

#define printk printf
#define snprintk snprintf
