#include <genesis.h>
#include "resources.h"
#include "z80.h"

#define MD_PSG_PORT (*(volatile u8*)0xC00011)

z80 cpu;
u8 sms_ram[0x2000];
u8 sms_vram[0x4000];
u8 sms_cram[32];
u8 sms_vdp_regs[16];
u8 sms_banks[3] = {0, 1, 2};
u8 tile_dirty[512];
u8 row_dirty[28];

u32 md_tile_cache[512][8];

u16 vdp_addr = 0;
u8 vdp_code = 0;
u8 vdp_latch = 0;
u8 vdp_first_byte = 0;
u8 vdp_status = 0;
u8 vdp_read_buffer = 0;
u8 tiles_need_dma = 0;
u8 current_scanline = 0;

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
            row |= ((u32)color << (bit * 4));
        }
        md_tile[y] = row;
    }
}

static uint8_t rb(void* userdata, uint16_t addr) {
    (void)userdata;
    if (addr < 0x0400) {
        return sms_rom_data[addr];
    } else if (addr < 0x4000) {
        return sms_rom_data[((u32)sms_banks[0] << 14) | (addr & 0x3FFF)];
    } else if (addr < 0x8000) {
        return sms_rom_data[((u32)sms_banks[1] << 14) | (addr & 0x3FFF)];
    } else if (addr < 0xC000) {
        return sms_rom_data[((u32)sms_banks[2] << 14) | (addr & 0x3FFF)];
    } else {
        return sms_ram[addr & 0x1FFF];
    }
}

static void wb(void* userdata, uint16_t addr, uint8_t val) {
    (void)userdata;
    if (addr >= 0xC000) {
        sms_ram[addr & 0x1FFF] = val;
        if (addr == 0xFFFD) sms_banks[0] = val & 0x07;
        else if (addr == 0xFFFE) sms_banks[1] = val & 0x07;
        else if (addr == 0xFFFF) sms_banks[2] = val & 0x07;
    }
}

static uint8_t port_in(z80* const z, uint8_t port) {
    if ((port & 0xC0) == 0x40) {
        if (port & 1) return (uint8_t)(z->cyc >> 2);
        return current_scanline;
    } else if ((port & 0xC0) == 0x80) {
        if (port & 1) {
            u8 st = vdp_status;
            vdp_status &= 0x1F;
            vdp_latch = 0;
            return st;
        } else {
            u8 ret = vdp_read_buffer;
            vdp_read_buffer = sms_vram[vdp_addr & 0x3FFF];
            vdp_addr = (vdp_addr + 1) & 0x3FFF;
            vdp_latch = 0;
            return ret;
        }
    } else if ((port & 0xC0) == 0xC0) {
        if (!(port & 1)) {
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
        return 0xFF;
    }
    return 0xFF;
}

static void port_out(z80* const z, uint8_t port, uint8_t val) {
    (void)z;
    if ((port & 0xC0) == 0x40) {
        MD_PSG_PORT = val;
    } else if ((port & 0xC0) == 0x80) {
        if (!(port & 1)) {
            vdp_latch = 0;
            vdp_read_buffer = val;
            if (vdp_code == 3) {
                u8 c_idx = vdp_addr & 0x1F;
                sms_cram[c_idx] = val;
                PAL_setColor(c_idx, convert_sms_color_to_md(val));
            } else {
                u16 a = vdp_addr & 0x3FFF;
                if (sms_vram[a] != val) {
                    sms_vram[a] = val;
                    if (a < 0x3800) {
                        tile_dirty[a >> 5] = 1;
                        tiles_need_dma = 1;
                    } else if (a < 0x3F00) {
                        u8 r = (a - 0x3800) >> 6;
                        if (r < 28) row_dirty[r] = 1;
                    }
                }
            }
            vdp_addr = (vdp_addr + 1) & 0x3FFF;
        } else {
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
                    if (reg == 2) {
                        u8 r;
                        for (r = 0; r < 28; r++) row_dirty[r] = 1;
                    }
                }
            }
        }
    }
}

void render_sms_sprites() {
    u16 sat_base = (sms_vdp_regs[5] & 0x7E) << 7;
    if (sat_base == 0) sat_base = 0x3F00;

    u16 pat_base = (sms_vdp_regs[6] & 0x04) ? 256 : 0;
    u8 tall_sprites = (sms_vdp_regs[1] & 0x02) ? 1 : 0;
    u8 sprite_size = tall_sprites ? SPRITE_SIZE(1, 2) : SPRITE_SIZE(1, 1);

    u16 i;
    u16 md_spr_idx = 0;

    for (i = 0; i < 64; i++) {
        u8 sy = sms_vram[(sat_base + i) & 0x3FFF];
        if (sy == 0xD0) break;

        u8 sx = sms_vram[(sat_base + 0x80 + i * 2) & 0x3FFF];
        u8 tile = sms_vram[(sat_base + 0x80 + i * 2 + 1) & 0x3FFF];

        if (tall_sprites) tile &= 0xFE;
        u16 final_tile = pat_base + tile;

        if (final_tile < 512 && sy < 224) {
            s16 pos_x = (s16)sx + 32;
            s16 pos_y = (s16)sy + 1 + 16;

            VDP_setSpriteFull(md_spr_idx, pos_x, pos_y, sprite_size,
                TILE_ATTR_FULL(PAL1, 1, FALSE, FALSE, TILE_USER_INDEX + final_tile),
                md_spr_idx + 1);
            md_spr_idx++;
        }
    }

    if (md_spr_idx > 0) {
        VDP_setSpriteLink(md_spr_idx - 1, 0);
    } else {
        VDP_setSpritePosition(0, -32, -32);
        VDP_setSpriteLink(0, 0);
    }
    VDP_updateSprites(md_spr_idx > 0 ? md_spr_idx : 1, CPU);
}

void render_sms_frame() {
    u16 i, tx, ty;

    if (tiles_need_dma) {
        u16 first = 512, last = 0;
        for (i = 0; i < 512; i++) {
            if (tile_dirty[i]) {
                decode_sms_tile_to_md(&sms_vram[i * 32], md_tile_cache[i]);
                tile_dirty[i] = 0;
                if (i < first) first = i;
                if (i > last) last = i;
            }
        }
        if (first <= last) {
            VDP_loadTileData((const u32*)md_tile_cache[first], TILE_USER_INDEX + first, (last - first) + 1, CPU);
        }
        tiles_need_dma = 0;
    }

    u16 name_base = ((sms_vdp_regs[2] >> 1) & 0x07) << 11;
    if (name_base == 0) name_base = 0x3800;

    for (ty = 0; ty < 28; ty++) {
        if (row_dirty[ty]) {
            for (tx = 0; tx < 32; tx++) {
                u16 entry_addr = (name_base + (ty * 64) + (tx * 2)) & 0x3FFF;
                u16 entry = sms_vram[entry_addr] | (sms_vram[entry_addr + 1] << 8);
                u16 tile_num = entry & 0x01FF;
                u8 hflip = (entry >> 9) & 1;
                u8 vflip = (entry >> 10) & 1;
                u8 pal = (entry >> 11) & 1;
                u8 prio = (entry >> 12) & 1;

                if (tile_num < 512) {
                    VDP_setTileMapXY(BG_A,
                        TILE_ATTR_FULL(pal ? PAL1 : PAL0, prio, vflip, hflip, TILE_USER_INDEX + tile_num),
                        tx + 4, ty + 2);
                }
            }
            row_dirty[ty] = 0;
        }
    }

    VDP_setHorizontalScroll(BG_A, (s16)sms_vdp_regs[8]);
    VDP_setVerticalScroll(BG_A, (s16)sms_vdp_regs[9]);
    render_sms_sprites();
}

int main() {
    u16 prev_joy = 0;
    u8 line_counter = 0xFF;

    VDP_setScreenWidth320();
    JOY_init();

    z80_init(&cpu);
    cpu.read_byte = rb;
    cpu.write_byte = wb;
    cpu.port_in = port_in;
    cpu.port_out = port_out;

    while (1) {
        u16 joy = JOY_readJoypad(JOY_1);
        u16 slice;

        if ((joy & BUTTON_START) && !(prev_joy & BUTTON_START)) {
            z80_gen_nmi(&cpu);
        }
        prev_joy = joy;

        // Simula as linhas visiveis (192 linhas divididas em 12 fatias de 16 linhas)
        // para disparar interrupcoes de linha (Reg 10 / IE1) usadas no pergaminho do mapa
        for (slice = 0; slice < 12; slice++) {
            current_scanline = (u8)(slice * 16);
            z80_step_n(&cpu, 3000);

            if (line_counter < 16) {
                line_counter = sms_vdp_regs[10];
                if (sms_vdp_regs[0] & 0x10) {
                    z80_gen_int(&cpu, 0xFF);
                }
            } else {
                line_counter -= 16;
            }
        }

        // Periodo de VBlank (linhas 192..261)
        current_scanline = 192;
        line_counter = sms_vdp_regs[10];
        vdp_status |= 0x80;
        if (sms_vdp_regs[1] & 0x20) {
            z80_gen_int(&cpu, 0xFF);
        }
        z80_step_n(&cpu, 9000);

        render_sms_frame();
        SYS_doVBlankProcess();
    }

    return 0;
}
