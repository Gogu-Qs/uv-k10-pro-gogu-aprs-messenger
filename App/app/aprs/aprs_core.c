/* SPDX-License-Identifier: Apache-2.0 */
#include "aprs_core.h"
#include <string.h>
#include "../../apps/aprsmsg/aprsmsg_frame.h"
#include "../../apps/aprsmsgrx/incoming.h"

bool APRS_NormalizeAddress(const char *input, char out[APRS_ADDRESS_MAX + 1u])
{
    return input&&out&&recipient_address(input,out);
}

void APRS_SettingsDefaults(APRS_Settings *settings)
{
    /* Stay receive/transmit safe until the operator configures a callsign.
     * Defaults are proposed, not yet bound to the radio's persistent menu. */
    memset(settings, 0, sizeof(*settings));
    settings->ack = settings->beep = true;settings->led=1;
    settings->filter = APRS_FILTER_ALL | APRS_FILTER_V2;
    settings->filter_schema = APRS_FILTER_SCHEMA;
    settings->frequency_khz = APRS_DEFAULT_FREQUENCY_KHZ;
    settings->path = APRS_PATH_DIRECT;
    settings->symbol_table = '/';
    settings->symbol_code = '[';
}

bool APRS_SettingsAddress(const APRS_Settings *settings,
                          char out[APRS_ADDRESS_MAX + 1u])
{
    if(!settings||!out||settings->ssid>15u)return false;
    uint8_t n=0;
    while(n<6u&&callsign_char(uppercase(settings->callsign[n]))){out[n]=uppercase(settings->callsign[n]);n++;}
    if(!n||settings->callsign[n])return false;
    add_ssid(out+n,settings->ssid);return true;
}

bool APRS_FilterAllows(const APRS_Settings *settings, APRS_PacketType type)
{
    return settings && settings->enabled && (unsigned)type < APRS_PACKET_TYPE_COUNT &&
           (settings->filter & APRS_FILTER_BIT(type)) != 0u;
}

static bool decode_address(const uint8_t *raw, char out[APRS_ADDRESS_MAX + 1u])
{
    uint8_t n = 0;
    bool padding = false;
    for (uint8_t i = 0; i < 6u; ++i) {
        const uint8_t byte = raw[i];
        if (byte & 1u) return false;
        const char c = (char)(byte >> 1u);
        if (c == ' ') padding = true;
        else {
            if (padding || !callsign_char(c)) return false;
            out[n++] = c;
        }
    }
    if (!n) return false;
    add_ssid(out + n, (raw[6] >> 1u) & 15u);
    return true;
}

static APRS_PacketType classify(const uint8_t *p,uint16_t n)
{
    uint8_t dti=*p;
    if(dti=='!'||dti=='='||dti=='/'||dti=='@'){
        uint8_t start=(dti=='/'||dti=='@')?8:1;
        if(n>start+18&&p[start+4]=='.'&&p[start+14]=='.'&&p[start+18]=='_')return APRS_PACKET_WEATHER;
        if(n>start+9&&p[start+9]=='_'&&p[start+4]!='.')return APRS_PACKET_WEATHER;
    }
    switch (dti) {
        case ':': return APRS_PACKET_MESSAGE;
        case '!': case '=': case '/': case '@': return APRS_PACKET_POSITION;
        case '\'': case 0x60: case 0x1c: case 0x1d: return APRS_PACKET_MICE;
        case '$': return n>=5&&!memcmp(p+1,"ULTW",4)?APRS_PACKET_WEATHER:APRS_PACKET_NMEA;
        case '>': return APRS_PACKET_STATUS;
        case '_': return APRS_PACKET_WEATHER;
        case 'T': return APRS_PACKET_TELEMETRY;
        case ';': return APRS_PACKET_OBJECT;
        case ')': return APRS_PACKET_ITEM;
        case '?': return APRS_PACKET_QUERY;
        case '<': return APRS_PACKET_CAPABILITIES;
        default: return APRS_PACKET_OTHER;
    }
}

bool APRS_DecodePacket(const APRS_Frame *frame, APRS_PacketInfo *info)
{
    if (!frame || !info || frame->length < 19u ||
        frame->length > APRS_FRAME_MAX) return false;

    const uint8_t *f = frame->bytes;
    const uint16_t end = frame->length - 2u; /* exclude FCS */
    uint16_t crc = 0xffffu;
    for (uint16_t i = 0; i < frame->length; ++i)
        crc = ax25_crc_byte(crc, f[i]);
    if (crc != 0xf0b8u) return false;

    memset(info,0,sizeof(*info));
    uint16_t pos = 0;
    for (uint8_t count = 0; count < 10u; ++count) {
        if (pos + 7u > end) return false;
        char hop[APRS_ADDRESS_MAX + 1u];
        char *address = count == 0u ? info->destination :
                        count == 1u ? info->from : hop;
        if (!decode_address(f + pos, address)) return false;
        const bool last = (f[pos + 6u] & 1u) != 0;
        pos += 7u;
        if (!last) continue;
        if (!count || pos + 3u > end ||
            f[pos] != 0x03u || f[pos + 1u] != 0xf0u) return false;
        pos += 2u;
        info->info_offset = pos;
        info->info_length = end - pos;
        info->third_party = f[pos] == '}';
        if (info->third_party) {
            /* Determine the inner DTI without discarding the outer RF source.
             * APRS_DecodeSms uses the logical inner sender for addressed SMS. */
            uint16_t separator = pos + 1u;
            while (separator < end && f[separator] != ':') ++separator;
            if (separator + 1u < end)
                info->type = classify(f+separator+1u,end-separator-1u);
        } else {
            info->type = classify(f+pos,end-pos);
        }
        return true;
    }
    return false;
}

/* Resolve the logical sender and its information field once for SMS and
 * read screens. Keep the original outer frame intact in the log. */
const uint8_t *APRS_DecodeSource(const APRS_Frame *frame,const APRS_PacketInfo *info,char *from)
{
    const uint8_t *p=frame->bytes+info->info_offset,*end=p+info->info_length;
    if(!info->third_party){strcpy(from,info->from);return p;}
    char raw[10];uint8_t n=0;p++;
    while(p<end&&*p!='>'){if(n==9)return NULL;raw[n++]=*p++;}
    raw[n]=0;
    if(p==end||!APRS_NormalizeAddress(raw,from))return NULL;
    while(p<end&&*p!=':')p++;
    return p<end?p+1:NULL;
}
bool APRS_DecodeSmsInfo(const APRS_Frame *frame,const APRS_PacketInfo *info,const char *ours,APRS_Sms *sms)
{
    if(info->type!=APRS_PACKET_MESSAGE)return false;
    const uint8_t *end=frame->bytes+info->info_offset+info->info_length;
    memset(sms,0,sizeof(*sms));
    const uint8_t *p=APRS_DecodeSource(frame,info,sms->from);
    if(!p)return false;
    if(end-p<12||p[0]!=':'||p[10]!=':')return false;
    for(uint8_t i=1;i<=9;i++)if(uppercase((char)p[i])!=(*ours?*ours++:' '))return false;
    p+=11;
    while(end>p&&end[-1]==' ')end--;
    if(end-p>3){
        bool ack=!memcmp(p,"ack",3),rej=!memcmp(p,"rej",3);
        if((ack||rej)&&incoming_id(p+3,end,sms->id)){
            sms->type=ack?APRS_SMS_ACK:APRS_SMS_REJ;return true;
        }
        sms->id[0]=0;
    }
    uint8_t n=0;
    while(p<end&&*p!='{'){
        if(n==APRS_MESSAGE_MAX)return false;
        sms->text[n++]=*p>=' '&&*p<='~'?*p:'?';p++;
    }
    if(!n)return false;
    if(p<end&&!incoming_id(p+1,end,sms->id))sms->id[0]=0;
    sms->type=APRS_SMS_TEXT;return true;
}

bool APRS_DecodeSms(const APRS_Frame *frame,const char *own_callsign,APRS_Sms *sms)
{
    APRS_PacketInfo info;char ours[APRS_ADDRESS_MAX+1u];
    return sms&&APRS_NormalizeAddress(own_callsign,ours)&&APRS_DecodePacket(frame,&info)&&APRS_DecodeSmsInfo(frame,&info,ours,sms);
}

bool APRS_MatchesReceipt(const APRS_Sms *sms, const char *recipient,
                         const char *id)
{
    char address[APRS_ADDRESS_MAX + 1u];
    return sms && (sms->type == APRS_SMS_ACK || sms->type == APRS_SMS_REJ) &&
           id && *id && APRS_NormalizeAddress(recipient, address) &&
           same_text(sms->from, address) && same_text(sms->id, id);
}

bool APRS_BuildSms(APRS_Frame *frame, const char *source, APRS_Path path,
                   const char *to, const char *text, const char *id)
{
    char call[APRS_ADDRESS_MAX + 1u];
    if (!frame) return false;
    frame->length = 0;
    if (!text || !to ||
        (unsigned)path > (unsigned)APRS_PATH_ARISS ||
        !APRS_NormalizeAddress(source, call)) return false;
    uint8_t ssid = 0;
    char *suffix = strchr(call, '-');
    if (suffix) {
        *suffix++ = '\0';
        while (*suffix) ssid = (uint8_t)(ssid * 10u + *suffix++ - '0');
    }
    frame->length = message_frame_valid_source(frame->bytes, call,
                                   (uint8_t)((path << 4u) | ssid),
                                   to, text, id);
    return frame->length != 0u;
}

bool APRS_BuildAck(APRS_Frame *frame, const char *source, APRS_Path path,
                   const char *to, const char *id)
{
    if (!frame) return false;
    frame->length = 0;
    if (!id || !*id) return false;
    char text[3u + APRS_ID_MAX + 1u] = "ack";
    uint8_t n = 0;
    for (; id[n]; ++n) {
        if (n == APRS_ID_MAX || !callsign_char(uppercase(id[n]))) return false;
        text[n + 3u] = id[n];
    }
    return APRS_BuildSms(frame, source, path, to, text, NULL);
}

__attribute__((noinline)) bool APRS_PositionValid(const APRS_Settings *s)
{
    if (!s->position_valid || s->hemisphere > 3u) return false;
    const uint8_t *d = s->position;
    for (uint8_t i = 0; i < APRS_POSITION_DIGITS; ++i)
        if (d[i] > 9u) return false;
    const uint8_t lat = d[0] * 10u + d[1], lat_min = d[2] * 10u + d[3];
    const uint16_t lon = d[6] * 100u + d[7] * 10u + d[8];
    const uint8_t lon_min = d[9] * 10u + d[10];
    return lat <= 90u && lon <= 180u && lat_min < 60u && lon_min < 60u &&
           (lat != 90u || !(lat_min | d[4] | d[5])) &&
           (lon != 180u || !(lon_min | d[11] | d[12]));
}

/* Round microdegrees to hundredths of minutes before splitting degrees.
 * Factor 3/500 avoids overflow at 180 degrees and carries 59.995 correctly. */
static void gps_digits(uint8_t *end, unsigned count, int32_t micro)
{
    uint32_t units = ((uint32_t)(micro < 0 ? -micro : micro) * 3u + 250u) / 500u;
    uint32_t digits = units + units / 6000u * 4000u;
    while (count--) { *--end = digits % 10u; digits /= 10u; }
}
bool APRS_SetGpsPosition(APRS_Settings *s,int32_t lat,int32_t lon)
{
    if (lat < -90000000 || lat > 90000000 || lon < -180000000 || lon > 180000000)
        return false;
    gps_digits(s->position+6,6,lat);
    gps_digits(s->position+13,7,lon);
    s->hemisphere = (lat < 0) | ((lon < 0) << 1);
    s->position_valid = true;
    return true;
}

static uint8_t *put_coordinate(uint8_t *p, const uint8_t *digits,
                               uint8_t n, char hemisphere)
{
    for (uint8_t i = 0; i < n; ++i) {
        if (i == n - 2u) *p++ = '.';
        *p++ = (uint8_t)('0' + digits[i]);
    }
    *p++ = (uint8_t)hemisphere;
    return p;
}

bool APRS_BuildBeacon(APRS_Frame *frame, const APRS_Settings *s)
{
    if (!frame) return false;
    frame->length = 0;
    char address[APRS_ADDRESS_MAX + 1u];
    if (!s || !s->enabled || !APRS_SettingsAddress(s, address) || !APRS_PositionValid(s) ||
        (unsigned)s->path > (unsigned)APRS_PATH_ARISS ||
        !(s->symbol_table == '/' || s->symbol_table == '\\' ||
          callsign_char(s->symbol_table)) ||
        s->symbol_code < '!' || s->symbol_code > '~') return false;
    uint8_t comment_len = 0;
    while (comment_len <= APRS_BEACON_COMMENT_MAX && s->comment[comment_len]) {
        if (s->comment[comment_len] < ' ' || s->comment[comment_len] > '~') return false;
        ++comment_len;
    }
    if (comment_len > APRS_BEACON_COMMENT_MAX) return false;
    char *suffix = strchr(address, '-');
    if (suffix) *suffix = 0;
    uint8_t *p = ax25_ui_header(frame->bytes, address, (uint8_t)((s->path << 4u) | s->ssid));
    *p++ = '='; /* position without timestamp; messaging capable */
    p = put_coordinate(p, s->position, 6u, (s->hemisphere & 1u) ? 'S' : 'N');
    *p++ = (uint8_t)s->symbol_table;
    p = put_coordinate(p, s->position + 6u, 7u, (s->hemisphere & 2u) ? 'W' : 'E');
    *p++ = (uint8_t)s->symbol_code;
    memcpy(p, s->comment, comment_len);
    p += comment_len;
    frame->length = ax25_finish(frame->bytes, p);
    return true;
}
