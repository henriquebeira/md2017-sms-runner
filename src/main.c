#include <genesis.h>

extern u8 sms_iff1;
extern u8 vdp_status;
extern u16 vdp_writes_count;

extern void akmw_init_native();
extern void akmw_frame_native();
extern void render_sms_frame();

int main() {
    char dbg[32];
    u16 frame = 0;

    VDP_setScreenWidth320();
    JOY_init();

    PAL_setColor(0, RGB3_3_3_TO_VDPCOLOR(1, 2, 5));
    PAL_setColor(15, RGB3_3_3_TO_VDPCOLOR(7, 7, 7));

    akmw_init_native();
    sms_iff1 = 1;

    while (1) {
        vdp_status |= 0x80;
        if (sms_iff1) {
            akmw_frame_native();
        }
        render_sms_frame();

        sprintf(dbg, "F:%04X VDP:%04X", frame++, vdp_writes_count);
        VDP_drawText(dbg, 2, 27);

        SYS_doVBlankProcess();
    }

    return 0;
}
