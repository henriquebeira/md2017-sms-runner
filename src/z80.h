#ifndef Z80_H_
#define Z80_H_

#include <genesis.h>

typedef u8 uint8_t;
typedef u16 uint16_t;
typedef u32 uint32_t;
typedef s8 int8_t;

typedef struct z80 z80;
struct z80 {
  uint8_t (*read_byte)(void*, uint16_t);
  void (*write_byte)(void*, uint16_t, uint8_t);
  uint8_t (*port_in)(z80*, uint8_t);
  void (*port_out)(z80*, uint8_t, uint8_t);
  void* userdata;

  unsigned long cyc;
  uint16_t pc, sp, ix, iy;
  uint16_t mem_ptr;

  uint8_t a, f, b, c, d, e, h, l;
  uint8_t a_, f_, b_, c_, d_, e_, h_, l_;
  uint8_t i, r;

  uint8_t iff_delay;
  uint8_t interrupt_mode;
  uint8_t int_data;
  bool iff1, iff2;
  bool halted;
  bool int_pending, nmi_pending;
};

void z80_init(z80* const z);
void z80_step(z80* const z);
void z80_step_n(z80* const z, unsigned cycles);
void z80_gen_nmi(z80* const z);
void z80_gen_int(z80* const z, uint8_t data);

#endif
