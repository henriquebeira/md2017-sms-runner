#include "z80_internal.h"

void exec_idx(z80* z, uint16_t* idx) {
    uint8_t op = nextb(z);
    z->cyc += 8;
    int8_t d; uint16_t tmp;

    switch (op) {
        case 0x09: *idx = add16(z, *idx, GET_BC()); break; case 0x19: *idx = add16(z, *idx, GET_DE()); break;
        case 0x29: *idx = add16(z, *idx, *idx); break; case 0x39: *idx = add16(z, *idx, z->sp); break;
        case 0x21: *idx = nextw(z); break; case 0x22: ww(z, nextw(z), *idx); break;
        case 0x2A: *idx = rw(z, nextw(z)); break; case 0x23: (*idx)++; break; case 0x2B: (*idx)--; break;
        case 0x24: *idx = (*idx & 0x00FF) | ((uint16_t)inc8(z, *idx >> 8) << 8); break;
        case 0x25: *idx = (*idx & 0x00FF) | ((uint16_t)dec8(z, *idx >> 8) << 8); break;
        case 0x26: *idx = (*idx & 0x00FF) | ((uint16_t)nextb(z) << 8); break;
        case 0x2C: *idx = (*idx & 0xFF00) | inc8(z, *idx & 0xFF); break;
        case 0x2D: *idx = (*idx & 0xFF00) | dec8(z, *idx & 0xFF); break;
        case 0x2E: *idx = (*idx & 0xFF00) | nextb(z); break;
        case 0x34: d = (int8_t)nextb(z); wb(z, *idx + d, inc8(z, rb(z, *idx + d))); break;
        case 0x35: d = (int8_t)nextb(z); wb(z, *idx + d, dec8(z, rb(z, *idx + d))); break;
        case 0x36: d = (int8_t)nextb(z); wb(z, *idx + d, nextb(z)); break;
        case 0x44: z->b = *idx >> 8; break; case 0x45: z->b = *idx & 0xFF; break;
        case 0x4C: z->c = *idx >> 8; break; case 0x4D: z->c = *idx & 0xFF; break;
        case 0x54: z->d = *idx >> 8; break; case 0x55: z->d = *idx & 0xFF; break;
        case 0x5C: z->e = *idx >> 8; break; case 0x5D: z->e = *idx & 0xFF; break;
        case 0x7C: z->a = *idx >> 8; break; case 0x7D: z->a = *idx & 0xFF; break;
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
        case 0x84: z->a = add8(z, z->a, *idx >> 8, 0); break;
        case 0x85: z->a = add8(z, z->a, *idx & 0xFF, 0); break;
        case 0x86: d = (int8_t)nextb(z); z->a = add8(z, z->a, rb(z, *idx + d), 0); break;
        case 0x8C: z->a = add8(z, z->a, *idx >> 8, z->f & CF); break;
        case 0x8D: z->a = add8(z, z->a, *idx & 0xFF, z->f & CF); break;
        case 0x8E: d = (int8_t)nextb(z); z->a = add8(z, z->a, rb(z, *idx + d), z->f & CF); break;
        case 0x94: z->a = sub8(z, z->a, *idx >> 8, 0); break;
        case 0x95: z->a = sub8(z, z->a, *idx & 0xFF, 0); break;
        case 0x96: d = (int8_t)nextb(z); z->a = sub8(z, z->a, rb(z, *idx + d), 0); break;
        case 0x9C: z->a = sub8(z, z->a, *idx >> 8, z->f & CF); break;
        case 0x9D: z->a = sub8(z, z->a, *idx & 0xFF, z->f & CF); break;
        case 0x9E: d = (int8_t)nextb(z); z->a = sub8(z, z->a, rb(z, *idx + d), z->f & CF); break;
        case 0xA4: z->a &= (*idx >> 8); z->f = szp_flags(z->a) | HF; break;
        case 0xA5: z->a &= (*idx & 0xFF); z->f = szp_flags(z->a) | HF; break;
        case 0xA6: d = (int8_t)nextb(z); z->a &= rb(z, *idx + d); z->f = szp_flags(z->a) | HF; break;
        case 0xAC: z->a ^= (*idx >> 8); z->f = szp_flags(z->a); break;
        case 0xAD: z->a ^= (*idx & 0xFF); z->f = szp_flags(z->a); break;
        case 0xAE: d = (int8_t)nextb(z); z->a ^= rb(z, *idx + d); z->f = szp_flags(z->a); break;
        case 0xB4: z->a |= (*idx >> 8); z->f = szp_flags(z->a); break;
        case 0xB5: z->a |= (*idx & 0xFF); z->f = szp_flags(z->a); break;
        case 0xB6: d = (int8_t)nextb(z); z->a |= rb(z, *idx + d); z->f = szp_flags(z->a); break;
        case 0xBC: sub8(z, z->a, *idx >> 8, 0); break;
        case 0xBD: sub8(z, z->a, *idx & 0xFF, 0); break;
        case 0xBE: d = (int8_t)nextb(z); sub8(z, z->a, rb(z, *idx + d), 0); break;
        case 0xCB: exec_cb(z, idx); break;
        case 0xE1: *idx = pop(z); break; case 0xE5: push(z, *idx); break;
        case 0xE3: tmp = rw(z, z->sp); ww(z, z->sp, *idx); *idx = tmp; break;
        case 0xE9: z->pc = *idx; break; case 0xF9: z->sp = *idx; break;
    }
}
