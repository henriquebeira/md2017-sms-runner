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

void exec_cb(z80* z, uint16_t* idx_addr) {
    int8_t d = idx_addr ? (int8_t)nextb(z) : 0;
    uint8_t op = nextb(z);
    uint8_t r_idx = op & 0x07;
    uint8_t val;

    if (idx_addr) {
        val = rb(z, *idx_addr + d);
    } else {
        switch (r_idx) {
            case 0: val = z->b; break; case 1: val = z->c; break;
            case 2: val = z->d; break; case 3: val = z->e; break;
            case 4: val = z->h; break; case 5: val = z->l; break;
            case 6: val = rb(z, GET_HL()); break; default: val = z->a; break;
        }
    }

    uint8_t group = op >> 6;
    uint8_t bit = (op >> 3) & 0x07;

    if (group == 0) {
        uint8_t c;
        switch (bit) {
            case 0: c = val >> 7; val = (val << 1) | c; z->f = szp_flags(val) | c; break;
            case 1: c = val & 1; val = (val >> 1) | (c << 7); z->f = szp_flags(val) | c; break;
            case 2: c = val >> 7; val = (val << 1) | (z->f & CF); z->f = szp_flags(val) | c; break;
            case 3: c = val & 1; val = (val >> 1) | ((z->f & CF) << 7); z->f = szp_flags(val) | c; break;
            case 4: c = val >> 7; val <<= 1; z->f = szp_flags(val) | c; break;
            case 5: c = val & 1; val = (val >> 1) | (val & 0x80); z->f = szp_flags(val) | c; break;
            case 6: c = val >> 7; val = (val << 1) | 1; z->f = szp_flags(val) | c; break;
            case 7: c = val & 1; val >>= 1; z->f = szp_flags(val) | c; break;
        }
    } else if (group == 1) {
        uint8_t res = val & (1 << bit);
        z->f = (z->f & CF) | HF | (res ? (res & SF) : (ZF | PF));
        return;
    } else if (group == 2) {
        val &= ~(1 << bit);
    } else {
        val |= (1 << bit);
    }

    if (idx_addr) wb(z, *idx_addr + d, val);
    switch (r_idx) {
        case 0: z->b = val; break; case 1: z->c = val; break;
        case 2: z->d = val; break; case 3: z->e = val; break;
        case 4: z->h = val; break; case 5: z->l = val; break;
        case 6: if (!idx_addr) wb(z, GET_HL(), val); break;
        case 7: z->a = val; break;
    }
}

void exec_ed(z80* z) {
    uint8_t op = nextb(z);
    z->cyc += 8;
    switch (op) {
        case 0x42: case 0x52: case 0x62: case 0x72: {
            uint16_t ss = (op == 0x42) ? GET_BC() : (op == 0x52) ? GET_DE() : (op == 0x62) ? GET_HL() : z->sp;
            int res = (int)GET_HL() - (int)ss - (z->f & CF);
            SET_HL(res & 0xFFFF);
            z->f = NF | ((res < 0) ? CF : 0) | (((res & 0xFFFF) == 0) ? ZF : 0) | ((res >> 8) & SF);
            break;
        }
        case 0x4A: case 0x5A: case 0x6A: case 0x7A: {
            uint16_t ss = (op == 0x4A) ? GET_BC() : (op == 0x5A) ? GET_DE() : (op == 0x6A) ? GET_HL() : z->sp;
            uint32_t res = (uint32_t)GET_HL() + (uint32_t)ss + (z->f & CF);
            SET_HL(res & 0xFFFF);
            z->f = ((res > 0xFFFF) ? CF : 0) | (((res & 0xFFFF) == 0) ? ZF : 0) | ((res >> 8) & SF);
            break;
        }
        case 0x43: ww(z, nextw(z), GET_BC()); break; case 0x53: ww(z, nextw(z), GET_DE()); break;
        case 0x63: ww(z, nextw(z), GET_HL()); break; case 0x73: ww(z, nextw(z), z->sp); break;
        case 0x4B: SET_BC(rw(z, nextw(z))); break; case 0x5B: SET_DE(rw(z, nextw(z))); break;
        case 0x6B: SET_HL(rw(z, nextw(z))); break; case 0x7B: z->sp = rw(z, nextw(z)); break;
        case 0x44: z->a = sub8(z, 0, z->a, 0); break;
        case 0x45: case 0x4D: z->iff1 = z->iff2; z->pc = pop(z); break;
        case 0x46: z->interrupt_mode = 0; break; case 0x56: z->interrupt_mode = 1; break;
        case 0x5E: z->interrupt_mode = 2; break;
        case 0x47: z->i = z->a; break; case 0x4F: z->r = z->a; break;
        case 0x57: z->a = z->i; z->f = (z->f & CF) | szp_flags(z->a); break;
        case 0x5F: z->a = z->r; z->f = (z->f & CF) | szp_flags(z->a); break;
        case 0x78: z->a = z->port_in(z, z->c); z->f = (z->f & CF) | szp_flags(z->a); break;
        case 0x79: z->port_out(z, z->c, z->a); break;
        case 0xA0: case 0xB0: {
            uint16_t hl = GET_HL(), de = GET_DE(), bc = GET_BC();
            wb(z, de++, rb(z, hl++)); bc--;
            SET_HL(hl); SET_DE(de); SET_BC(bc);
            z->f = (z->f & (SF | ZF | CF)) | (bc ? PF : 0);
            if (op == 0xB0 && bc != 0) { z->pc -= 2; z->cyc += 5; }
            break;
        }
        case 0xA8: case 0xB8: {
            uint16_t hl = GET_HL(), de = GET_DE(), bc = GET_BC();
            wb(z, de--, rb(z, hl--)); bc--;
            SET_HL(hl); SET_DE(de); SET_BC(bc);
            z->f = (z->f & (SF | ZF | CF)) | (bc ? PF : 0);
            if (op == 0xB8 && bc != 0) { z->pc -= 2; z->cyc += 5; }
            break;
        }
        case 0xA1: case 0xB1: {
            uint16_t hl = GET_HL(), bc = GET_BC();
            uint8_t v = rb(z, hl++); bc--;
            SET_HL(hl); SET_BC(bc);
            uint8_t cf = z->f & CF;
            sub8(z, z->a, v, 0);
            z->f = (z->f & ~(CF | PF)) | cf | (bc ? PF : 0);
            if (op == 0xB1 && bc != 0 && !(z->f & ZF)) { z->pc -= 2; z->cyc += 5; }
            break;
        }
        case 0xA3: case 0xB3: {
            uint16_t hl = GET_HL();
            uint8_t v = rb(z, hl++);
            z->b = dec8(z, z->b);
            z->port_out(z, z->c, v);
            SET_HL(hl);
            if (op == 0xB3 && z->b != 0) { z->pc -= 2; z->cyc += 5; }
            break;
        }
    }
}

void exec_idx(z80* z, uint16_t* idx) {
    uint8_t op = nextb(z);
    z->cyc += 8;
    int8_t d; uint16_t tmp;

    switch (op) {
        case 0x09: *idx = add16(z, *idx, GET_BC()); break; case 0x19: *idx = add16(z, *idx, GET_DE()); break;
        case 0x29: *idx = add16(z, *idx, *idx); break; case 0x39: *idx = add16(z, *idx, z->sp); break;
        case 0x21: *idx = nextw(z); break; case 0x22: ww(z, nextw(z), *idx); break;
        case 0x2A: *idx = rw(z, nextw(z)); break; case 0x23: (*idx)++; break; case 0x2B: (*idx)--; break;
        case 0x34: d = (int8_t)nextb(z); wb(z, *idx + d, inc8(z, rb(z, *idx + d))); break;
        case 0x35: d = (int8_t)nextb(z); wb(z, *idx + d, dec8(z, rb(z, *idx + d))); break;
        case 0x36: d = (int8_t)nextb(z); wb(z, *idx + d, nextb(z)); break;
        case 0x46: d = (int8_t)nextb(z); z->b = rb(z, *idx + d); break;
        case 0x4E: d = (int8_t)nextb(z); z->c = rb(z, *idx + d); break;
        case 0x56: d = (int8_t)nextb(z); z->d = rb(z, *idx + d); break;
        case 0x5E: d = (int8_t)nextb(z); z->e = rb(z, *idx + d); break;
        case 0x66: d = (int8_t)nextb(z); z->h = rb(z, *idx + d); break;
        case 0x6E: d = (int8_t)nextb(z); z->l = rb(z, *idx + d); break;
        case 0x7E: d = (int8_t)nextb(z); z->a = rb(z, *idx + d); break;
        case 0x70: d = (int8_t)nextb(z); wb(z, *idx + d, z->b); break;
        case 0x71: d = (int8_t)nextb(z); wb(z, *idx + d, z->c); break;
        case 0x72: d = (int8_t)nextb(z); wb(z, *idx + d, z->d); break;
        case 0x73: d = (int8_t)nextb(z); wb(z, *idx + d, z->e); break;
        case 0x74: d = (int8_t)nextb(z); wb(z, *idx + d, z->h); break;
        case 0x75: d = (int8_t)nextb(z); wb(z, *idx + d, z->l); break;
        case 0x77: d = (int8_t)nextb(z); wb(z, *idx + d, z->a); break;
        case 0x86: d = (int8_t)nextb(z); z->a = add8(z, z->a, rb(z, *idx + d), 0); break;
        case 0x8E: d = (int8_t)nextb(z); z->a = add8(z, z->a, rb(z, *idx + d), z->f & CF); break;
        case 0x96: d = (int8_t)nextb(z); z->a = sub8(z, z->a, rb(z, *idx + d), 0); break;
        case 0x9E: d = (int8_t)nextb(z); z->a = sub8(z, z->a, rb(z, *idx + d), z->f & CF); break;
        case 0xA6: d = (int8_t)nextb(z); z->a &= rb(z, *idx + d); z->f = szp_flags(z->a) | HF; break;
        case 0xAE: d = (int8_t)nextb(z); z->a ^= rb(z, *idx + d); z->f = szp_flags(z->a); break;
        case 0xB6: d = (int8_t)nextb(z); z->a |= rb(z, *idx + d); z->f = szp_flags(z->a); break;
        case 0xBE: d = (int8_t)nextb(z); sub8(z, z->a, rb(z, *idx + d), 0); break;
        case 0xCB: exec_cb(z, idx); break;
        case 0xE1: *idx = pop(z); break; case 0xE5: push(z, *idx); break;
        case 0xE3: tmp = rw(z, z->sp); ww(z, z->sp, *idx); *idx = tmp; break;
        case 0xE9: z->pc = *idx; break; case 0xF9: z->sp = *idx; break;
    }
}
