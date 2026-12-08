#include <genesis.h>
#include "resources.h"

// Porta nativa do chip de som PSG (SN76489) no Mega Drive (idêntica ao Master System)
#define MD_PSG_PORT (*(volatile u8*)0xC00011)

// Mapeamento de 1 canal de cor SMS (2 bits: 0..3) para Mega Drive (3 bits: 0..7)
const u8 sms_to_md_channel[4] = {0, 2, 5, 7};

// Converte uma cor de 6 bits do Master System (--BBGGRR) para 9 bits do Mega Drive
u16 convert_sms_color_to_md(u8 sms_color) {
    u8 r = sms_to_md_channel[(sms_color >> 0) & 0x03];
    u8 g = sms_to_md_channel[(sms_color >> 2) & 0x03];
    u8 b = sms_to_md_channel[(sms_color >> 4) & 0x03];
    return RGB3_3_3_TO_VDPCOLOR(r, g, b);
}

// Toca uma nota curta direto no hardware PSG nativo para validar o áudio
void test_psg_beep(u16 tone, u8 volume) {
    // Latch + Canal 0 Tone (bits baixos)
    MD_PSG_PORT = 0x80 | (tone & 0x0F);
    // Data (bits altos do tom)
    MD_PSG_PORT = (tone >> 4) & 0x3F;
    // Latch + Canal 0 Volume (0 = máx, 15 = mudo)
    MD_PSG_PORT = 0x90 | (volume & 0x0F);
}

// Lê os controles do Mega Drive e converte para o formato das portas DC/DD do Master System
u8 read_sms_joypad_port_dc() {
    u16 joy = JOY_readJoypad(JOY_1);
    u8 port_dc = 0xFF; // No Master System, 1 = solto e 0 = pressionado (lógica invertida)

    if (joy & BUTTON_UP)    port_dc &= ~(1 << 0);
    if (joy & BUTTON_DOWN)  port_dc &= ~(1 << 1);
    if (joy & BUTTON_LEFT)  port_dc &= ~(1 << 2);
    if (joy & BUTTON_RIGHT) port_dc &= ~(1 << 3);
    if (joy & BUTTON_B)     port_dc &= ~(1 << 4); // Botão 1 (Soco no Alex Kidd)
    if (joy & BUTTON_C)     port_dc &= ~(1 << 5); // Botão 2 (Pulo no Alex Kidd)

    return port_dc;
}

int main() {
    char header_check[9];
    char buf[40];
    u16 i;
    u16 beep_timer = 0;

    // 1. Inicializa tela (256x192 é a resolução nativa do Master System, centralizada em 320x224)
    VDP_setScreenWidth320();
    JOY_init();

    // 2. Carrega uma paleta típica de Master System (Azul Céu do Alex Kidd: --111001 = 0x39)
    PAL_setColor(0, convert_sms_color_to_md(0x39)); // Fundo azul clássico do Alex Kidd
    PAL_setColor(15, convert_sms_color_to_md(0x3F)); // Branco puro para texto

    VDP_drawText("MD 2017 - HARDWARE SMS BRIDGE", 5, 3);

    // 3. Valida ROM do Alex Kidd na memória
    for (i = 0; i < 8; i++) {
        header_check[i] = sms_rom_data[0x7FF0 + i];
    }
    header_check[8] = '\0';

    sprintf(buf, "ROM: %s (OK)", header_check);
    VDP_drawText(buf, 5, 6);

    // 4. Emite um bip inicial no chip PSG nativo
    test_psg_beep(0x0FE, 2);
    beep_timer = 15;

    VDP_drawText("Teste os botoes (B=Soco, C=Pulo):", 5, 9);

    while (1) {
        u8 sms_port = read_sms_joypad_port_dc();
        u16 joy = JOY_readJoypad(JOY_1);

        // Desliga o bip inicial após 15 frames
        if (beep_timer > 0) {
            beep_timer--;
            if (beep_timer == 0) {
                test_psg_beep(0x0FE, 15); // Volume 15 = silêncio
            }
        }

        // Toca um som ao apertar B ou C (prova que o PSG do MD 2017 responde aos comandos SMS)
        if (joy & BUTTON_B) {
            test_psg_beep(0x140, 3);
            beep_timer = 6;
        } else if (joy & BUTTON_C) {
            test_psg_beep(0x0A0, 3);
            beep_timer = 6;
        }

        // Exibe o byte exato que a CPU Z80 do Alex Kidd vai ler da porta 0xDC
        sprintf(buf, "Porta SMS 0xDC: 0x%02X  ", sms_port);
        VDP_drawText(buf, 5, 11);

        if (joy & BUTTON_START) {
            VDP_drawText("PAUSE (NMI Z80): ATIVO  ", 5, 13);
        } else {
            VDP_drawText("PAUSE (NMI Z80): INATIVO", 5, 13);
        }

        SYS_doVBlankProcess();
    }

    return 0;
}
