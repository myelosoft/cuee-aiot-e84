/*******************************************************************************
 * storage.c — LittleFS on the QSPI flash (CM33_NS)
 *
 * AIoT PSoC Edge E84 by NKR ESID CUEE
 * Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
 * SPDX-License-Identifier: Apache-2.0
 *
 * SMIF bring-up, geometry and the CM33 half of the XIP guard follow the
 * TESAIoT SDK storage layer (bento_storage.c, Apache-2.0), which proved this
 * path on the same board and BSP. Differences: upstream littlefs v2.11.2
 * (same on-disk format as their lfs2 copy), a volume with no valid superblock
 * is formatted at boot instead of being left unusable, and usage / listing
 * helpers for the web page.
 *
 * The CM33 side of an erase/program is safe on its own: the PDL disables
 * interrupts on this core and the SMIF + serial-memory code is linked to SRAM
 * (pse84_ns_cm33.ld). CM55 is protected by the guard handshake.
 ******************************************************************************/
#include "storage.h"

#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#include "cycfg_peripherals.h"      /* CYBSP_SMIF_CORE_0_XSPI_FLASH_hal_config */
#include "cycfg_qspi_memslot.h"     /* smif0BlockConfig */
#include "lfs.h"
#include "mtb_serial_memory.h"
#include "xip_guard.h"

#define FS_BASE          (0x00C00000UL)
#define FS_END           (0x04000000UL)
#define FS_BLOCK         (0x40000UL)
#define FS_BLOCKS        ((FS_END - FS_BASE) / FS_BLOCK)
#define FS_RW            (0x200UL)
#define FS_CACHE         (2048UL)
#define FS_LOOKAHEAD     (32UL)
#define FS_CYCLES        (100)

static mtb_serial_memory_t       s_mem;
static cy_stc_smif_mem_context_t s_mem_ctx;
static cy_stc_smif_mem_info_t    s_mem_info;
static lfs_t                     s_lfs;
static struct lfs_config         s_cfg;
static bool                      s_mounted;
static SemaphoreHandle_t         s_mutex;
static char                      s_status[64] = "not started";
static uint32_t                  s_writes, s_errors;

static uint8_t s_rbuf[FS_CACHE];
static uint8_t s_pbuf[FS_CACHE];
static uint8_t s_lbuf[FS_LOOKAHEAD] __attribute__((aligned(8)));
static uint8_t s_fbuf[FS_CACHE];         /* one open file at a time (mutex) */

/*============================================================================*
 * XIP guard, CM33 half
 *============================================================================*/
static volatile bool s_armed;
static bool          s_magic_timeout;
static uint32_t      s_token;

static bool sched_running(void)
{
    return taskSCHEDULER_RUNNING == xTaskGetSchedulerState();
}

static bool wait_for(bool (*cond)(void), uint32_t ms)
{
    if (cond()) {
        return true;
    }
    for (uint32_t t = 0U; t < ms; t++) {
        if (sched_running()) {
            vTaskDelay(1);
        } else {
            Cy_SysLib_Delay(1U);
        }
        if (cond()) {
            return true;
        }
    }
    return false;
}

static bool guard_published(void) { return XIP_GUARD_MAGIC == xip_guard_block()->magic; }
static bool guard_parked(void)    { return xip_guard_block()->parked == s_token; }

static bool guard_acquire(void)
{
    if (!s_armed) {
        return true;                      /* CM55 not started yet */
    }
    xip_guard_block_t *g = xip_guard_block();
    if (!guard_published()) {
        if (s_magic_timeout || !wait_for(guard_published, XIP_GUARD_MAGIC_WAIT_MS)) {
            if (!s_magic_timeout) {
                printf("[FS] CM55 never answered the XIP guard: flash writes refused\r\n");
            }
            s_magic_timeout = true;
            return false;
        }
    }
    if (0U == ++s_token) {
        s_token = 1U;
    }
    g->request = s_token;
    __DMB();
    if (wait_for(guard_parked, XIP_GUARD_ACK_MS)) {
        return true;
    }
    g->request = 0U;                      /* give up cleanly: the write fails */
    __DMB();
    return false;
}

static void guard_release(void)
{
    if (s_armed) {
        xip_guard_block()->request = 0U;
        __DMB();
    }
}

void storage_guard_arm(void)
{
    xip_guard_block_t *g = xip_guard_block();
    g->magic = 0U;                        /* stale from a warm reset? */
    g->request = 0U;
    g->parked = 0U;
    __DMB();
    s_magic_timeout = false;
    s_armed = true;
}

/*============================================================================*
 * block device
 *============================================================================*/
static int bd_read(const struct lfs_config *c, lfs_block_t b, lfs_off_t off, void *buf, lfs_size_t n)
{
    (void)c;
    cy_rslt_t r = mtb_serial_memory_read(&s_mem, FS_BASE + (b * FS_BLOCK) + off, n, buf);
    return (CY_RSLT_SUCCESS == r) ? LFS_ERR_OK : LFS_ERR_IO;
}

static int bd_prog(const struct lfs_config *c, lfs_block_t b, lfs_off_t off, const void *buf,
                   lfs_size_t n)
{
    (void)c;
    if (!guard_acquire()) {
        return LFS_ERR_IO;
    }
    cy_rslt_t r = mtb_serial_memory_write(&s_mem, FS_BASE + (b * FS_BLOCK) + off, n,
                                          (const uint8_t *)buf);
    guard_release();
    return (CY_RSLT_SUCCESS == r) ? LFS_ERR_OK : LFS_ERR_IO;
}

static int bd_erase(const struct lfs_config *c, lfs_block_t b)
{
    (void)c;
    if (!guard_acquire()) {
        return LFS_ERR_IO;
    }
    cy_rslt_t r = mtb_serial_memory_erase(&s_mem, FS_BASE + (b * FS_BLOCK), FS_BLOCK);
    guard_release();
    return (CY_RSLT_SUCCESS == r) ? LFS_ERR_OK : LFS_ERR_IO;
}

static int bd_sync(const struct lfs_config *c)
{
    (void)c;
    return LFS_ERR_OK;
}

static void lock(void)
{
    if ((NULL != s_mutex) && sched_running()) {
        (void)xSemaphoreTake(s_mutex, portMAX_DELAY);
    }
}

static void unlock(void)
{
    if ((NULL != s_mutex) && sched_running()) {
        (void)xSemaphoreGive(s_mutex);
    }
}

/*============================================================================*
 * public
 *============================================================================*/
bool storage_init(void)
{
    if (s_mounted) {
        return true;
    }
    s_mutex = xSemaphoreCreateMutex();
    cy_rslt_t r = mtb_serial_memory_setup(&s_mem, MTB_SERIAL_MEMORY_CHIP_SELECT_1,
                                          CYBSP_SMIF_CORE_0_XSPI_FLASH_hal_config.base,
                                          CYBSP_SMIF_CORE_0_XSPI_FLASH_hal_config.clock,
                                          &s_mem_ctx, &s_mem_info, &smif0BlockConfig);
    if (CY_RSLT_SUCCESS != r) {
        (void)snprintf(s_status, sizeof(s_status), "unavailable: SMIF setup 0x%08lx", (unsigned long)r);
        printf("[FS] %s\r\n", s_status);
        return false;
    }
    memset(&s_cfg, 0, sizeof(s_cfg));
    s_cfg.read = bd_read;
    s_cfg.prog = bd_prog;
    s_cfg.erase = bd_erase;
    s_cfg.sync = bd_sync;
    s_cfg.read_size = FS_RW;
    s_cfg.prog_size = FS_RW;
    s_cfg.block_size = FS_BLOCK;
    s_cfg.block_count = FS_BLOCKS;
    s_cfg.block_cycles = FS_CYCLES;
    s_cfg.cache_size = FS_CACHE;
    s_cfg.lookahead_size = FS_LOOKAHEAD;
    s_cfg.read_buffer = s_rbuf;
    s_cfg.prog_buffer = s_pbuf;
    s_cfg.lookahead_buffer = s_lbuf;

    int err = LFS_ERR_IO;
    for (uint32_t i = 0U; (i < 3U) && (LFS_ERR_OK != err); i++) {
        err = lfs_mount(&s_lfs, &s_cfg);
    }
    if (LFS_ERR_OK == err) {
        (void)snprintf(s_status, sizeof(s_status), "mounted");
    } else if (LFS_ERR_CORRUPT == err) {
        /* No LittleFS superblock (new board, or the window held something
         * else). CM55 is not running yet, so formatting needs no guard.
         * Read errors (LFS_ERR_IO) are never "fixed" by formatting. */
        printf("[FS] no valid volume: formatting 52 MB (first boot)...\r\n");
        err = lfs_format(&s_lfs, &s_cfg);
        if (LFS_ERR_OK == err) {
            err = lfs_mount(&s_lfs, &s_cfg);
        }
        if (LFS_ERR_OK == err) {
            (void)snprintf(s_status, sizeof(s_status), "mounted (formatted at this boot)");
        } else {
            (void)snprintf(s_status, sizeof(s_status), "unavailable: format failed (%d)", err);
        }
    } else {
        (void)snprintf(s_status, sizeof(s_status), "unavailable: mount error %d (not formatted)", err);
    }
    s_mounted = (LFS_ERR_OK == err);
    if (s_mounted) {
        (void)lfs_mkdir(&s_lfs, "/cuee");  /* LFS_ERR_EXIST is fine */
    }
    printf("[FS] %s\r\n", s_status);
    return s_mounted;
}

bool storage_ready(void)
{
    return s_mounted;
}

const char *storage_status(void)
{
    return s_status;
}

int storage_read(const char *path, void *buf, size_t cap)
{
    if (!s_mounted || (NULL == path) || (NULL == buf)) {
        return -1;
    }
    lock();
    lfs_file_t f;
    struct lfs_file_config fc = { .buffer = s_fbuf };
    int n = -1;
    if (LFS_ERR_OK == lfs_file_opencfg(&s_lfs, &f, path, LFS_O_RDONLY, &fc)) {
        lfs_ssize_t r = lfs_file_read(&s_lfs, &f, buf, cap);
        (void)lfs_file_close(&s_lfs, &f);
        n = (r < 0) ? -1 : (int)r;
    }
    unlock();
    return n;
}

bool storage_write(const char *path, const void *buf, size_t len)
{
    if (!s_mounted || (NULL == path) || ((NULL == buf) && (len > 0U))) {
        return false;
    }
    char tmp[72];
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) {
        return false;
    }
    lock();
    bool ok = false;
    lfs_file_t f;
    struct lfs_file_config fc = { .buffer = s_fbuf };
    if (LFS_ERR_OK == lfs_file_opencfg(&s_lfs, &f, tmp, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC, &fc)) {
        lfs_ssize_t n = lfs_file_write(&s_lfs, &f, buf, len);
        int cerr = lfs_file_close(&s_lfs, &f);
        /* rename replaces the old file atomically: a power cut leaves the
         * old or the new contents, never half of each */
        ok = (n == (lfs_ssize_t)len) && (LFS_ERR_OK == cerr) &&
             (LFS_ERR_OK == lfs_rename(&s_lfs, tmp, path));
    }
    if (!ok) {
        (void)lfs_remove(&s_lfs, tmp);
        s_errors++;
    } else {
        s_writes++;
    }
    unlock();
    return ok;
}

bool storage_remove(const char *path)
{
    if (!s_mounted) {
        return false;
    }
    lock();
    int err = lfs_remove(&s_lfs, path);
    unlock();
    return (LFS_ERR_OK == err) || (LFS_ERR_NOENT == err);
}

bool storage_mkdir(const char *path)
{
    if (!s_mounted) {
        return false;
    }
    lock();
    int err = lfs_mkdir(&s_lfs, path);
    unlock();
    return (LFS_ERR_OK == err) || (LFS_ERR_EXIST == err);
}

bool storage_info(storage_info_t *out)
{
    memset(out, 0, sizeof(*out));
    out->writes = s_writes;
    out->errors = s_errors;
    out->guard_parks = xip_guard_block()->parks;
    out->total_kb = (uint32_t)((FS_BLOCKS * FS_BLOCK) / 1024U);
    if (!s_mounted) {
        return false;
    }
    lock();
    lfs_ssize_t used = lfs_fs_size(&s_lfs);
    unlock();
    if (used >= 0) {
        out->used_kb = (uint32_t)(((uint64_t)used * FS_BLOCK) / 1024U);
    }
    return used >= 0;
}

int storage_list(const char *dir, storage_list_fn fn, void *ctx)
{
    if (!s_mounted) {
        return -1;
    }
    lock();
    lfs_dir_t d;
    struct lfs_info info;
    int count = 0;
    if (LFS_ERR_OK == lfs_dir_open(&s_lfs, &d, dir)) {
        while (lfs_dir_read(&s_lfs, &d, &info) > 0) {
            if (LFS_TYPE_REG == info.type) {
                fn(info.name, (uint32_t)info.size, ctx);
                count++;
            }
        }
        (void)lfs_dir_close(&s_lfs, &d);
    }
    unlock();
    return count;
}

bool storage_format(void)
{
    lock();
    if (s_mounted) {
        (void)lfs_unmount(&s_lfs);
        s_mounted = false;
    }
    int err = lfs_format(&s_lfs, &s_cfg);
    if (LFS_ERR_OK == err) {
        err = lfs_mount(&s_lfs, &s_cfg);
    }
    s_mounted = (LFS_ERR_OK == err);
    if (s_mounted) {
        (void)lfs_mkdir(&s_lfs, "/cuee");
    }
    if (s_mounted) {
        (void)snprintf(s_status, sizeof(s_status), "mounted (formatted from the web page)");
    } else {
        (void)snprintf(s_status, sizeof(s_status), "unavailable: format failed (%d)", err);
    }
    unlock();
    return s_mounted;
}
