#ifndef Z80_INTERNAL_H_
#define Z80_INTERNAL_H_

#include "z80.h"

#define CF 0x01
#define NF 0x02
#define PF 0x04
#define XF 0x08
#define HF 0x10
#define YF 0x20
#define ZF 0x40
#define SF 0x80

#define GET_BC() ((z->b << 8) | z->c)
#define GET_DE() ((z->d << 8) | z->e)
#define GET_HL() ((z->h << 8) | z->l)
#define GET_AF() ((z->a << 8) | z->f)

#define SET_BC(v) do { uint16_t _v = (v); z->b = _v >> 8; z->c = _v & 0xFF; } while(0)
#define SET_DE(v) do { uint16_t _v = (v); z->d = _v >> 8; z->e = _v & 0xFF; } while(0)
#define SET_HL(v) do { uint16_t _v = (v); z->h = _v >> 8; z->l = _v & 0xFF; } while(0)
#define SET_AF(v) do { uint16_t _v = (v); z->a = _v >> 8; z->f = _v & 0xFF; } while(0)

static inline uint8_t rb(z80* z, uint16_t addr) { return z->read_byte(z->userdata, addr); }
static inline void wb(z80* z, uint16_t addr, uint8_t val) { z->write_byte(z->userdata, addr, val); }
static inline uint16_t rw(z80* z, uint16_t addr) { return rb(z, addr) | (rb(z, addr + 1) << 8); }
static inline void ww(z80* z, uint16_t addr, uint16_t val) { wb(z, addr, val & 0xFF); wb(z, addr + 1, val >> 8); }

static inline uint8_t nextb(z80* z) { return rb(z, z->pc++); }
static inline uint16_t nextw(z80* z) { uint16_t w = rw(z, z->pc); z->pc += 2; return w; }
static inline void push(z80* z, uint16_t val) { z->sp -= 2; ww(z, z->sp, val); }
static inline uint16_t pop(z80* z) { uint16_t w = rw(z, z->sp); z->sp += 2; return w; }

// Funções auxiliares implementadas em z80_ext.c
uint8_t szp_flags(uint8_t v);
uint8_t add8(z80* z, uint8_t a, uint8_t b, uint8_t cy);
uint8_t sub8(z80* z, uint8_t a, uint8_t b, uint8_t cy);
uint8_t inc8(z80* z, uint8_t a);
uint8_t dec8(z80* z, uint8_t a);
uint16_t add16(z80* z, uint16_t a, uint16_t b);

void exec_cb(z80* z, uint16_t* idx_addr);
void exec_ed(z80* z);
void exec_idx(z80* z, uint16_t* idx);

#endif
