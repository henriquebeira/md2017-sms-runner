#include <genesis.h>
#include "resources.h"
#include "z80.h"

#define MD_PSG_PORT (*(volatile u8*)0xC00011)

// Memória do Master System
u8 sms_ram[0x2000];       // 8KB RAM interna (0xC000 - 0xDFFF)
u8 sms_vram[0x4000];      // 16KB VRAM do VDP SMS
u8 sms_cram[32];          // 32 bytes de paleta SMS
u8 sms_vdp_regs[16];      // 16 registradores do VDP SMS
u8 sms_banks[3] = {0, 1, 2}; // Páginas do Mapper Sega (0xFFFD, 0xFFFE, 0xFFFF)

// Estado do VDP SMS
u16 vdp_addr = 0;
u8 vdp_code = 0;
u8 vdp_latch = 0;
u8 vdp_first_byte = 0;
u8 vdp_status = 0;
u8 vdp_read_buffer = 0;
u8 tile_dirty[512];

const u8 sms_to_md_channel[4] = {0, 2, 5, 7};

u16 convert_sms_color_to_md(u8 sms_color) {
    u8 r = sms_to_md_channel[(sms_color >> 0) & 0x03];
    u8 g = sms_to_md_channel[(sms_color >> 2) & 0x03];
    u8 b = sms_to_md_channel[(sms_color >> 4) & 0x03];
    return RGB3_3_3_TO_VDPCOLOR(r, g, b);
}

void decode_sms_tile_to_md(const u8* sms_tile, u32* md_tile) {
    u16 y, x;
    for (y = 0; y < 8; y++) {
        u8 bp0 = sms_tile[y * 4 + 0];
        u8 bp1 = sms_tile[y * 4 + 1];
        u8 bp2 = sms_tile[y * 4 + 2];
        u8 bp3 = sms_tile[y * 4 + 3];
        u32 row = 0;
        for (x = 0; x < 8; x++) {
            u8 bit = 7 - x;
            u8 color = ((bp0 >> bit) & 1)
                     | (((bp1 >> bit) & 1) << 1)
                     | (((bp2 >> bit) & 1) << 2)
                     | (((bp3 >> bit) & 1) << 3);
            row |= ((u32)color << ((7 - x) * 4));
        }
        md_tile[y] = row;
    }
}

// Leitura de memória da CPU Z80 (Mapper Sega + RAM)
static uint8_t rb(void* userdata, uint16_t addr) {
    if (addr < 0x0400) {
        return sms_rom_data[addr]; // Primeiros 1KB fixos
    } else if (addr < 0x4000) {
        return sms_rom_data[(sms_banks[0] * 0x4000) + (addr & 0x3FFF)];
    } else if (addr < 0x8000) {
        return sms_rom_data[(sms_banks[1] * 0x4000) + (addr & 0x3FFF)];
    } else if (addr < 0xC000) {
        return sms_rom_data[(sms_banks[2] * 0x4000) + (addr & 0x3FFF)];
    } else {
        return sms_ram[addr & 0x1FFF];
    }
}

// Escrita de memória da CPU Z80 (RAM + Registradores de Banco 0xFFFD-0xFFFF)
static void wb(void* userdata, uint16_t addr, uint8_t val) {
    if (addr >= 0xC000) {
        sms_ram[addr & 0x1FFF] = val;
        if (addr == 0xFFFD) sms_banks[0] = val & 0x07;
        else if (addr == 0xFFFE) sms_banks[1] = val & 0x07;
        else if (addr == 0xFFFF) sms_banks[2] = val & 0x07;
    }
}

// Leitura de portas I/O do Z80 (VDP + Controles)
static uint8_t port_in(z80* const z, uint8_t port) {
    switch (port & 0xC1) {
        case 0x40: // V Counter (linha atual do feixe de vídeo)
            return 0x00;
        case 0x80: { // VDP Data Read
            u8 ret = vdp_read_buffer;
            vdp_read_buffer = sms_vram[vdp_addr & 0x3FFF];
            vdp_addr = (vdp_addr + 1) & 0x3FFF;
            vdp_latch = 0;
            return ret;
        }
        case 0x81: { // VDP Status Flags (VBlank / Sprite Overflow)
            u8 st = vdp_status;
            vdp_status &= 0x1F; // Limpa flag de interrupção VBlank após leitura
            vdp_latch = 0;
            return st;
        }
        case 0xC0: { // Porta 0xDC: Joypad 1
            u16 joy = JOY_readJoypad(JOY_1);
            u8 p = 0xFF;
            if (joy & BUTTON_UP)    p &= ~(1 << 0);
            if (joy & BUTTON_DOWN)  p &= ~(1 << 1);
            if (joy & BUTTON_LEFT)  p &= ~(1 << 2);
            if (joy & BUTTON_RIGHT) p &= ~(1 << 3);
            if (joy & BUTTON_B)     p &= ~(1 << 4);
            if (joy & BUTTON_C)     p &= ~(1 << 5);
            return p;
        }
        case 0xC1: // Porta 0xDD: Joypad 2 / Reset
            return 0xFF;
    }
    return 0xFF;
}

// Escrita de portas I/O do Z80 (PSG Som + VDP Controle/Dados)
static void port_out(z80* const z, uint8_t port, uint8_t val) {
    switch (port & 0xC1) {
        case 0x41: // Porta 0x7F: Áudio PSG direto no chip do Mega Drive
            MD_PSG_PORT = val;
            break;

        case 0x80: // Porta 0xBE: VDP Data Write (VRAM ou CRAM)
            vdp_latch = 0;
            vdp_read_buffer = val;
            if (vdp_code == 3) {
                // Escrita na Paleta de Cores (CRAM)
                u8 c_idx = vdp_addr & 0x1F;
                sms_cram[c_idx] = val;
                PAL_setColor((c_idx < 16) ? c_idx : (16 + (c_idx - 16)), convert_sms_color_to_md(val));
            } else {
                // Escrita na VRAM
                u16 a = vdp_addr & 0x3FFF;
                sms_vram[a] = val;
                if (a < 0x3800) {
                    tile_dirty[a >> 5] = 1; // Marca o tile para atualização na VRAM do MD
                }
            }
            vdp_addr = (vdp_addr + 1) & 0x3FFF;
            break;

        case 0x81: // Porta 0xBF: VDP Control / Register Write
            if (!vdp_latch) {
                vdp_first_byte = val;
                vdp_latch = 1;
            } else {
                vdp_latch = 0;
                vdp_code = (val >> 6) & 0x03;
                vdp_addr = ((u16)(val & 0x3F) << 8) | vdp_first_byte;
                if (vdp_code == 0) {
                    vdp_read_buffer = sms_vram[vdp_addr & 0x3FFF];
                    vdp_addr = (vdp_addr + 1) & 0x3FFF;
                } else if (vdp_code == 2) {
                    u8 reg = val & 0x0F;
                    sms_vdp_regs[reg] = vdp_first_byte;
                }
            }
            break;
    }
}

// Sincroniza VRAM do Master System com a tela do Mega Drive a cada frame
void render_sms_frame() {
    u32 md_tile[8];
    u16 i, tx, ty;

    // 1. Atualiza apenas os tiles modificados (até 64 por frame para manter velocidade)
    u16 updated = 0;
    for (i = 0; i < 448 && updated < 64; i++) {
        if (tile_dirty[i]) {
            decode_sms_tile_to_md(&sms_vram[i * 32], md_tile);
            VDP_loadTileData(md_tile, TILE_USER_INDEX + i, 1, CPU);
            tile_dirty[i] = 0;
            updated++;
        }
    }

    // 2. Renderiza a Name Table (Mapa de fundo 32x24 tiles, base padrão 0x3800)
    u16 name_base = ((sms_vdp_regs[2] >> 1) & 0x07) << 11;
    for (ty = 0; ty < 24; ty++) {
        for (tx = 0; tx < 32; tx++) {
            u16 entry_addr = (name_base + (ty * 64) + (tx * 2)) & 0x3FFF;
            u16 entry = sms_vram[entry_addr] | (sms_vram[entry_addr + 1] << 8);
            u16 tile_num = entry & 0x01FF;
            u8 hflip = (entry >> 9) & 1;
            u8 vflip = (entry >> 10) & 1;
            u8 pal = (entry >> 11) & 1;
            u8 prio = (entry >> 12) & 1;

            if (tile_num < 448) {
                VDP_setTileMapXY(BG_A,
                    TILE_ATTR_FULL(pal ? PAL1 : PAL0, prio, vflip, hflip, TILE_USER_INDEX + tile_num),
                    tx + 4, ty + 2); // Centraliza 256x192 dentro de 320x224
            }
        }
    }
}

int main() {
    z80 cpu;
    u16 prev_joy = 0;

    VDP_setScreenWidth320();
    JOY_init();

    // Inicializa CPU Z80
    z80_init(&cpu);
    cpu.read_byte = rb;
    cpu.write_byte = wb;
    cpu.port_in = port_in;
    cpu.port_out = port_out;

    while (1) {
        u16 joy = JOY_readJoypad(JOY_1);

        // Botão START dispara interrupção NMI (botão PAUSE do Master System)
        if ((joy & BUTTON_START) && !(prev_joy & BUTTON_START)) {
            z80_gen_nmi(&cpu);
        }
        prev_joy = joy;

        // Executa ciclos da CPU Z80 correspondentes a 1 frame (~59.737 ciclos a 3.58 MHz)
        // Ajustado para equilibrar desempenho no 68000
        z80_step_n(&cpu, 20000);

        // Gera interrupção de VBlank do VDP SMS se habilitada (Reg 1, bit 5)
        vdp_status |= 0x80;
        if (sms_vdp_regs[1] & 0x20) {
            z80_gen_int(&cpu, 0xFF);
        }

        render_sms_frame();
        SYS_doVBlankProcess();
    }

    return 0;
}
