#include "z80_internal.h"
#include <string.h>

void z80_init(z80* const z) {
    memset(z, 0, sizeof(z80));
    z->sp = 0xDFF0;
    z->a = 0xFF;
    z->f = 0xFF;
}

void z80_gen_nmi(z80* const z) { z->nmi_pending = true; }
void z80_gen_int(z80* const z, uint8_t data) { z->int_pending = true; z->int_data = data; }

static uint8_t get_reg(z80* z, uint8_t r) {
    switch (r) {
        case 0: return z->b; case 1: return z->c; case 2: return z->d; case 3: return z->e;
        case 4: return z->h; case 5: return z->l; case 6: return rb(z, GET_HL()); default: return z->a;
    }
}

static void set_reg(z80* z, uint8_t r, uint8_t v) {
    switch (r) {
        case 0: z->b = v; break; case 1: z->c = v; break; case 2: z->d = v; break; case 3: z->e = v; break;
        case 4: z->h = v; break; case 5: z->l = v; break; case 6: wb(z, GET_HL(), v); break; default: z->a = v; break;
    }
}

static bool check_cond(z80* z, uint8_t cc) {
    switch (cc) {
        case 0: return !(z->f & ZF); case 1: return (z->f & ZF);
        case 2: return !(z->f & CF); case 3: return (z->f & CF);
        case 4: return !(z->f & PF); case 5: return (z->f & PF);
        case 6: return !(z->f & SF); default: return (z->f & SF);
    }
}

void z80_step(z80* const z) {
    if (z->nmi_pending) {
        z->nmi_pending = false; z->halted = false;
        z->iff2 = z->iff1; z->iff1 = false;
        push(z, z->pc); z->pc = 0x0066; z->cyc += 11;
        return;
    }
    if (z->int_pending && z->iff1) {
        z->int_pending = false; z->halted = false;
        z->iff1 = z->iff2 = false;
        push(z, z->pc); z->pc = 0x0038; z->cyc += 13;
        return;
    }
    if (z->halted) { z->cyc += 4; return; }

    uint8_t op = nextb(z);
    z->cyc += 4;

    // 1. Acelerador de delay de boot: DEC BC (0B) + LD A,B (78) + OR C (B1) + JR NZ,-5 (20 FB)
    if (op == 0x0B && rb(z, z->pc) == 0x78 && rb(z, z->pc + 1) == 0xB1 &&
        rb(z, z->pc + 2) == 0x20 && rb(z, z->pc + 3) == 0xFB) {
        z->b = 0; z->c = 0; z->a = 0; z->f = ZF | PF;
        z->pc += 4; z->cyc += 64;
        return;
    }

    // 2. Acelerador de espera de VBlank: LD A,(HL) (7E) + OR A (B7) + JR NZ,-4 (20 FC)
    if (op == 0x7E && z->iff1 && rb(z, z->pc) == 0xB7 &&
        rb(z, z->pc + 1) == 0x20 && rb(z, z->pc + 2) == 0xFC) {
        uint8_t flag = rb(z, GET_HL());
        if (flag != 0) {
            z->pc--; // Volta para 7E e entra em estado ocioso até a interrupção VBlank
            z->halted = true;
            return;
        }
    }

    if (op >= 0x40 && op <= 0x7F) {
        if (op == 0x76) { z->halted = true; return; }
        set_reg(z, (op >> 3) & 7, get_reg(z, op & 7));
        return;
    }
    if (op >= 0x80 && op <= 0xBF) {
        uint8_t v = get_reg(z, op & 7);
        switch ((op >> 3) & 7) {
            case 0: z->a = add8(z, z->a, v, 0); break;
            case 1: z->a = add8(z, z->a, v, z->f & CF); break;
            case 2: z->a = sub8(z, z->a, v, 0); break;
            case 3: z->a = sub8(z, z->a, v, z->f & CF); break;
            case 4: z->a &= v; z->f = szp_flags(z->a) | HF; break;
            case 5: z->a ^= v; z->f = szp_flags(z->a); break;
            case 6: z->a |= v; z->f = szp_flags(z->a); break;
            case 7: sub8(z, z->a, v, 0); break;
        }
        return;
    }

    int8_t d; uint16_t w; uint8_t t;
    switch (op) {
        case 0x00: break;
        case 0x01: SET_BC(nextw(z)); break; case 0x11: SET_DE(nextw(z)); break;
        case 0x21: SET_HL(nextw(z)); break; case 0x31: z->sp = nextw(z); break;
        case 0x02: wb(z, GET_BC(), z->a); break; case 0x12: wb(z, GET_DE(), z->a); break;
        case 0x22: ww(z, nextw(z), GET_HL()); break; case 0x32: wb(z, nextw(z), z->a); break;
        case 0x0A: z->a = rb(z, GET_BC()); break; case 0x1A: z->a = rb(z, GET_DE()); break;
        case 0x2A: SET_HL(rw(z, nextw(z))); break; case 0x3A: z->a = rb(z, nextw(z)); break;
        case 0x03: SET_BC(GET_BC() + 1); break; case 0x13: SET_DE(GET_DE() + 1); break;
        case 0x23: SET_HL(GET_HL() + 1); break; case 0x33: z->sp++; break;
        case 0x0B: SET_BC(GET_BC() - 1); break; case 0x1B: SET_DE(GET_DE() - 1); break;
        case 0x2B: SET_HL(GET_HL() - 1); break; case 0x3B: z->sp--; break;
        case 0x04: case 0x0C: case 0x14: case 0x1C: case 0x24: case 0x2C: case 0x34: case 0x3C:
            t = (op >> 3) & 7; set_reg(z, t, inc8(z, get_reg(z, t))); break;
        case 0x05: case 0x0D: case 0x15: case 0x1D: case 0x25: case 0x2D: case 0x35: case 0x3D:
            t = (op >> 3) & 7; set_reg(z, t, dec8(z, get_reg(z, t))); break;
        case 0x06: case 0x0E: case 0x16: case 0x1E: case 0x26: case 0x2E: case 0x36: case 0x3E:
            set_reg(z, (op >> 3) & 7, nextb(z)); break;
        case 0x07: t = z->a >> 7; z->a = (z->a << 1) | t; z->f = (z->f & (SF | ZF | PF)) | t; break;
        case 0x0F: t = z->a & 1; z->a = (z->a >> 1) | (t << 7); z->f = (z->f & (SF | ZF | PF)) | t; break;
        case 0x17: t = z->a >> 7; z->a = (z->a << 1) | (z->f & CF); z->f = (z->f & (SF | ZF | PF)) | t; break;
        case 0x1F: t = z->a & 1; z->a = (z->a >> 1) | ((z->f & CF) << 7); z->f = (z->f & (SF | ZF | PF)) | t; break;
        case 0x08: t = z->a; z->a = z->a_; z->a_ = t; t = z->f; z->f = z->f_; z->f_ = t; break;
        case 0x09: SET_HL(add16(z, GET_HL(), GET_BC())); break;
        case 0x19: SET_HL(add16(z, GET_HL(), GET_DE())); break;
        case 0x29: SET_HL(add16(z, GET_HL(), GET_HL())); break;
        case 0x39: SET_HL(add16(z, GET_HL(), z->sp)); break;
        case 0x10: d = (int8_t)nextb(z); if (--z->b != 0) { z->pc += d; z->cyc += 5; } break;
        case 0x18: d = (int8_t)nextb(z); z->pc += d; z->cyc += 8; break;
        case 0x20: case 0x28: case 0x30: case 0x38:
            d = (int8_t)nextb(z); if (check_cond(z, (op >> 3) & 3)) { z->pc += d; z->cyc += 5; } break;
        case 0x27: {
            uint8_t corr = 0, cf = z->f & CF;
            if ((z->f & HF) || ((z->a & 0x0F) > 9)) corr |= 0x06;
            if (cf || (z->a > 0x99)) { corr |= 0x60; cf = CF; }
            z->a = (z->f & NF) ? (z->a - corr) : (z->a + corr);
            z->f = szp_flags(z->a) | (z->f & NF) | cf;
            break;
        }
        case 0x2F: z->a = ~z->a; z->f |= HF | NF; break;
        case 0x37: z->f = (z->f & (SF | ZF | PF)) | CF; break;
        case 0x3F: z->f = (z->f & (SF | ZF | PF)) | ((z->f & CF) ? HF : CF); break;
        case 0xC0: case 0xC8: case 0xD0: case 0xD8: case 0xE0: case 0xE8: case 0xF0: case 0xF8:
            if (check_cond(z, (op >> 3) & 7)) { z->pc = pop(z); z->cyc += 6; } break;
        case 0xC1: SET_BC(pop(z)); break; case 0xD1: SET_DE(pop(z)); break;
        case 0xE1: SET_HL(pop(z)); break; case 0xF1: SET_AF(pop(z)); break;
        case 0xC5: push(z, GET_BC()); break; case 0xD5: push(z, GET_DE()); break;
        case 0xE5: push(z, GET_HL()); break; case 0xF5: push(z, GET_AF()); break;
        case 0xC2: case 0xCA: case 0xD2: case 0xDA: case 0xE2: case 0xEA: case 0xF2: case 0xFA:
            w = nextw(z); if (check_cond(z, (op >> 3) & 7)) z->pc = w; break;
        case 0xC3: z->pc = nextw(z); break;
        case 0xC4: case 0xCC: case 0xD4: case 0xDC: case 0xE4: case 0xEC: case 0xF4: case 0xFC:
            w = nextw(z); if (check_cond(z, (op >> 3) & 7)) { push(z, z->pc); z->pc = w; z->cyc += 7; } break;
        case 0xCD: w = nextw(z); push(z, z->pc); z->pc = w; z->cyc += 7; break;
        case 0xC9: z->pc = pop(z); z->cyc += 6; break;
        case 0xC6: z->a = add8(z, z->a, nextb(z), 0); break;
        case 0xCE: z->a = add8(z, z->a, nextb(z), z->f & CF); break;
        case 0xD6: z->a = sub8(z, z->a, nextb(z), 0); break;
        case 0xDE: z->a = sub8(z, z->a, nextb(z), z->f & CF); break;
        case 0xE6: z->a &= nextb(z); z->f = szp_flags(z->a) | HF; break;
        case 0xEE: z->a ^= nextb(z); z->f = szp_flags(z->a); break;
        case 0xF6: z->a |= nextb(z); z->f = szp_flags(z->a); break;
        case 0xFE: sub8(z, z->a, nextb(z), 0); break;
        case 0xC7: case 0xCF: case 0xD7: case 0xDF: case 0xE7: case 0xEF: case 0xF7: case 0xFF:
            push(z, z->pc); z->pc = op & 0x38; z->cyc += 7; break;
        case 0xCB: exec_cb(z, NULL); break;
        case 0xD3: z->port_out(z, nextb(z), z->a); break;
        case 0xDB: z->a = z->port_in(z, nextb(z)); break;
        case 0xD9:
            t = z->b; z->b = z->b_; z->b_ = t; t = z->c; z->c = z->c_; z->c_ = t;
            t = z->d; z->d = z->d_; z->d_ = t; t = z->e; z->e = z->e_; z->e_ = t;
            t = z->h; z->h = z->h_; z->h_ = t; t = z->l; z->l = z->l_; z->l_ = t;
            break;
        case 0xDD: exec_idx(z, &z->ix); break;
        case 0xFD: exec_idx(z, &z->iy); break;
        case 0xED: exec_ed(z); break;
        case 0xE3: w = rw(z, z->sp); ww(z, z->sp, GET_HL()); SET_HL(w); break;
        case 0xE9: z->pc = GET_HL(); break;
        case 0xEB: w = GET_DE(); SET_DE(GET_HL()); SET_HL(w); break;
        case 0xF3: z->iff1 = z->iff2 = false; break;
        case 0xFB: z->iff1 = z->iff2 = true; break;
        case 0xF9: z->sp = GET_HL(); break;
    }
}

void z80_step_n(z80* const z, unsigned cycles) {
    unsigned long target = z->cyc + cycles;
    while (z->cyc < target) {
        if (z->halted && !z->int_pending && !z->nmi_pending) {
            z->cyc = target;
            break;
        }
        z80_step(z);
    }
}
