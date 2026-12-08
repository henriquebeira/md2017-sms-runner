#ifndef Z80_Z80_H_
#define Z80_Z80_H_

#include <stdint.h>
#include <stdbool.h>

typedef struct z80 z80;
struct z80 {
  uint8_t (*read_byte)(void*, uint16_t);
  void (*write_byte)(void*, uint16_t, uint8_t);
  uint8_t (*port_in)(z80*, uint8_t);
  void (*port_out)(z80*, uint8_t, uint8_t);
  void* userdata;

  unsigned long cyc; // Contador de ciclos

  uint16_t pc, sp, ix, iy; // Registradores de 16 bits
  uint16_t mem_ptr;        // Registrador interno WZ

  // Registradores principais (8 bits)
  uint8_t a, f, b, c, d, e, h, l;
  // Registradores alternativos (shadow)
  uint8_t a_, f_, b_, c_, d_, e_, h_, l_;
  // Registradores especiais
  uint8_t i, r;

  // Flags e estado de interrupção
  uint8_t iff_delay;
  uint8_t interrupt_mode;
  uint8_t int_data;
  bool iff1 : 1, iff2 : 1;
  bool halted : 1;
  bool int_pending : 1, nmi_pending : 1;
};

void z80_init(z80* const z);
void z80_step(z80* const z);
void z80_step_n(z80* const z, unsigned cycles);
void z80_debug_output(const z80* const z);
void z80_gen_nmi(z80* const z);
void z80_gen_int(z80* const z, uint8_t data);

#endif // Z80_Z80_H_
