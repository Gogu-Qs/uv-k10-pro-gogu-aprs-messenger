/* SPDX-License-Identifier: Apache-2.0 */
/* Receive policy shared with the host test; included in the service so the
 * RX hot path needs no additional callbacks or persistent state. */
__attribute__((noinline)) static void accept(const APRS_Frame *f,int16_t rssi,uint32_t now)
{
    APRS_PacketInfo info;APRS_Sms sms;char ours[10];
    if(!APRS_DecodePacket(f,&info))return;
    bool personal=info.type==APRS_PACKET_MESSAGE&&APRS_SettingsAddress(&gAprsSettings,ours)&&APRS_DecodeSmsInfo(f,&info,ours,&sms);
    bool allowed=APRS_FilterAllows(&gAprsSettings,personal?APRS_PACKET_PRIVATE_MESSAGE:info.type);
    if(personal){
        if(sms.type==APRS_SMS_ACK||sms.type==APRS_SMS_REJ){
            if(APRS_StoreReceipt(&sms)){
                gUpdateDisplay=true;
                if(tx_pending&&!strcmp(sms.from,tx_peer)&&!strcmp(sms.id,tx_id)){
                    tx_pending=false;
                    if(sms.type==APRS_SMS_REJ){state=ST_REJ;send_notice(false);}
                }
            }
        }else if(allowed&&strcmp(sms.from,ours)){
            bool duplicate=APRS_StoreDuplicate(&sms);
            if(!duplicate){
                APRS_Message m={0};strcpy(m.peer,sms.from);strcpy(m.id,sms.id);strcpy(m.text,sms.text);m.unread=true;
                if(APRS_StoreAdd(APRS_INBOX,&m)){unread=true;led_start=0;beep_pending=gAprsSettings.beep;beep_due=now+350u;if(beep_pending)voice_until=beep_due;duplicate=true;gUpdateStatus=true;}
            }
            if(duplicate&&gAprsSettings.ack&&sms.id[0]&&!ack_expires&&(due(now,ack_due)||strcmp(ack_peer,sms.from)||strcmp(ack_id,sms.id))){
                strcpy(ack_peer,sms.from);strcpy(ack_id,sms.id);ack_due=now+900u;ack_expires=now+8900u;
            }
        }
    }
    if(!allowed)return;
    if(APRS_PacketLogAppend(f,APRS_LOG_STAMP,gAprsSettings.frequency_khz,rssi)&&
           (gAprsSettings.filter&APRS_PREVIEW_BIT)&&preview_idle()&&(!notice_until||failure_reason==ST_PREVIEW)){
            failure_reason=ST_PREVIEW;notice_until=now+8000u;gUpdateStatus=true;
            /* Keep the idle display awake through the eight-second deadline. */
            gBatterySaveCountdown_10ms=810u;gSchedulePowerSave=false;
            if(gAprsSettings.filter&APRS_PREVIEW_LIGHT){
                preview_light=true;BACKLIGHT_SetBrightness(gEeprom.BACKLIGHT_MAX);
            }
    }
    gUpdateDisplay=true;
}
