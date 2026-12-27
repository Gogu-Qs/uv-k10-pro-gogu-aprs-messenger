/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "app/aprs/aprs_core.h"
#define APRS_K10_HOST 1
#include "app/aprs.c"

/* Model a newly installed MultiBoot firmware before its asset upload
 * completes: production FW_ASSETS_Read returns zeros in this state. The
 * decoder must still initialize correctly and decode later samples. */
#ifdef ENABLE_FEAT_F4HWN_FW_ASSETS
void FW_ASSETS_Read(const void *src, void *dst, uint32_t len)
{
    (void)src;
    memset(dst, 0, len);
}
#endif

int main(void)
{
    aprs_demod_init();
    unsigned count = 0, addressed = 0, positions = 0, statuses = 0, third = 0;
    uint8_t bytes[2];
    while (fread(bytes, sizeof(bytes), 1u, stdin) == 1u) {
        aprs_push((uint16_t)bytes[0] | (uint16_t)bytes[1] << 8u);
        APRS_Frame frame;
        if (APRS_K10Frame(&frame)) { aprs_demod_init();
            APRS_PacketInfo packet;
            APRS_Sms sms;
            assert(APRS_DecodePacket(&frame, &packet));
            ++count;
            if (packet.type == APRS_PACKET_POSITION) ++positions;
            if (packet.type == APRS_PACKET_STATUS) ++statuses;
            if (packet.third_party) ++third;
            if (APRS_DecodeSms(&frame, "TA2XYZ-3", &sms)) {
                ++addressed;
                assert(sms.type == APRS_SMS_TEXT);
                if (packet.third_party) assert(!strcmp(sms.from, "TA3DEF-4"));
            }
        }
    }
    assert(count == 5u && addressed == 2u && positions == 1u && statuses == 1u &&
           third == 1u && s_head == s_tail);
    printf("PASS: 5 distinct frames, 2 addressed SMS (direct + iGate), position/status, rejects bad FCS\n");
    return 0;
}
