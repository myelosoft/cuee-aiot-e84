/* A fake RS-485 bus with two Modbus slaves, for the PC tests:
 *   slave 1: XY-MD02 (input 0x0001 = 30.5 C x10, 0x0002 = 54.6 %RH x10,
 *            holding 0x0101 = address, 0x0102 = baud code)
 *   slave 7: holding 0..9 = i*100, 10..11 = float 3.5 (high word first),
 *            coils 0..15 = 0b1010...
 * g_bus_* switches simulate faults. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "rs485.h"
#include "mb_proto.h"

bool g_bus_echo = true, g_bus_noise, g_bus_silent;
uint16_t g_md02_in[3] = { 0, 305, 546 };
uint16_t g_md02_hold[0x103] ;
uint16_t g_s7_hold[16];
int g_rs_opens;
static bool s_open;
static rs485_cfg_t s_cfg;

const char *rs485_open(const rs485_cfg_t *c)
{
    if (c->baud != 9600U) {
        s_open = true;                     /* opens, but slaves only talk 9600 */
    }
    s_open = true;
    s_cfg = *c;
    g_rs_opens++;
    return NULL;
}
void rs485_close(void) { s_open = false; }
bool rs485_is_open(void) { return s_open; }
uint32_t rs485_actual_baud(void) { return s_open ? s_cfg.baud : 0U; }
uint32_t rs485_char_us(void) { return 1146U; }

static size_t reply(uint8_t *o, size_t n) { uint16_t c = mb_crc16(o, n); o[n] = c & 0xFF; o[n + 1] = c >> 8; return n + 2; }
static size_t exc(uint8_t *o, uint8_t s, uint8_t fc, uint8_t code) { o[0] = s; o[1] = fc | 0x80; o[2] = code; return reply(o, 3); }

int rs485_xfer(const uint8_t *tx, size_t n, uint8_t *rx, size_t cap, size_t expect, uint32_t tmo, bool *echo_ok)
{
    (void)expect; (void)tmo; (void)cap;
    if (!s_open) return -1;
    if (echo_ok) *echo_ok = g_bus_echo;
    if (!g_bus_echo || g_bus_silent || s_cfg.baud != 9600U) return 0;
    if (n < 4 || mb_crc16(tx, n - 2) != (uint16_t)(tx[n - 2] | (tx[n - 1] << 8))) return 0;
    uint8_t s = tx[0], fc = tx[1];
    uint16_t a = (uint16_t)(tx[2] << 8 | tx[3]), q = (uint16_t)(tx[4] << 8 | tx[5]);
    size_t k = 0;
    if (s == 0) {                                     /* broadcast write: everyone obeys, nobody answers */
        if (fc == 6 && a < 0x103) g_md02_hold[a] = q;
        return 0;
    }
    if (s == 1) {
        if (fc == 4) {
            if (a < 1 || a + q > 3) k = exc(rx, s, fc, 2);
            else { rx[0] = s; rx[1] = fc; rx[2] = (uint8_t)(2 * q); for (int i = 0; i < q; i++) { rx[3 + 2 * i] = g_md02_in[a + i] >> 8; rx[4 + 2 * i] = g_md02_in[a + i] & 0xFF; } k = reply(rx, 3 + 2 * q); }
        } else if (fc == 3) {
            if (a < 0x101 || a + q > 0x103) k = exc(rx, s, fc, 2);
            else { rx[0] = s; rx[1] = fc; rx[2] = (uint8_t)(2 * q); for (int i = 0; i < q; i++) { rx[3 + 2 * i] = g_md02_hold[a + i] >> 8; rx[4 + 2 * i] = g_md02_hold[a + i] & 0xFF; } k = reply(rx, 3 + 2 * q); }
        } else if (fc == 6) {
            if (a < 0x101 || a > 0x102) k = exc(rx, s, fc, 2);
            else { g_md02_hold[a] = q; memcpy(rx, tx, 6); k = reply(rx, 6); }
        } else k = exc(rx, s, fc, 1);
    } else if (s == 7) {
        if (fc == 3) {
            if (a + q > 12) k = exc(rx, s, fc, 2);
            else { rx[0] = s; rx[1] = fc; rx[2] = (uint8_t)(2 * q); for (int i = 0; i < q; i++) { rx[3 + 2 * i] = g_s7_hold[a + i] >> 8; rx[4 + 2 * i] = g_s7_hold[a + i] & 0xFF; } k = reply(rx, 3 + 2 * q); }
        } else if (fc == 1) {
            rx[0] = s; rx[1] = fc; rx[2] = (uint8_t)((q + 7) / 8);
            for (int i = 0; i < rx[2]; i++) rx[3 + i] = 0x55;   /* coils 0,2,4,.. on */
            k = reply(rx, 3 + rx[2]);
        } else if (fc == 16) {
            uint8_t cnt = tx[5];
            for (int i = 0; i < cnt && a + i < 16; i++) g_s7_hold[a + i] = (uint16_t)(tx[7 + 2 * i] << 8 | tx[8 + 2 * i]);
            memcpy(rx, tx, 6); k = reply(rx, 6);
        } else k = exc(rx, s, fc, 1);
    } else {
        return 0;                                      /* nobody there */
    }
    if (g_bus_noise && k > 3) rx[3] ^= 0x10;          /* a flipped bit -> CRC error */
    return (int)k;
}
