#include <genesis.h>
#include "resources.h"

#define MD_PSG_PORT (*(volatile u8*)0xC00011)

const u8 sms_to_md_channel[4] = {0, 2, 5, 7};

u16 convert_sms_color_to_md(u8 sms_color) {
    u8 r = sms_to_md_channel[(sms_color >> 0) & 0x03];
    u8 g = sms_to_md_channel[(sms_color >> 2) & 0x03];
    u8 b = sms_to_md_channel[(sms_color >> 4) & 0x03];
    return RGB3_3_3_TO_VDPCOLOR(r, g, b);
}

void test_psg_beep(u16 tone, u8 volume) {
    MD_PSG_PORT = 0x80 | (tone & 0x0F);
    MD_PSG_PORT = (tone >> 4) & 0x3F;
    MD_PSG_PORT = 0x90 | (volume & 0x0F);
}

u8 read_sms_joypad_port_dc() {
    u16 joy = JOY_readJoypad(JOY_1);
    u8 port_dc = 0xFF;

    if (joy & BUTTON_UP)    port_dc &= ~(1 << 0);
    if (joy & BUTTON_DOWN)  port_dc &= ~(1 << 1);
    if (joy & BUTTON_LEFT)  port_dc &= ~(1 << 2);
    if (joy & BUTTON_RIGHT) port_dc &= ~(1 << 3);
    if (joy & BUTTON_B)     port_dc &= ~(1 << 4);
    if (joy & BUTTON_C)     port_dc &= ~(1 << 5);

    return port_dc;
}

/**
 * CONVERSOR DE GRÁFICOS (VDP SMS -> VDP MEGA DRIVE)
 * Converte 1 tile 8x8 planar do Master System (32 bytes)
 * para 1 tile 8x8 linear do Mega Drive (8 x u32 = 32 bytes).
 */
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

            // Empacota cada pixel de 4 bits na linha de 32 bits do Mega Drive
            row |= ((u32)color << ((7 - x) * 4));
        }
        md_tile[y] = row;
    }
}

int main() {
    char buf[40];
    u32 md_tile_buffer[8];
    u16 i, x, y;
    u16 beep_timer = 0;
    u32 rom_offset = 0x10000; // Offset onde ficam sprites/tiles na ROM do Alex Kidd

    VDP_setScreenWidth320();
    JOY_init();

    // Paleta inspirada nas cores do Alex Kidd in Miracle World
    PAL_setColor(0, convert_sms_color_to_md(0x39)); // Azul céu
    PAL_setColor(1, convert_sms_color_to_md(0x00)); // Preto (contorno)
    PAL_setColor(2, convert_sms_color_to_md(0x03)); // Vermelho (roupa do Alex Kidd)
    PAL_setColor(3, convert_sms_color_to_md(0x2F)); // Pele / Amarelo claro
    PAL_setColor(4, convert_sms_color_to_md(0x0F)); // Amarelo / Ouro
    PAL_setColor(5, convert_sms_color_to_md(0x0C)); // Verde (árvores/grama)
    PAL_setColor(6, convert_sms_color_to_md(0x06)); // Marrom (pedras/terra)
    PAL_setColor(15, convert_sms_color_to_md(0x3F)); // Branco

    VDP_drawText("VDP BRIDGE: TILES DO ALEX KIDD", 5, 2);
    VDP_drawText("D-Pad Esq/Dir: Navegar na ROM", 5, 4);

    while (1) {
        u16 joy = JOY_readJoypad(JOY_1);

        // Navega pelos blocos gráficos da ROM usando Esquerda/Direita
        if (joy & BUTTON_RIGHT) {
            if (rom_offset + 0x800 < 0x20000) rom_offset += 0x200;
            test_psg_beep(0x0C0, 4);
            beep_timer = 3;
        } else if (joy & BUTTON_LEFT) {
            if (rom_offset >= 0x200) rom_offset -= 0x200;
            test_psg_beep(0x110, 4);
            beep_timer = 3;
        }

        if (beep_timer > 0) {
            beep_timer--;
            if (beep_timer == 0) test_psg_beep(0x0C0, 15);
        }

        sprintf(buf, "Offset ROM: 0x%05lX   ", rom_offset);
        VDP_drawText(buf, 5, 6);

        // Decodifica 128 tiles (16x8) diretamente da ROM do Alex Kidd e envia para a VRAM do MD
        for (i = 0; i < 128; i++) {
            decode_sms_tile_to_md(&sms_rom_data[rom_offset + (i * 32)], md_tile_buffer);
            VDP_loadTileData(md_tile_buffer, TILE_USER_INDEX + i, 1, CPU);
        }

        // Desenha os 128 tiles decodificados no centro da tela
        for (y = 0; y < 8; y++) {
            for (x = 0; x < 16; x++) {
                u16 tile_idx = TILE_USER_INDEX + (y * 16 + x);
                VDP_setTileMapXY(BG_A, TILE_ATTR_FULL(PAL0, 0, 0, 0, tile_idx), 12 + x, 10 + y);
            }
        }

        SYS_doVBlankProcess();
    }

    return 0;
}
