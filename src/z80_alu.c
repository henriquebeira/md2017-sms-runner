#include "z80_internal.h"

static uint8_t parity(uint8_t v) {
    v ^= v >> 4; v ^= v >> 2; v ^= v >> 1;
    return (v & 1) ? 0 : PF;
}

uint8_t szp_flags(uint8_t v) {
    return (v & SF) | (v == 0 ? ZF : 0) | parity(v) | (v & (XF | YF));
}

uint8_t add8(z80* z, uint8_t a, uint8_t b, uint8_t cy) {
    uint16_t res = a + b + cy;
    uint8_t r = res & 0xFF;
    z->f = szp_flags(r)
         | ((res > 0xFF) ? CF : 0)
         | (((a ^ b ^ r) & 0x10) ? HF : 0)
         | ((((a ^ ~b) & (a ^ r)) & 0x80) ? PF : 0);
    return r;
}

uint8_t sub8(z80* z, uint8_t a, uint8_t b, uint8_t cy) {
    int res = (int)a - (int)b - (int)cy;
    uint8_t r = res & 0xFF;
    z->f = (szp_flags(r) & ~PF) | NF
         | ((res < 0) ? CF : 0)
         | (((a ^ b ^ r) & 0x10) ? HF : 0)
         | ((((a ^ b) & (a ^ r)) & 0x80) ? PF : 0);
    return r;
}

uint8_t inc8(z80* z, uint8_t a) {
    uint8_t r = a + 1;
    z->f = (z->f & CF) | (szp_flags(r) & ~PF)
         | ((r == 0x80) ? PF : 0)
         | (((a & 0x0F) == 0x0F) ? HF : 0);
    return r;
}

uint8_t dec8(z80* z, uint8_t a) {
    uint8_t r = a - 1;
    z->f = (z->f & CF) | (szp_flags(r) & ~PF) | NF
         | ((a == 0x80) ? PF : 0)
         | (((a & 0x0F) == 0x00) ? HF : 0);
    return r;
}

uint16_t add16(z80* z, uint16_t a, uint16_t b) {
    uint32_t res = (uint32_t)a + (uint32_t)b;
    z->f = (z->f & (SF | ZF | PF))
         | ((res > 0xFFFF) ? CF : 0)
         | (((a ^ b ^ res) & 0x1000) ? HF : 0)

         | ((res >> 8) & (XF | YF));
    return res & 0xFFFF;
}
