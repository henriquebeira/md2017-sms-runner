#include <genesis.h>
#include "resources.h"

int main() {
    char header_check[9];
    u16 i;

    // Inicializa tela em modo 320x224 (compatível com RedKid 2500 / Mega Drive 2017)
    VDP_setScreenWidth320();
    VDP_drawText("MEGA DRIVE 2017 - SMS LOADER", 6, 4);

    // Verifica assinatura "TMR SEGA" no offset 0x7FF0 da ROM do Alex Kidd
    for (i = 0; i < 8; i++) {
        header_check[i] = sms_rom_data[0x7FF0 + i];
    }
    header_check[8] = '\0';

    VDP_drawText("Assinatura ROM SMS:", 6, 7);
    VDP_drawText(header_check, 26, 7);

    if (strcmp(header_check, "TMR SEGA") == 0) {
        VDP_drawText("STATUS: ROM CARREGADA NA MEMORIA!", 4, 10);
        VDP_drawText("Pronto para iniciar nucleo Z80/VDP.", 4, 12);
    } else {
        VDP_drawText("STATUS: ERRO AO LER CABECALHO SMS", 4, 10);
    }

    while (1) {
        // Loop principal sincronizado com VBlank
        SYS_doVBlankProcess();
    }

    return 0;
}
