# Quansheng UV-K5 driver (c) 2023 Jacek Lipkowski <sq5bpf@lipkowski.org>
# Adapted For UV-K5 EGZUMER custom software By EGZUMER, JOC2
# Re-Adapted For UV-K5 EGZUMER/F4HWN custom software By JOC2
# Re-Adapted For UV-K1 & UV-K5 V3 F4HWN custom software By F4HWN
# Adapted For UV-K10 Pro Gogu Aprs 0.1.3 firmware By F4HWN
#
#
# based on template.py Copyright 2012 Dan Smith <dsmith@danplanet.com>
#
#
# This is an experimental driver for the UV-K10 Pro running Gogu Aprs 0.1.3
# It is based on my reverse engineering effort described here:
# https://github.com/sq5bpf/uvk5-reverse-engineering
#
# Warning: this driver is experimental, it may brick your radio,
# eat your lunch and mess up your configuration.
#
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

import webbrowser
import os

import struct
import logging
import wx



from chirp import chirp_common, directory, bitwise, memmap, errors, util
from chirp.settings import RadioSetting, RadioSettingGroup, \
    RadioSettingValueBoolean, RadioSettingValueList, RadioSettingValueMap, \
    RadioSettingValueInteger, RadioSettingValueString, \
    RadioSettings, InvalidValueError

LOG = logging.getLogger(__name__)

# Show the obfuscated version of commands. Not needed normally, but
# might be useful for someone who is debugging a similar radio
DEBUG_SHOW_OBFUSCATED_COMMANDS = False

# Show the memory being written/received. Not needed normally, because
# this is the same information as in the packet hexdumps, but
# might be useful for someone debugging some obscure memory issue
DEBUG_SHOW_MEMORY_ACTIONS = False

# TODO: remove the driver version when it's in mainline chirp
DRIVER_VERSION = "Quansheng UV-K10 Pro driver ver: Gogu Aprs 0.1.3 (scan list fix)"
FIRMWARE_VERSION_UPDATE = "https://github.com/armel/uv-k10pro-firmware-custom/releases"

K10_HARDWARE_MODEL = 2
K10_HELLO_MODEL_OFFSET = 22

CHAINE_F4HWN = "https://www.youtube.com/@f4hwn"

VALEUR_COMPILER = "ENABLE"

MEM_FORMAT = """
// --------------------

#seekto 0x000000;
struct {
  ul32 freq;
  ul32 offset;

// 0x08
  u8 rxcode;
  u8 txcode;

// 0x0A
  u8 txcodeflag:4,
  rxcodeflag:4;

// 0x0B
  u8 modulation:4,
  offsetDir:4;

// 0x0C
  u8 __UNUSED01:1,
  txLock:1,
  busyChLockout:1,
  txpower:3,
  bandwidth:1,
  freq_reverse:1;

  // 0x0D
  u8 __UNUSED02:4,
  dtmf_pttid:3,
  dtmf_decode:1;

  // 0x0E
  u8 step;
  u8 scramble;

} channel[1024];

// --------------------

#seekto 0x004000;
struct {
char name[16];
} channelname[1024];


// --------------------

#seekto 0x008000;
struct {
  u8 exclude:1,
     __UNUSED04:2,
     compander:2,
     band:3;
  u8 scanlist;
} ch_attr[1031];

// --------------------

#seekto 0x00880E;
struct {
    char name[4];
} listname[24];

// --------------------

#seekto 0x009000;
struct {
  ul32 freq;
  ul32 offset;

// 0x08
  u8 rxcode;
  u8 txcode;

// 0x0A
  u8 txcodeflag:4,
  rxcodeflag:4;

// 0x0B
  u8 modulation:4,
  offsetDir:4;

// 0x0C
  u8 __UNUSED05:1,
  txLock:1,
  busyChLockout:1,
  txpower:3,
  bandwidth:1,
  freq_reverse:1;

  // 0x0D
  u8 __UNUSED06:4,
  dtmf_pttid:3,
  dtmf_decode:1;

  // 0x0E
  u8 step;
  u8 scramble;

} vfo_channel[14];

// --------------------

#seekto 0x00A000;
u8 set_rxa_am:4,
   set_rxa_fm:4;
u8 squelch;
u8 max_talk_time;
u8 noaa_autoscan;
u8 __UNUSED08:2,
   set_key:4,
   set_menu_lock:1,
   key_lock:1;
u8 vox_switch;
u8 vox_level;
u8 mic_gain;

// --------------------

#seekto 0x00A008;
u8 backlight_min:4,
   backlight_max:4;

u8 channel_display_mode;
u8 crossband;
u8 battery_save;
u8 dual_watch;
u8 backlight_time;
u8 __UNUSED09:5,
   set_nfm:2,
   ste:1;
u8 current_state;

// --------------------

#seekto 0x00A010;
ul16 ScreenChannel_A;
ul16 MrChannel_A;
ul16 FreqChannel_A;
ul16 ScreenChannel_B;
ul16 MrChannel_B;
ul16 FreqChannel_B;
ul16 NoaaChannel_A;
ul16 NoaaChannel_B;

// --------------------

#seekto 0x00A028;
ul16 fmfreq[48];

// --------------------

#seekto 0x00A0A8;
u8 keyM_longpress_action:7,
   button_beep:1;

u8 key1_shortpress_action;
u8 key1_longpress_action;
u8 key2_shortpress_action;
u8 key2_longpress_action;
u8 scan_resume_mode;
u8 auto_keypad_lock;
u8 power_on_dispmode;
ul32 password;

// --------------------

#seekto 0x00A0B8;
u8 voice;
i8 dbm_corr[7];

// --------------------

#seekto 0x00A0C0;
u8 set_rxg;
u8 roger_beep;
u8 rp_ste;
u8 TX_VFO;
u8 Battery_type;

// --------------------

#seekto 0x00A0C8;
char logo_line1[16];
char logo_line2[16];

// --------------------

#seekto 0x00A0E8;
struct {
    u8 side_tone;
    char separate_code;
    char group_call_code;
    u8 decode_response;
    u8 auto_reset_time;
    u8 preload_time;
    u8 first_code_persist_time;
    u8 hash_persist_time;
    u8 code_persist_time;
    u8 code_interval_time;
    u8 permit_remote_kill;

    #seekto 0x00A0F8;
    char local_code[3];
    #seek 5;
    char kill_code[5];
    #seek 3;
    char revive_code[5];
    #seek 3;
    char up_code[16];
    char down_code[16];
} dtmf;

// --------------------

#seekto 0x00A130;

struct {
    u8 slPriorEnab:1,
       slDef:7;

    ul16 slPriorCh1;
    ul16 slPriorCh2;
    ul16 call_channel;

    u8 __UNUSED10;
} sl;

// --------------------

#seekto 0x00A150;
u8 int_flock;
u8 int_350tx_unsused;
u8 int_KILLED;
u8 int_200tx_unsused;
u8 int_500tx_unsused;
u8 int_350en;
u8 int_scren;

u8  backlight_on_TX_RX:2,
    __UNUSED_AM_FIX:1,
    mic_bar:1,
    battery_text:2,
    live_DTMF_decoder:1,
    __UNUSED11:1;

// --------------------

#seekto 0x00A158;
u8 __UNUSED_A158;
u8 __UNUSED_A159;

u8 __UNUSED13:6,
    set_lck:2;
u8 set_fnt;

u8 set_off_tmr:7,
set_tmr:1;

u8 set_gui:1,
set_met:1,
__UNUSED15:1,
set_inv:1,
set_contrast:4;

u8 set_tot:4,
set_eot:4;

u8 set_pwr:4,
   set_sav:2,
   set_scn:1,
   set_ptt:1;

#seekto 0x00A160;
struct {
    char version[16];
} version;

// --------------------

#seekto 0x00A170;
struct {
    u8 mask[3];
    char signature[3];
    u8 version;
    u8 reserved;
} scanmix;

// UV-K10 Pro blue side key (F3)
#seekto 0x00A180;
u8 key3_shortpress_action;
u8 key3_longpress_action;

// UV-K10 Pro RGB backlight: R, G, B, format marker 0xA5
#seekto 0x00A182;
u8 rgb_red;
u8 rgb_green;
u8 rgb_blue;
u8 rgb_magic;

// UV-K10 Pro GNSS: enabled, timezone index, DST, format marker 0x5B
#seekto 0x00A186;
u8 gps_enabled;
u8 gps_timezone;
u8 gps_dst;
u8 gps_magic;

// UV-K10 Pro physical-key mapping profile: 0 = K1, 1 = K10
#seekto 0x00A18A;
u8 keypad_map;

// Physical flash 0x00A18B..0x00A18D stores the radio-local BatCal ADC
// divisor (little-endian u16) and its 0xBC marker.  The firmware deliberately
// leaves that record outside this EEPROM compatibility view so CHIRP and
// AirCopy cannot transfer it to another radio.  Do not declare it here:
// reads return 0xFF and writes are ignored.

// Resident APRS options: packed flags (bit 0 AprsRx, bit 1 AprsAk, bit 2
// AprsBn) and format marker 0xA8 (0xA7: legacy AprsRx-only record). Mapped
// on its own by the firmware EEPROM view (v7.1.0 and later); older firmware
// reads 0xFF there.
#seekto 0x00A18E;
u8 aprs_options;
u8 aprs_magic;

// MyCall station callsign (Radio menu MyCall, also edited by APRS Edit and
// CW Mem Edit): up to 10 characters, A-Z, 0-9 and '/', NUL-padded; erased
// (0xFF) or empty means no callsign. Mapped with the APRS record by the
// firmware EEPROM view (v7.1.0 and later); older firmware reads 0xFF there.
#seekto 0x00A190;
char my_call[10];

// RfLog (Radio menu): RX/TX logging on (1) or off, then format marker 0xC1;
// off while the marker is missing (the default). Mapped with MyCall by the
// firmware EEPROM view (firmware with RfLog); older firmware reads 0xFF.
#seekto 0x00A19A;
u8 rf_log;
u8 rf_log_magic;
u8 clock_mode; // A19C: C0 time, C1 date+time, C2 off

// --------------------

struct {
    struct {
        #seekto 0x00B000;
        u8 openRssiThr[10];
        #seekto 0x00B010;
        u8 closeRssiThr[10];
        #seekto 0x00B020;
        u8 openNoiseThr[10];
        #seekto 0x00B030;
        u8 closeNoiseThr[10];
        #seekto 0x00B040;
        u8 closeGlitchThr[10];
        #seekto 0x00B050;
        u8 openGlitchThr[10];
    } sqlBand4_7;

    struct {
        #seekto 0x00B060;
        u8 openRssiThr[10];
        #seekto 0x00B070;
        u8 closeRssiThr[10];
        #seekto 0x00B080;
        u8 openNoiseThr[10];
        #seekto 0x00B090;
        u8 closeNoiseThr[10];
        #seekto 0x00B0A0;
        u8 closeGlitchThr[10];
        #seekto 0x00B0B0;
        u8 openGlitchThr[10];
    } sqlBand1_3;

    #seekto 0x00B0C0;
    struct {
        ul16 level1;
        ul16 level2;
        ul16 level4;
        ul16 level6;
    } rssiLevelsBands3_7;

    struct {
        ul16 level1;
        ul16 level2;
        ul16 level4;
        ul16 level6;
    } rssiLevelsBands1_2;

    struct {
        struct {
            u8 lower;
            u8 center;
            u8 upper;
        } low;
        struct {
            u8 lower;
            u8 center;
            u8 upper;
        } mid;
        struct {
            u8 lower;
            u8 center;
            u8 upper;
        } hi;
        #seek 7;
    } txp[7];

    #seekto 0x00B140;
    ul16 batLvl[6];

    #seekto 0x00B150;
    ul16 vox1Thr[10];

    #seekto 0x00B168;
    ul16 vox0Thr[10];

    #seekto 0x00B180;
    u8 micLevel[5];

    #seekto 0x00B188;
    il16 xtalFreqLow;

    #seekto 0x00B18E;
    u8 volumeGain;
    u8 dacGain;
} cal;

"""
# F4HWN parameter
FM_CHANNELS_MAX = 48
MR_CHANNELS_MAX = 1024
MR_CHANNELS_LIST = 25
SCAN_LIST_MODE_ALL = MR_CHANNELS_LIST
SCAN_LIST_MODE_MIX = MR_CHANNELS_LIST + 1
SCAN_LIST_MIX_MASK_ALL = (1 << (MR_CHANNELS_LIST - 1)) - 1

# flags1
FLAGS1_OFFSET_NONE = 0b00
FLAGS1_OFFSET_MINUS = 0b10
FLAGS1_OFFSET_PLUS = 0b01

POWER_HIGH = 0b111
POWER_MEDIUM = 0b110
POWER_LOW5 = 0b101
POWER_LOW4 = 0b100
POWER_LOW3 = 0b011
POWER_LOW2 = 0b010
POWER_LOW1 = 0b001
POWER_USER = 0b000

# SET_LOW_POWER f4hwn
SET_LOW_LIST = [ "< 20mW", "125mW", "250mW", "500mW", "1W", "5W", "9W"]

# SET_PTT f4hwn
SET_PTT_LIST = ["CLASSIC", "ONEPUSH"]

# SET_SCN f4hwn
SET_SCN_LIST = ["NORMAL", "FAST"]

# SET_SAV f4hwn
SET_SAV_LIST = ["OFF", "LOGO", "LOGO+", "MATRIX"]

# SET_TOT and SET_EOT f4hwn
SET_TOT_EOT_LIST = ["OFF", "SOUND", "VISUAL", "ALL"]

# SET_OFF_ON f4hwn
SET_OFF_ON_LIST = ["OFF", "ON"]

# SET_lck f4hwn
SET_LCK_LIST = ["KEYS", "KEYS + PTT"]

# SET_MET SET_GUI f4hwn
SET_MET_LIST = ["TINY", "CLASSIC"]

# SET_FNT f4hwn
SET_FNT_LIST = [
    "NORMAL / TERMINUS",
    "NORMAL / ALT",
    "NORMAL / 7 SEGMENT",
    "NORMAL / ORIGINAL",
    "CAPS / TERMINUS",
    "CAPS / ALT",
    "CAPS / 7 SEGMENT",
    "CAPS / ORIGINAL",
    "BLOCK / TERMINUS",
    "BLOCK / ALT",
    "BLOCK / 7 SEGMENT",
    "BLOCK / ORIGINAL",
]

# dtmf_flags
PTTID_LIST = ["OFF", "UP CODE", "DOWN CODE", "UP+DOWN CODE", "APOLLO QUINDAR"]

# power
K10_POWER_LEVELS = [chirp_common.PowerLevel("USER = < 20mW to 9W", watts=0.000),
                     chirp_common.PowerLevel("LOW 1 = < 20mW", watts=0.020),
                     chirp_common.PowerLevel("LOW 2 = 125mW", watts=0.125),
                     chirp_common.PowerLevel("LOW 3 = 250mW", watts=0.250),
                     chirp_common.PowerLevel("LOW 4 = 500mW", watts=0.500),
                     chirp_common.PowerLevel("LOW 5 = 1W", watts=1.00),
                     chirp_common.PowerLevel("MID = 5W",  watts=5.00),
                     chirp_common.PowerLevel("HIGH = 9W", watts=9.00),
                     ]

# compander
COMPANDER_LIST = ["OFF", "TX", "RX", "TX/RX"]

# rx mode
RXMODE_LIST = ["MAIN ONLY", "DUAL RX RESPOND", "CROSS BAND", "MAIN TX DUAL RX"]

# channel display mode
CHANNELDISP_LIST = ["Frequency (FREQ)", "CHANNEL NUMBER", "NAME", "Name + Frequency (NAME + FREQ)"]

# TalkTime
TALK_TIME_LIST = ["N/U", "N/U", "N/U", "N/U", "N/U", "30 sec", "35 sec", "40 sec", "45 sec", "50 sec", "55 sec",
                  "1 min", "1 min : 5 sec", "1 min : 10 sec", "1 min : 15 sec", "1 min : 20 sec", "1 min : 25 sec", "1 min : 30 sec", "1 min : 35 sec", "1 min : 40 sec", "1 min : 45 sec", "1 min : 50 sec", "1 min : 55 sec",
                  "2 min", "2 min : 5 sec", "2 min : 10 sec", "2 min : 15 sec", "2 min : 20 sec", "2 min : 25 sec", "2 min : 30 sec", "2 min : 35 sec", "2 min : 40 sec", "2 min : 45 sec", "2 min : 50 sec", "2 min : 55 sec",
                  "3 min", "3 min : 5 sec", "3 min : 10 sec", "3 min : 15 sec", "3 min : 20 sec", "3 min : 25 sec", "3 min : 30 sec", "3 min : 35 sec", "3 min : 40 sec", "3 min : 45 sec", "3 min : 50 sec", "3 min : 55 sec",
                  "4 min", "4 min : 5 sec", "4 min : 10 sec", "4 min : 15 sec", "4 min : 20 sec", "4 min : 25 sec", "4 min : 30 sec", "4 min : 35 sec", "4 min : 40 sec", "4 min : 45 sec", "4 min : 50 sec", "4 min : 55 sec",
                  "5 min", "5 min : 5 sec", "5 min : 10 sec", "5 min : 15 sec", "5 min : 20 sec", "5 min : 25 sec", "5 min : 30 sec", "5 min : 35 sec", "5 min : 40 sec", "5 min : 45 sec", "5 min : 50 sec", "5 min : 55 sec",
                  "6 min", "6 min : 5 sec", "6 min : 10 sec", "6 min : 15 sec", "6 min : 20 sec", "6 min : 25 sec", "6 min : 30 sec", "6 min : 35 sec", "6 min : 40 sec", "6 min : 45 sec", "6 min : 50 sec", "6 min : 55 sec",
                  "7 min", "7 min : 5 sec", "7 min : 10 sec", "7 min : 15 sec", "7 min : 20 sec", "7 min : 25 sec", "7 min : 30 sec", "7 min : 35 sec", "7 min : 40 sec", "7 min : 45 sec", "7 min : 50 sec", "7 min : 55 sec",
                  "8 min", "8 min : 5 sec", "8 min : 10 sec", "8 min : 15 sec", "8 min : 20 sec", "8 min : 25 sec", "8 min : 30 sec", "8 min : 35 sec", "8 min : 40 sec", "8 min : 45 sec", "8 min : 50 sec", "8 min : 55 sec",
                  "9 min", "9 min : 5 sec", "9 min : 10 sec", "9 min : 15 sec", "9 min : 20 sec", "9 min : 25 sec", "9 min : 30 sec", "9 min : 35 sec", "9 min : 40 sec", "9 min : 45 sec", "9 min : 50 sec", "9 min : 55 sec",
                  "10 min", "10 min : 5 sec", "10 min : 10 sec", "10 min : 15 sec", "10 min : 20 sec", "10 min : 25 sec", "10 min : 30 sec", "10 min : 35 sec", "10 min : 40 sec", "10 min : 45 sec", "10 min : 50 sec", "10 min : 55 sec",
                  "11 min", "11 min : 5 sec", "11 min : 10 sec", "11 min : 15 sec", "11 min : 20 sec", "11 min : 25 sec", "11 min : 30 sec", "11 min : 35 sec", "11 min : 40 sec", "11 min : 45 sec", "11 min : 50 sec", "11 min : 55 sec",
                  "12 min", "12 min : 5 sec", "12 min : 10 sec", "12 min : 15 sec", "12 min : 20 sec", "12 min : 25 sec", "12 min : 30 sec", "12 min : 35 sec", "12 min : 40 sec", "12 min : 45 sec", "12 min : 50 sec", "12 min : 55 sec",
                  "13 min", "13 min : 5 sec", "13 min : 10 sec", "13 min : 15 sec", "13 min : 20 sec", "13 min : 25 sec", "13 min : 30 sec", "13 min : 35 sec", "13 min : 40 sec", "13 min : 45 sec", "13 min : 50 sec", "13 min : 55 sec",
                  "14 min", "14 min : 5 sec", "14 min : 10 sec", "14 min : 15 sec", "14 min : 20 sec", "14 min : 25 sec", "14 min : 30 sec", "14 min : 35 sec", "14 min : 40 sec", "14 min : 45 sec", "14 min : 50 sec", "14 min : 55 sec",
                  "15 min"]

# Set NFM value
SET_NFM_LIST = ["NARROW", "NARROWER"]

# Set RxA value
SET_RXA_FM_LIST = ["FLAT", "CLEAN", "MID", "BOOST", "MAX"]
SET_RXA_AM_LIST = ["SHARP", "STOCK", "OPEN"]

# Set KEY value
SET_KEY_LIST = ["MENU", "KEY_UP", "KEY_DOWN", "KEY_EXIT", "KEY_STAR"]

# Set Off timer
SET_OFF_TMR_LIST = ["OFF"]

# Add values from 00h:01m to 02h:00m
for h in range(2):  # From 0 to 2 hours
    if h == 1:  # Add 01h:00m
        SET_OFF_TMR_LIST.append(f"{h:d}h:00m")
    for m in range(1, 60):  # From 1 to 59 minutes (start at 1)
        SET_OFF_TMR_LIST.append(f"{h:d}h:{m:02d}m")

SET_OFF_TMR_LIST.append(f"2h:00m")

# Add Auto Keypad Lock values
AUTO_KEYPAD_LOCK_LIST = ["OFF"]
for s in range(10):  # From 0 to 10 minutes
    for ms in ["00s", "15s", "30s", "45s"]:
        if s == 0 and ms == "00s":  # Cancel "00m:00s"
            continue
        AUTO_KEYPAD_LOCK_LIST.append(f"{s:02d}m:{ms}")
AUTO_KEYPAD_LOCK_LIST.append("10m:00s")  # Add "10m:00s" a the end

# battery save
BATSAVE_LIST = ["OFF", "1:1", "1:2", "1:3", "1:4", "1:5"]

# UV-K10 Pro firmware only accepts the BP1826SA profile (enum value 5).
K10_BATTERY_TYPE = 5
BATTYPE_LIST = ["2600 mAh K10 (BP1826SA)"]
# bat txt
BAT_TXT_LIST = ["NONE", "VOLTAGE", "PERCENT"]
# Backlight auto mode
BACKLIGHT_LIST = ["OFF", "5 sec", "10 sec", "15 sec", "20 sec", "25 sec", "30 sec", "35 sec", "40 sec", "45 sec", "50 sec", "55 sec",
                  "1 min", "1 min : 5 sec", "1 min : 10 sec", "1 min : 15 sec", "1 min : 20 sec", "1 min : 25 sec", "1 min : 30 sec", "1 min : 35 sec", "1 min : 40 sec", "1 min : 45 sec", "1 min : 50 sec", "1 min : 55 sec",
                  "2 min", "2 min : 5 sec", "2 min : 10 sec", "2 min : 15 sec", "2 min : 20 sec", "2 min : 25 sec", "2 min : 30 sec", "2 min : 35 sec", "2 min : 40 sec", "2 min : 45 sec", "2 min : 50 sec", "2 min : 55 sec",
                  "3 min", "3 min : 5 sec", "3 min : 10 sec", "3 min : 15 sec", "3 min : 20 sec", "3 min : 25 sec", "3 min : 30 sec", "3 min : 35 sec", "3 min : 40 sec", "3 min : 45 sec", "3 min : 50 sec", "3 min : 55 sec",
                  "4 min", "4 min : 5 sec", "4 min : 10 sec", "4 min : 15 sec", "4 min : 20 sec", "4 min : 25 sec", "4 min : 30 sec", "4 min : 35 sec", "4 min : 40 sec", "4 min : 45 sec", "4 min : 50 sec", "4 min : 55 sec",
                  "5 min", "Always On (ON)"]

# Backlight LVL
BACKLIGHT_LVL_LIST = ["0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"]

# Backlight _TX_RX_LIST
BACKLIGHT_TX_RX_LIST = ["OFF", "TX", "RX", "TX/RX"]

# steps TODO: change order
STEPS = [2.5, 5, 6.25, 10, 12.5, 25, 8.33, 0.01, 0.05, 0.1, 0.25, 0.5, 1, 1.25,
         9, 15, 20, 30, 50, 100, 125, 200, 250, 500]

# ctcss/dcs codes
TMODES = ["", "Tone", "DTCS", "DTCS"]
TONE_NONE = 0
TONE_CTCSS = 1
TONE_DCS = 2
TONE_RDCS = 3


CTCSS_TONES = [
    67.0, 69.3, 71.9, 74.4, 77.0, 79.7, 82.5, 85.4,
    88.5, 91.5, 94.8, 97.4, 100.0, 103.5, 107.2, 110.9,
    114.8, 118.8, 123.0, 127.3, 131.8, 136.5, 141.3, 146.2,
    151.4, 156.7, 159.8, 162.2, 165.5, 167.9, 171.3, 173.8,
    177.3, 179.9, 183.5, 186.2, 189.9, 192.8, 196.6, 199.5,
    203.5, 206.5, 210.7, 218.1, 225.7, 229.1, 233.6, 241.8,
    250.3, 254.1
]

# lifted from ft4.py
DTCS_CODES = [  # TODO: add negative codes
    23,  25,  26,  31,  32,  36,  43,  47,  51,  53,  54,
    65,  71,  72,  73,  74,  114, 115, 116, 122, 125, 131,
    132, 134, 143, 145, 152, 155, 156, 162, 165, 172, 174,
    205, 212, 223, 225, 226, 243, 244, 245, 246, 251, 252,
    255, 261, 263, 265, 266, 271, 274, 306, 311, 315, 325,
    331, 332, 343, 346, 351, 356, 364, 365, 371, 411, 412,
    413, 423, 431, 432, 445, 446, 452, 454, 455, 462, 464,
    465, 466, 503, 506, 516, 523, 526, 532, 546, 565, 606,
    612, 624, 627, 631, 632, 654, 662, 664, 703, 712, 723,
    731, 732, 734, 743, 754
]

# flock list extended
FLOCK_LIST = ["DEFAULT+ (137-174, 400-470)",
              "FCC HAM (144-148, 420-450)",
              "CA HAM (144-148, 430-450)",
              "CE HAM (144-146, 430-440)",
              "GB HAM (144-148, 430-440)",
              "137-174, 400-430",
              "137-174, 400-438",
              "PMR 446",
              "GMRS FRS MURS",
              "DISABLE ALL",
              "UNLOCK ALL"]

# Scan Resum List
SCANRESUME_LIST = ["STOP : Stop scan when a signal is received"]

# Add "CARRIER" values
for s in range(20):  # From 0 to 20s
    for ms in ["250ms", "500ms", "750ms"] if s == 0 else ["000ms", "250ms", "500ms", "750ms"]:
        SCANRESUME_LIST.append(f"CARRIER {s:02d}s:{ms} : Listen for this time until the signal disappears")

SCANRESUME_LIST.append(f"CARRIER 20s:000ms : Listen for this time until the signal disappears")

# Add "TIMEOUT" values
for m in range(5, 125, 5):  # From 5 to 120 secondes (2 minutes)
    minutes = m // 60
    seconds = m % 60
    SCANRESUME_LIST.append(f"TIMEOUT {minutes:02d}m:{seconds:02d}s : Listen for this time and resume")

# Welcome list
WELCOME_LIST = ["Message line 1, Voltage, Sound (ALL)", "Make 2 short sounds (SOUND)", "User message line 1 and line 2 (MESSAGE)", "Battery voltage (VOLTAGE)", "NONE"]

# ACTIVE CHANNEL
TX_VFO_LIST = ["A", "B"]
ROGER_LIST = ["OFF", "Roger beep (ROGER)", "MDC data burst (MDC)"]
RTE_LIST = ["OFF", "100ms", "200ms", "300ms", "400ms",
            "500ms", "600ms", "700ms", "800ms", "900ms", "1000ms"]
VOX_LIST = ["OFF", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"]

MEM_SIZE =      0x00B190    # size of all memory
# CMD_051D writes only complete 8-byte groups. The last real byte is the RfLog
# marker at 0xA19B, so the upload ends with the group 0xA198..0xA19F: the
# firmware maps 0xA198..0xA19C and ignores 0xA19D..0xA19F, a hole. In the
# EEPROM compatibility view 0xA18B..0xA18D is an unmapped hole and writes are
# ignored. Physical flash 0xA18B..0xA18D is not padding: it holds the per-radio
# BatCal override and is intentionally inaccessible here, so cloning a CHIRP
# image cannot overwrite it.
PROG_SIZE =     0x00A1A0
MEM_BLOCK =     0x80        # largest block of memory that we can reliably write
CAL_START =     0x00B000    # calibration memory start address
F4HWN_START =   0x00A158    # calibration F4HWN memory start address

# fm radio supported frequencies
FMMIN = 76.0
FMMAX = 108.0

# bands supported by the UV-K10 Pro
BANDS_WIDE = {
        0: [18.0, 108.0],
        1: [108.0, 136.9999],
        2: [137.0, 173.9999],
        3: [174.0, 349.9999],
        4: [350.0, 399.9999],
        5: [400.0, 469.9999],
        6: [470.0, 1300.0]
        }

SCANLIST_LIST = ["OFF"] + [f"List [{i}]" for i in range(1, MR_CHANNELS_LIST)] + ["ALL"]

SCANLIST_SELECT_LIST = (
    [f"LIST [{i}]" for i in range(1, MR_CHANNELS_LIST)]
    + ["MIX", "ALL"]
)

SCANLIST_SELECT_VALUES = (
    list(range(1, MR_CHANNELS_LIST))
    + [SCAN_LIST_MODE_MIX, SCAN_LIST_MODE_ALL]
)

DTMF_CHARS = "0123456789ABCD*# "
DTMF_CHARS_ID = "0123456789ABCDabcd"
DTMF_CHARS_KILL = "0123456789ABCDabcd"
DTMF_CHARS_UPDOWN = "0123456789ABCDabcd#* "
DTMF_CODE_CHARS = "ABCD*# "
DTMF_DECODE_RESPONSE_LIST = ["DO NOTHING", "Local ringing (RING)", "Replay response (REPLY)",
                             "Local ringing + reply response (BOTH)"]

# Persisted EEPROM action IDs, kept identical to firmware ACTION_OPT_t.
K10_KEYACTIONS = [
    ("NONE", 0),
    ("POWER", 1),
    ("MONITOR", 2),
    ("SCAN", 3),
    ("FM RADIO", 5),
    ("LOCK KEYPAD", 7),
    ("VFO A / VFO B", 8),
    ("VFO / MEM", 9),
    ("MODE", 10),
    ("RX MODE", 11),
    ("MAIN ONLY", 12),
    ("PTT MODE", 13),
    ("WIDE / NARROW", 14),
    ("MUTE", 15),
    ("BEAM", 18),
    ("FOX HUNT", 21),
    ("BEACON", 22),
    ("TONE CALL", 23),
    ("GPS", 24),
    ("GPS INFO", 25),
    ("APRS", 26),
    ("CALL TX", 27),
    ("APRS BEACON", 28),
    ("APRS LOG", 29),
]
K10_KEYACTION_IDS = {value for _, value in K10_KEYACTIONS}

MIC_GAIN_LIST = ["+1.5dB", "+4.0dB", "+8.0dB", "+12.0dB", "+16.0dB", "+20.0dB", "+24.0dB", "+28.0dB", "+31.5dB"]

K10_RGB_MAGIC = 0xA5
K10_RGB_DEFAULT = (255, 255, 0)
K10_GPS_MAGIC = 0x5B
K10_GPS_TZ_DEFAULT = 15             # UTC+01:00
K10_KEYPAD_MAP_LIST = ["K1", "K10"]

# RfLog at 0xA19A: on/off, then SETTINGS_RF_LOG_MAGIC (App/settings.h).
K10_RF_LOG_MAGIC = 0xC1

APRS_ADDRESS = 0xF000
APRS_SIZE = 128
APRS_EDITS_KEY = "gogufw_aprs_edits"
APRS_FILTER_NAMES = ("Other", "Message", "Position", "Status", "Weather",
    "Telemetry", "Object", "Item", "Query", "Capabilities", "Private message", "Mic-E", "NMEA")
APRS_BYTE_FIELDS = {"aprs_enabled": 0, "aprs_ack": 1, "aprs_beep": 2, "aprs_led": 3,
    "aprs_ssid": 11, "aprs_path": 14, "aprs_position_valid": 17}
APRS_SETTING_NAMES = frozenset(APRS_BYTE_FIELDS) | frozenset(
    ("aprs_power", "aprs_source", "aprs_bcn", "aprs_freq", "aprs_preview", "aprs_symbol", "aprs_comment",
    "aprs_lat", "aprs_lon", "aprs_call_tone", "aprs_call_volume")) | frozenset(
    "aprs_filter_%d" % i for i in range(len(APRS_FILTER_NAMES)))
APRS_TEXT_CHARS = "".join(chr(c) for c in range(32, 127))
APRS_SYMBOL_NAMES = ['SHERIFF', 'UNASSIGNED', 'DIGI', 'PHONE', 'DX CLUSTER', 'HF GATEWAY', 'SMALL ACFT', 'MOBILE SAT', 'WHEELCHAIR', 'SNOWMOBILE', 'FIRST AID', 'BOY SCOUTS', 'VHF HOUSE', 'X', 'RED DOT', 'CIRCLE', 'CIRCLE 1', 'CIRCLE 2', 'CIRCLE 3', 'CIRCLE 4', 'CIRCLE 5', 'CIRCLE 6', 'CIRCLE 7', 'CIRCLE 8', 'CIRCLE 9', 'FIRE', 'CAMPGROUND', 'MOTORCYCLE', 'TRAIN', 'CAR', 'FILE SERVER', 'STORM FORECAST', 'AID STATION', 'BBS', 'CANOE', 'UNASSIGNED', 'EYE / EVENT', 'TRACTOR', 'GRID SQUARE', 'HOTEL', 'TCP/IP', 'UNASSIGNED', 'SCHOOL', 'PC USER', 'MAC APRS', 'NTS STATION', 'BALLOON', 'POLICE', 'QUAKE (LEGACY)', 'REC VEHICLE', 'SHUTTLE', 'SSTV', 'BUS', 'ATV', 'NWS SITE', 'HELICOPTER', 'SAILBOAT', 'WIN APRS', 'PERSON', 'DF STATION', 'POST OFFICE', 'LARGE ACFT', 'WEATHER STN', 'DISH ANTENNA', 'AMBULANCE', 'BICYCLE', 'COMMAND POST', 'FIRE STATION', 'HORSE', 'FIRE TRUCK', 'GLIDER', 'HOSPITAL', 'IOTA', 'JEEP', 'TRUCK', 'LAPTOP', 'MIC-E REPEATER', 'NODE', 'EOC', 'ROVER / DOG', 'GRID SQUARE', 'REPEATER', 'POWERED SHIP', 'TRUCK STOP', 'SEMI TRUCK', 'VAN', 'WATER STATION', 'X APRS', 'YAGI', 'UNASSIGNED', 'UNASSIGNED', 'TNC STREAM', 'UNASSIGNED', 'TNC STREAM', 'EMERGENCY', 'UNASSIGNED', 'OVERLAY DIGI', 'BANK / ATM', 'POWER PLANT', 'OVERLAY GATE', 'CRASH SITE', 'CLOUDY', 'EARTH OBS', 'SNOW (LEGACY)', 'CHURCH', 'GIRL SCOUTS', 'HF HOUSE', 'AMBIGUOUS POS', 'DESTINATION', 'OVERLAY CIRCLE', 'UNASSIGNED', 'UNASSIGNED', 'UNASSIGNED', 'UNASSIGNED', 'UNASSIGNED', 'UNASSIGNED', 'UNASSIGNED', 'NETWORK NODE', 'FUEL STATION', 'HAIL (LEGACY)', 'PARK / PICNIC', 'WX ADVISORY', 'UNASSIGNED', 'OVERLAY CAR', 'INFO KIOSK', 'TROPICAL STORM', 'OVERLAY BOX', 'BLOWING SNOW', 'COAST GUARD', 'DEPOT', 'SMOKE', 'FREEZING RAIN', 'SNOW SHOWER', 'HAZE', 'RAIN SHOWER', 'LIGHTNING', 'KENWOOD HT', 'LIGHTHOUSE', 'MARS', 'NAV BUOY', 'ROCKET', 'PARKING', 'EARTHQUAKE', 'RESTAURANT', 'SATELLITE', 'THUNDERSTORM', 'SUNNY', 'VORTAC', 'NWS OVERLAY', 'PHARMACY', 'RADIOS/DEVICES', 'UNASSIGNED', 'WALL CLOUD', 'OVERLAY GPS', 'UNASSIGNED', 'ALT AIRCRAFT', 'WX DIGI', 'RAIN', 'ARES', 'BLOWING DUST', 'CIVIL DEFENCE', 'DX SPOT', 'SLEET', 'FUNNEL CLOUD', 'GALE WARNING', 'STORE', 'INDOOR DIGI', 'WORK ZONE', 'SPECIAL VEH', 'AREA', 'VALUE SIGN', 'TRIANGLE', 'SMALL CIRCLE', 'PARTLY CLOUDY', 'UNASSIGNED', 'RESTROOMS', 'OVERLAY SHIP', 'TORNADO', 'OVERLAY TRUCK', 'OVERLAY VAN', 'FLOODING', 'ROAD BLOCK', 'SKYWARN', 'SHELTER', 'FOG (LEGACY)', 'TNC STREAM', 'UNASSIGNED', 'TNC STREAM']
APRS_SYMBOL_CHOICES = [("/" if i < 94 else "\\") + chr(33+i%94) + "  " + name
    for i,name in enumerate(APRS_SYMBOL_NAMES)]

FM_NAMES = 0xF100
FM_HEADER = struct.pack("<IBB10x", 0x4747464D, 1, 48)
FM_END = FM_NAMES + 16 + 48*16
EXPECTED = "v8.0 GOGU 0.1.3"
# MyCall at 0xA190: the characters the firmware keeps (SETTINGS_CleanMyCall).
K10_MY_CALL_LEN = 10
K10_MY_CALL_CHARS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/"


def k10_my_call(raw):
    """MyCall as the firmware reads it: lowercase upper-cased, then only
    A-Z, 0-9 and '/' kept, packed (NUL, 0xFF and anything else dropped)."""
    return "".join(c for c in (ch.upper() for ch in str(raw)[:K10_MY_CALL_LEN])
                   if c in K10_MY_CALL_CHARS)


# Keep this order aligned with gpsTzQuarters[] in App/app/gps.c.
K10_GPS_TZ_QUARTERS = [
    -48, -44, -40, -38, -36, -32, -28, -24, -20, -16,
    -14, -12, -8, -4, 0, 4, 8, 12, 14, 16,
    18, 20, 22, 23, 24, 26, 28, 32, 35, 36,
    38, 40, 42, 44, 48, 51, 52, 56,
]


def _format_gps_timezone(quarters):
    sign = "+" if quarters >= 0 else "-"
    quarters = abs(quarters)
    return "UTC%s%02d:%02d" % (sign, quarters // 4, (quarters % 4) * 15)


K10_GPS_TZ_LIST = [_format_gps_timezone(value)
                   for value in K10_GPS_TZ_QUARTERS]

def xorarr(data: bytes):
    """the communication is obfuscated using this fine mechanism"""
    tbl = [22, 108, 20, 230, 46, 145, 13, 64, 33, 53, 213, 64, 19, 3, 233, 128]
    ret = b""
    idx = 0
    for byte in data:
        ret += bytes([byte ^ tbl[idx]])
        idx = (idx+1) % len(tbl)
    return ret


def calculate_crc16_xmodem(data: bytes):
    """
    if this crc was used for communication to AND from the radio, then it
    would be a measure to increase reliability.
    but it's only used towards the radio, so it's for further obfuscation
    """
    poly = 0x1021
    crc = 0x0
    for byte in data:
        crc = crc ^ (byte << 8)
        for _ in range(8):
            crc = crc << 1
            if crc & 0x10000:
                crc = (crc ^ poly) & 0xFFFF
    return crc & 0xFFFF


def _send_command(serport, data: bytes):
    """Send a command to the UV-K10 Pro radio"""
    LOG.debug("Sending command (unobfuscated) len=0x%4.4x:\n%s",
              len(data), util.hexprint(data))

    crc = calculate_crc16_xmodem(data)
    data2 = data + struct.pack("<H", crc)

    command = struct.pack(">HBB", 0xabcd, len(data), 0) + \
        xorarr(data2) + \
        struct.pack(">H", 0xdcba)
    if DEBUG_SHOW_OBFUSCATED_COMMANDS:
        LOG.debug("Sending command (obfuscated):\n%s", util.hexprint(command))
    try:
        result = serport.write(command)
    except Exception as e:
        raise errors.RadioError("Error writing data to radio") from e
    return result


def _receive_reply(serport):
    header = serport.read(4)
    if len(header) != 4:
        LOG.warning("Header short read: [%s] len=%i",
                    util.hexprint(header), len(header))
        raise errors.RadioError("Header short read")
    if header[0] != 0xAB or header[1] != 0xCD or header[3] != 0x00:
        LOG.warning("Bad response header: %s len=%i",
                    util.hexprint(header), len(header))
        raise errors.RadioError("Bad response header")

    cmd = serport.read(int(header[2]))
    if len(cmd) != int(header[2]):
        LOG.warning("Body short read: [%s] len=%i",
                    util.hexprint(cmd), len(cmd))
        raise errors.RadioError("Command body short read")

    footer = serport.read(4)

    if len(footer) != 4:
        LOG.warning("Footer short read: [%s] len=%i",
                    util.hexprint(footer), len(footer))
        raise errors.RadioError("Footer short read")

    if footer[2] != 0xDC or footer[3] != 0xBA:
        LOG.debug("Reply before bad response footer (obfuscated)"
                  "len=0x%4.4x:\n%s", len(cmd), util.hexprint(cmd))
        LOG.warning("Bad response footer: %s len=%i",
                    util.hexprint(footer), len(footer))
        raise errors.RadioError("Bad response footer")

    if DEBUG_SHOW_OBFUSCATED_COMMANDS:
        LOG.debug("Received reply (obfuscated) len=0x%4.4x:\n%s",
                  len(cmd), util.hexprint(cmd))

    cmd2 = xorarr(cmd)

    LOG.debug("Received reply (unobfuscated) len=0x%4.4x:\n%s",
              len(cmd2), util.hexprint(cmd2))

    return cmd2


def _getstring(data: bytes, begin, maxlen):
    tmplen = min(maxlen+1, len(data))
    ss = [data[i] for i in range(begin, tmplen)]
    key = 0
    for key, val in enumerate(ss):
        if val < ord(' ') or val > ord('~'):
            return ''.join(chr(x) for x in ss[0:key])
    return ''


def _sayhello(serport):
    hellopacket = b"\x14\x05\x04\x00\x6a\x39\x57\x64"

    tries = 5
    while True:
        LOG.debug("Sending hello packet")
        _send_command(serport, hellopacket)
        rep = _receive_reply(serport)
        if rep:
            break
        tries -= 1
        if tries == 0:
            LOG.warning("Failed to initialise radio")
            raise errors.RadioError("Failed to initialize radio")
    if rep.startswith(b'\x18\x05'):
        raise errors.RadioError("Radio is in programming mode, "
                                "restart radio into normal mode")
    if (len(rep) <= K10_HELLO_MODEL_OFFSET or
            rep[K10_HELLO_MODEL_OFFSET] != K10_HARDWARE_MODEL):
        raise errors.RadioError(
            "This driver only supports the UV-K10 Pro running Gogu Aprs 0.1.3")
    firmware = _getstring(rep, 4, 24)

    if firmware != EXPECTED:
        raise errors.RadioError("Expected %s, found %s" % (EXPECTED,firmware))
    LOG.info("Found firmware: %s", firmware)
    return firmware


def _readmem(serport, offset, length):
    LOG.debug("Sending readmem offset=0x%4.4x len=0x%4.4x", offset, length)

    readmem = b"\x1b\x05\x08\x00" + \
        struct.pack("<HBB", offset, length, 0) + \
        b"\x6a\x39\x57\x64"
    _send_command(serport, readmem)
    rep = _receive_reply(serport)
    if DEBUG_SHOW_MEMORY_ACTIONS:
        LOG.debug("readmem Received data len=0x%4.4x:\n%s",
                  len(rep), util.hexprint(rep))
    # CMD_051B replies echo the address. Never accept a delayed block as
    # the next one, even if the two payloads have the same length.
    if (len(rep) != 8 + length or rep[:2] != b"\x1c\x05" or
            struct.unpack_from("<HB", rep, 4) != (offset, length)):
        raise errors.RadioError("Unexpected memory reply at 0x%04X" % offset)
    return rep[8:]


def _writemem(serport, data, offset):
    LOG.debug("Sending writemem offset=0x%4.4x len=0x%4.4x",
              offset, len(data))

    if DEBUG_SHOW_MEMORY_ACTIONS:
        LOG.debug("writemem sent data offset=0x%4.4x len=0x%4.4x:\n%s",
                  offset, len(data), util.hexprint(data))

    dlen = len(data)
    writemem = b"\x1d\x05" + \
        struct.pack("<BBHBB", dlen+8, 0, offset, dlen, 1) + \
        b"\x6a\x39\x57\x64"+data

    _send_command(serport, writemem)
    rep = _receive_reply(serport)

    LOG.debug("writemem Received data: %s len=%i",
              util.hexprint(rep), len(rep))

    if (len(rep) >= 6 and rep[:2] == b"\x1e\x05" and
       rep[4] == (offset & 0xff) and
       rep[5] == (offset >> 8) & 0xff):
        return True

    LOG.warning("Bad data from writemem")
    raise errors.RadioError("Bad response to writemem")


def _resetradio(serport):
    resetpacket = b"\xdd\x05\x00\x00"
    _send_command(serport, resetpacket)


def do_download(radio):
    """download eeprom from radio"""
    serport = radio.pipe
    serport.timeout = 6.0
    status = chirp_common.Status()
    status.cur = 0
    status.max = MEM_SIZE
    status.msg = "Downloading from radio"
    radio.status_fn(status)

    eeprom = b""
    f = _sayhello(serport)
    if f:
        radio.FIRMWARE_VERSION = f
    else:
        raise errors.RadioError("Failed to initialize radio")

    addr = 0
    while addr < MEM_SIZE:
        data = _readmem(serport, addr, MEM_BLOCK)
        status.cur = addr
        radio.status_fn(status)

        if data and len(data) == MEM_BLOCK:
            eeprom += data
            addr += MEM_BLOCK
        else:
            raise errors.RadioError("Memory download incomplete")

    profile = _aprs_require(_readmem(serport, APRS_ADDRESS, APRS_SIZE))
    names = _fm_read(serport)
    radio.metadata = {APRS_EDITS_KEY: [], "fm_edits": []}
    return memmap.MemoryMapBytes(bytes(eeprom).ljust(APRS_ADDRESS,b"\xff") +
        bytes(profile).ljust(FM_NAMES-APRS_ADDRESS,b"\xff") + names)


def _aprs_require(data):
    if (len(data)!=128 or data[122]&0xf0!=0xa0 or data[122]&7>4 or
            not 0x80<=data[123]<0xe0 or data[123]&7>6):
        raise errors.RadioError("Invalid Gogu Aprs 0.1.3 profile")
    return bytearray(data)


def _aprs_field(data, name):
    if name in APRS_BYTE_FIELDS:
        return data[APRS_BYTE_FIELDS[name]]
    filt = int.from_bytes(data[12:14], "little")
    if name.startswith("aprs_filter_"):
        return int(bool(filt & (1 << int(name.rsplit("_", 1)[1]))))
    if name == "aprs_preview":
        return (2 if filt & 0x4000 else 1) if filt & 0x8000 else 0
    if name == "aprs_call":
        return bytes(data[4:11]).split(b"\0", 1)[0].decode("ascii", "replace")
    if name == "aprs_comment":
        return bytes(data[32:122]).split(b"\0", 1)[0].decode("ascii", "replace")
    if name == "aprs_freq":
        return int.from_bytes(data[124:128], "little")
    if name == "aprs_symbol":
        return (94 if data[15] == 92 else 0) + data[16]-33
    if name == "aprs_call_tone":
        return data[122] & 7
    if name == "aprs_call_volume":
        return (data[122]>>3) & 1
    if name=="aprs_power": return data[123]&7
    if name=="aprs_source": return (data[123]>>3)&1
    if name=="aprs_bcn": return (data[123]>>4)&7
    if name in ("aprs_lat", "aprs_lon"):
        lon = name == "aprs_lon"
        digits = "".join(str(d) for d in (data[24:31] if lon else data[18:24]))
        hemi = ("EW" if lon else "NS")[bool(data[31] & (2 if lon else 1))]
        return digits[:-2] + "." + digits[-2:] + hemi
    raise ValueError(name)


def _aprs_set(data, name, value):
    if name in APRS_BYTE_FIELDS:
        data[APRS_BYTE_FIELDS[name]] = int(value)
    elif name.startswith("aprs_filter_") or name == "aprs_preview":
        filt = int.from_bytes(data[12:14], "little")
        if name == "aprs_preview":
            filt = (filt & ~0xC000) | (0x8000 if int(value) else 0) | (0x4000 if int(value) == 2 else 0)
        else:
            bit = 1 << int(name.rsplit("_",1)[1])
            filt = (filt & ~bit) | (bit if int(value) else 0)
        data[12:14] = filt.to_bytes(2, "little")
    elif name in ("aprs_call", "aprs_comment"):
        value = str(value).rstrip()
        if name == "aprs_call":
            value = value.upper()
            if len(value)>6 or any(c not in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789" for c in value):
                raise InvalidValueError("Callsign: up to 6 letters/digits, SSID separately.")
            data[4:11] = value.encode("ascii").ljust(7, b"\0")
        else:
            if len(value)>89 or any(c not in APRS_TEXT_CHARS for c in value):
                raise InvalidValueError("Comment: up to 89 printable ASCII characters.")
            data[32:122] = value.encode("ascii").ljust(90, b"\0")
    elif name == "aprs_freq":
        data[124:128] = int(value).to_bytes(4,"little")
    elif name == "aprs_symbol":
        n = int(value)
        data[15:17] = bytes((92 if n>=94 else 47,33+n%94))
    elif name == "aprs_call_tone":
        data[122] = (data[122]&0xf8) | int(value)
    elif name == "aprs_call_volume":
        data[122] = (data[122]&0xf7) | (int(value)<<3)
    elif name in ("aprs_power","aprs_source","aprs_bcn"):
        mask, shift, limit = {"aprs_power":(7,0,6),"aprs_source":(8,3,1),"aprs_bcn":(112,4,5)}[name]
        if not 0 <= int(value) <= limit: raise InvalidValueError(name)
        data[123] = (data[123]&~mask) | (int(value)<<shift)
    elif name in ("aprs_lat", "aprs_lon"):
        lon = name == "aprs_lon"
        value = str(value).strip().upper()
        deglen = 3 if lon else 2
        suffix = "EW" if lon else "NS"
        if len(value)!=deglen+6 or value[-1] not in suffix or value[-4]!=".":
            raise InvalidValueError("Enter DDDMM.hhE/W for longitude or DDMM.hhN/S for latitude.")
        digits = value[:-4]+value[-3:-1]
        if not digits.isascii() or not digits.isdigit():
            raise InvalidValueError("Coordinate must contain digits.")
        deg,minute = int(digits[:deglen]),int(digits[deglen:])
        limit = 180 if lon else 90
        if deg>limit or minute>=6000 or (deg==limit and minute):
            raise InvalidValueError("Coordinate out of range.")
        if lon:
            data[24:31] = bytes(map(int,digits))
        else:
            data[18:24] = bytes(map(int,digits))
        bit = 2 if lon else 1
        data[31] = (data[31]&~bit) | (bit if value[-1]==suffix[1] else 0)
    else:
        raise ValueError(name)


def _aprs_upload_profile(radio):
    # Always check the radio supports the virtual profile BEFORE writing any
    # channel data. Merge only edited fields; never upload an old journal.
    live = _aprs_require(_readmem(radio.pipe, APRS_ADDRESS, APRS_SIZE))
    names = radio._aprs_pending_names()
    if not names:
        return None
    edited = _aprs_require(radio.get_mmap()[APRS_ADDRESS:APRS_ADDRESS+APRS_SIZE])
    merged = bytearray(live)
    for name in names:
        _aprs_set(merged,name,_aprs_field(edited,name))
    return bytes(merged) if merged != live else None



def _fm_read(port):
    data = b"".join(_readmem(port, a, min(128,FM_END-a)) for a in range(FM_NAMES,FM_END,128))
    if len(data)!=FM_END-FM_NAMES:
        raise errors.RadioError("Incomplete FM name table")
    return data

def _fm_upload(radio):
    changed = radio.metadata.get("fm_edits",[])
    if not changed: return
    live = _fm_read(radio.pipe)
    if live[:16]!=FM_HEADER and live!=b"\xff"*len(live) and any(live):
        raise errors.RadioError("Unrecognised FM name table")
    data = bytearray(live)
    data[:16] = FM_HEADER
    for i in changed:
        if not isinstance(i,int) or not 0<=i<48: raise errors.RadioError("Invalid FM index")
        p = 16+i*16
        data[p:p+16] = radio.get_mmap()[FM_NAMES+p:FM_NAMES+p+16]
    for i in range(0,len(data),128):
        if data[i:i+128]!=live[i:i+128]:
            _writemem(radio.pipe,bytes(data[i:i+128]),FM_NAMES+i)
    if _fm_read(radio.pipe)!=bytes(data): raise errors.RadioError("FM name verification failed")

def _verify_scan_and_keys(radio):
    # MR and paired VFO attributes, list names, resume state, list
    # selection and priorities, MIX mask, MENU/beep, F1-F3 and key map.
    image = radio.get_mmap()
    for start, end in ((0x8000, 0x886E), (0xA008, 0xA010),
                       (0xA0A8, 0xA0B0), (0xA130, 0xA138),
                       (0xA170, 0xA178), (0xA180, 0xA18B)):
        for addr in range(start, end, MEM_BLOCK):
            size = min(MEM_BLOCK, end - addr)
            expected = image[addr:addr + size]
            actual = _readmem(radio.pipe, addr, size)
            if actual != expected:
                diff = next((i for i, pair in enumerate(zip(actual, expected))
                             if pair[0] != pair[1]), min(len(actual), size))
                raise errors.RadioError(
                    "Scan/key settings verification failed at 0x%04X" % (addr + diff))


def do_upload(radio):
    """upload configuration to radio eeprom"""

    serport = radio.pipe
    serport.timeout = 6.0

    status = chirp_common.Status()
    status.cur = 0
    status.msg = "Uploading to radio"

    # Step 0: always write program/config region
    # Step 1: optionally write calibration region
    step = 0

    radio.status_fn(status)

    f = _sayhello(serport)
    if f:
        radio.FIRMWARE_VERSION = f
    else:
        return False

    _aprs_require(radio.get_mmap()[APRS_ADDRESS:APRS_ADDRESS+APRS_SIZE])
    profile = _aprs_upload_profile(radio)
    while True:
        if step == 0:
            # Always write the "normal" area
            start_addr = 0x000000
            stop_addr  = PROG_SIZE
            status.max = stop_addr - start_addr
            status.cur = 0
            status.msg = "Uploading to radio"
            radio.status_fn(status)

        elif step == 1 and radio.upload_calibration:
            # Then write calibration area (separate region)
            start_addr = CAL_START
            raise errors.RadioError("Calibration writes disabled")

        else:
            break  # done

        addr = start_addr
        while addr < stop_addr:
            remaining = stop_addr - addr
            chunk = MEM_BLOCK if remaining >= MEM_BLOCK else remaining

            dat = radio.get_mmap()[addr:addr + chunk]

            # Critical: detect empty slice (often happens if mmap is shorter than expected)
            if not dat or len(dat) != chunk:
                raise errors.RadioError(
                    f"Memory upload incomplete at 0x{addr:06X} "
                    f"(wanted {chunk} bytes, got {0 if dat is None else len(dat)})"
                )

            _writemem(serport, dat, addr)

            status.cur = addr - start_addr
            radio.status_fn(status)

            addr += chunk

        step += 1

    if profile is not None:
        _writemem(serport,profile,APRS_ADDRESS)
        check = _aprs_require(_readmem(serport,APRS_ADDRESS,APRS_SIZE))
        # MyCall lives in the main settings and is reloaded on reboot.
        if check[:4]!=profile[:4] or check[11:]!=profile[11:]:
            raise errors.RadioError("APRS verification failed")
    _fm_upload(radio)
    status.msg = "Verifying channel attributes, scan lists and key assignments"
    radio.status_fn(status)
    _verify_scan_and_keys(radio)
    status.msg = "Uploaded OK"
    radio.status_fn(status)

    _resetradio(serport)
    return True


def min_max_def(value, min_val, max_val, default):
    """returns value if in bounds or default otherwise"""
    if min_val is not None and value < min_val:
        return default
    if max_val is not None and value > max_val:
        return default
    return value


def list_def(value, lst, default):
    """return value if is in the list, default otherwise"""
    if isinstance(default, str):
        default = lst.index(default)
    if value < 0 or value >= len(lst):
        return default
    return value


def f4hwn_state7_erased(mem):
    """Return true when the packed F4HWN settings byte is still erased."""
    return (int(mem.set_pwr) == 0x0F and
            int(mem.set_sav) == 0x03 and
            int(mem.set_scn) == 0x01 and
            int(mem.set_ptt) == 0x01)


def f4hwn_set_scn_to_menu(value):
    """Convert the stored SetScn bit to the firmware menu index."""
    return 0 if int(value) else 1


def f4hwn_set_scn_to_storage(value):
    """Convert the firmware menu index to the inverted stored SetScn bit."""
    return 0 if int(value) else 1

@directory.register
class GoguAprsK10Radio(chirp_common.CloneModeRadio):
    """Quansheng UV-K10 Pro running Gogu Aprs 0.1.3"""
    VENDOR = "Quansheng"
    MODEL = "UV-K10 Pro (Gogu Aprs 0.1.3)"
    BAUD_RATE = 38400
    NEEDS_COMPAT_SERIAL = False
    FIRMWARE_VERSION = ""

# this change to send power level chan in the calibration but under macos it give error
# bugfix calibration : put in comment next line: upload_calibration = False
    upload_calibration = False

# advanced settings too
    upload_advanced = False

    def _get_bands(self):
        return BANDS_WIDE

    def _find_band(self, hz):
        mhz = hz/1000000.0
        bands = self._get_bands()
        for bnd, rng in bands.items():
            if rng[0] <= mhz <= rng[1]:
                return bnd
        return False

    def _get_vfo_channel_names(self):
        """generates VFO_CHANNEL_NAMES"""
        bands = self._get_bands()
        names = []
        for bnd, rng in bands.items():
            name = f"F{bnd + 1}({round(rng[0])}M-{round(rng[1])}M)"
            names.append(name + "A")
            names.append(name + "B")
        return names

    def _get_specials(self):
        """generates SPECIALS"""
        specials = {}
        for idx, name in enumerate(self._get_vfo_channel_names()):
            specials[name] = MR_CHANNELS_MAX + idx
        return specials

    def _get_scanlist_name(self, index):
        if not hasattr(self, "_memobj") or not 0 <= index < MR_CHANNELS_LIST - 1:
            return ""

        try:
            name_obj = self._memobj.listname[index].name
        except AttributeError:
            return ""

        chars = []
        for char_element in name_obj:
            val = int(char_element)
            if val in (0x00, 0xFF):
                break
            if 32 <= val <= 126:
                chars.append(val)

        return bytes(chars).decode("ascii", errors="ignore").strip()

    def _get_scanlist_display_list(self):
        scanlists = ["OFF"]

        for idx in range(MR_CHANNELS_LIST - 1):
            name = self._get_scanlist_name(idx)
            if name:
                scanlists.append(f"{name} [{idx + 1}]")
            else:
                scanlists.append(SCANLIST_LIST[idx + 1])

        scanlists.append("ALL")
        return scanlists

    def _get_scanlist_select_display_list(self):
        scanlists = []

        for idx in range(MR_CHANNELS_LIST - 1):
            name = self._get_scanlist_name(idx)
            if name:
                scanlists.append(f"{name} [{idx + 1}]")
            else:
                scanlists.append(SCANLIST_SELECT_LIST[idx])

        scanlists.extend(["MIX", "ALL"])
        return scanlists

    def _get_scan_mix_mask(self):
        try:
            signature = bytes(int(value) for value in
                              self._memobj.scanmix.signature)
            version = int(self._memobj.scanmix.version)
        except (AttributeError, TypeError, ValueError):
            return SCAN_LIST_MIX_MASK_ALL

        if signature != b"MIX" or version != 1:
            return SCAN_LIST_MIX_MASK_ALL

        mask = 0
        for index in range(3):
            mask |= int(self._memobj.scanmix.mask[index]) << (index * 8)

        return mask if mask else SCAN_LIST_MIX_MASK_ALL

    def _set_scan_mix_mask(self, mask):
        mask &= SCAN_LIST_MIX_MASK_ALL
        for index in range(3):
            self._memobj.scanmix.mask[index] = (mask >> (index * 8)) & 0xFF

        self._memobj.scanmix.signature = b"MIX"
        self._memobj.scanmix.version = 1

    def _iter_scan_mix_settings(self, settings):
        for element in settings:
            if isinstance(element, RadioSetting):
                if element.get_name().startswith("scanmix_list_"):
                    yield element
            else:
                yield from self._iter_scan_mix_settings(element)

    @classmethod
    def get_prompts(cls):
        rp = chirp_common.RadioPrompts()
        rp.experimental = \
            'This is an experimental driver for the Quansheng UV-K10 Pro. ' \
            'It may harm your radio, or worse. Use at your own risk.\n\n' \
            'Before attempting to do any changes please download' \
            'the memory image from the radio with chirp ' \
            'and keep it. This can be later used to recover the ' \
            'original settings. \n\n' \
            'some details are not yet implemented'
        rp.pre_download = \
            "1. Turn radio on.\n" \
            "2. Connect the USB-C cable.\n" \
            "3. Select the UV-K10 Pro serial port.\n" \
            "4. Click OK to download image from radio.\n\n" \
            "The radio must be running Gogu Aprs 0.1.3 in normal mode.\n"
        rp.pre_upload = \
            "1. Turn radio on.\n" \
            "2. Connect the USB-C cable.\n" \
            "3. Select the UV-K10 Pro serial port.\n" \
            "4. Click OK to upload the image to radio.\n\n" \
            "The radio must be running Gogu Aprs 0.1.3 in normal mode."
        return rp

    # Return information about this radio's features, including
    # how many memories it has, what bands it supports, etc
    def get_features(self):
        rf = chirp_common.RadioFeatures()
        rf.has_bank = False
        rf.valid_dtcs_codes = DTCS_CODES
        rf.has_rx_dtcs = True
        rf.has_ctone = True
        rf.has_settings = True
        rf.has_comment = False
        rf.valid_name_length = 10
        rf.valid_power_levels = K10_POWER_LEVELS
        rf.valid_special_chans = self._get_vfo_channel_names()
        rf.valid_duplexes = ["", "-", "+"]

        steps = STEPS.copy()
        steps.sort()
        rf.valid_tuning_steps = steps

        rf.valid_tmodes = ["", "Tone", "TSQL", "DTCS", "Cross"]
        rf.valid_cross_modes = ["Tone->Tone", "Tone->DTCS", "DTCS->Tone",
                                "->Tone", "->DTCS", "DTCS->", "DTCS->DTCS"]

        rf.valid_characters = chirp_common.CHARSET_ASCII
        rf.valid_modes = ["FM", "NFM", "AM", "NAM", "USB"]

        rf.valid_skips = [""]

        # 1024 regular memories followed by 14 special VFO entries.
        rf.memory_bounds = (1, MR_CHANNELS_MAX)

        # This is what the BK4819 chip supports
        # Will leave it in a comment, might be useful someday
        # rf.valid_bands = [(18000000,  620000000),
        #                  (840000000, 1300000000)
        #                  ]
        rf.valid_bands = []
        bands = self._get_bands()
        for _, rng in bands.items():
            rf.valid_bands.append(
                    (int(rng[0]*1000000), int(rng[1]*1000000)))
        return rf

    # Do a download of the radio from the serial port
    def sync_in(self):
        self._mmap = do_download(self)
        self.process_mmap()

    # Do an upload of the radio to the serial port
    def sync_out(self):
        do_upload(self)

    # Convert the raw byte array into a memory object structure
    def process_mmap(self):
        self._memobj = bitwise.parse(MEM_FORMAT, self._mmap)

    # Return a raw representation of the memory object, which
    # is very helpful for development
    def get_raw_memory(self, number):
        return repr(self._memobj.channel[number-1])

    def validate_memory(self, mem):
        # Ensure frequency and offset are integers (not strings or bitDE objects)
        # to prevent TypeError in parent class validation
        try:
            if not isinstance(mem.freq, int):
                mem.freq = int(mem.freq)
            if not isinstance(mem.offset, int):
                mem.offset = int(mem.offset)
        except (ValueError, TypeError):
            # If conversion fails, let parent handle it with proper error
            pass

        msgs = super().validate_memory(mem)

        if mem.duplex == "" :
            return msgs

        # find tx frequency
        if mem.duplex == '-':
            txfreq = mem.freq - mem.offset
        elif mem.duplex == '+':
            txfreq = mem.freq + mem.offset
        else:
            txfreq = mem.freq

        # find band
        band = self._find_band(txfreq)
        if band is False:
            msg = f"Transmit frequency {txfreq/1000000.0:.4f}MHz " \
                   "is not supported by this radio"
            msgs.append(chirp_common.ValidationWarning(msg))

        band = self._find_band(mem.freq)
        if band is False:
            msg = f"The frequency {mem.freq/1000000.0:%.4f}MHz " \
                   "is not supported by this radio"
            msgs.append(chirp_common.ValidationWarning(msg))

        return msgs

    def _set_tone(self, mem, _mem):
        ((txmode, txtone, txpol),
         (rxmode, rxtone, rxpol)) = chirp_common.split_tone_encode(mem)

        if txmode == "Tone":
            txtoval = CTCSS_TONES.index(txtone)
            txmoval = 0b01
        elif txmode == "DTCS":
            txmoval = txpol == "R" and 0b11 or 0b10
            txtoval = DTCS_CODES.index(txtone)
        else:
            txmoval = 0
            txtoval = 0

        if rxmode == "Tone":
            rxtoval = CTCSS_TONES.index(rxtone)
            rxmoval = 0b01
        elif rxmode == "DTCS":
            rxmoval = rxpol == "R" and 0b11 or 0b10
            rxtoval = DTCS_CODES.index(rxtone)
        else:
            rxmoval = 0
            rxtoval = 0

        _mem.rxcodeflag = rxmoval
        _mem.txcodeflag = txmoval
        _mem.rxcode = rxtoval
        _mem.txcode = txtoval

    def _get_tone(self, mem, _mem):
        # Convert bitDE values to int to handle chirp bitwise parser objects
        rxtype = int(_mem.rxcodeflag)
        txtype = int(_mem.txcodeflag)

        # Validate tone type indices before accessing TMODES list
        # TMODES has only 4 elements (indices 0-3), but 4-bit fields can have values 0-15
        # Invalid values (4-15) typically occur when EEPROM memory is uninitialized (0xFF)
        if rxtype >= len(TMODES):
            LOG.warning(f"Memory {mem.number}: Invalid rxcodeflag={rxtype} (expected 0-3), resetting to 0")
            rxtype = 0

        if txtype >= len(TMODES):
            LOG.warning(f"Memory {mem.number}: Invalid txcodeflag={txtype} (expected 0-3), resetting to 0")
            txtype = 0

        rx_tmode = TMODES[rxtype]
        tx_tmode = TMODES[txtype]

        rx_tone = tx_tone = None

        if tx_tmode == "Tone":
            if _mem.txcode < len(CTCSS_TONES):
                tx_tone = CTCSS_TONES[_mem.txcode]
            else:
                tx_tone = 0
                tx_tmode = ""
        elif tx_tmode == "DTCS":
            if _mem.txcode < len(DTCS_CODES):
                tx_tone = DTCS_CODES[_mem.txcode]
            else:
                tx_tone = 0
                tx_tmode = ""

        if rx_tmode == "Tone":
            if _mem.rxcode < len(CTCSS_TONES):
                rx_tone = CTCSS_TONES[_mem.rxcode]
            else:
                rx_tone = 0
                rx_tmode = ""
        elif rx_tmode == "DTCS":
            if _mem.rxcode < len(DTCS_CODES):
                rx_tone = DTCS_CODES[_mem.rxcode]
            else:
                rx_tone = 0
                rx_tmode = ""

        tx_pol = txtype == 0x03 and "R" or "N"
        rx_pol = rxtype == 0x03 and "R" or "N"

        chirp_common.split_tone_decode(mem, (tx_tmode, tx_tone, tx_pol),
                                       (rx_tmode, rx_tone, rx_pol))

    # Extract a high-level memory object from the low-level memory map
    # This is called to populate a memory in the UI
    def get_memory(self, number):

        mem = chirp_common.Memory()

        if isinstance(number, str):
            ch_num = self._get_specials()[number]
            mem.extd_number = number
        else:
            ch_num = number - 1

        if not 0 <= ch_num < MR_CHANNELS_MAX + 14:
            raise errors.RadioError("Invalid channel number")
        mem.number = ch_num + 1

        # Access the correct structure based on channel type
        if ch_num < MR_CHANNELS_MAX:
            # Regular memory channel (0-1023)
            _mem = self._memobj.channel[ch_num]
        else:
            # Two VFOs per band, stored at 0x9000
            vfo_index = ch_num - MR_CHANNELS_MAX
            _mem = self._memobj.vfo_channel[vfo_index]

        is_empty = False
        # We'll consider any blank (i.e. 0MHz frequency) to be empty
        if (_mem.freq == 0xffffffff) or (_mem.freq == 0):
            is_empty = True

        # We'll also look at the channel attributes if a memory has them
        tmpscn = 0
        tmp_comp = 0
        if ch_num < MR_CHANNELS_MAX:
            _mem3 = self._memobj.ch_attr[ch_num]
            # Scan list assignment
            tmpscn = list_def(int(_mem3.scanlist), SCANLIST_LIST, 0)
            tmp_comp = list_def(_mem3.compander, COMPANDER_LIST, 0)
        elif ch_num < MR_CHANNELS_MAX + 14:
            att_num = MR_CHANNELS_MAX + int((ch_num - MR_CHANNELS_MAX) / 2)
            _mem3 = self._memobj.ch_attr[att_num]
            tmp_comp = list_def(_mem3.compander, COMPANDER_LIST, 0)

        if is_empty:
            mem.empty = True
            # set some sane defaults:
            mem.power = K10_POWER_LEVELS[2]
            mem.extra = RadioSettingGroup("Extra", "extra")
            mem.extra.append(RadioSetting("no_roger", "No Roger (NoRog)", RadioSettingValueBoolean(False)))
            mem.extra.append(RadioSetting("scramble", "Scrambler", RadioSettingValueList(
                ["OFF"]+[str(2600+100*i)+" Hz" for i in range(10)], current_index=0)))

            val = RadioSettingValueList(SET_OFF_ON_LIST)
            rs = RadioSetting("txLock", "TXLock", val)
            mem.extra.append(rs)

            val = RadioSettingValueBoolean(False)
            rs = RadioSetting("busyChLockout", "BusyCL", val)
            mem.extra.append(rs)

            val = RadioSettingValueBoolean(False)
            rs = RadioSetting("frev", "FreqRev", val)
            mem.extra.append(rs)

            val = RadioSettingValueList(PTTID_LIST)
            rs = RadioSetting("pttid", "PTTID", val)
            mem.extra.append(rs)

            val = RadioSettingValueBoolean(False)
            rs = RadioSetting("dtmfdecode", "DTMF decode", val)
#                mem.extra.append(rs)

            val = RadioSettingValueList(COMPANDER_LIST)
            rs = RadioSetting("compander", "Compander", val)
            mem.extra.append(rs)

            if ch_num < MR_CHANNELS_MAX:
                mem.extra.append(RadioSetting("scan_exclude", "Exclude from scan",
                                              RadioSettingValueBoolean(False)))
            val = RadioSettingValueList(self._get_scanlist_display_list())
            val.set_mutable(ch_num < MR_CHANNELS_MAX)
            rs = RadioSetting("scanlists", "Scanlists", val)
            mem.extra.append(rs)

            # actually the step and duplex are overwritten by chirp based on
            # bandplan. they are here to document sane defaults for IARU r1
            # mem.tuning_step = 25.0
            # mem.duplex = "off"

            return mem

        if ch_num > MR_CHANNELS_MAX - 1:
            mem.name = self._get_vfo_channel_names()[ch_num-MR_CHANNELS_MAX]
            mem.immutable = ["name", "scanlists"]
        else:
            _mem2 = self._memobj.channelname[ch_num]
            for char in _mem2.name:
                if str(char) == "\xFF" or str(char) == "\x00":
                    break
                mem.name += str(char)
            mem.name = mem.name.rstrip()

        # Convert your low-level frequency to Hertz
        mem.freq = int(_mem.freq)*10
        mem.offset = int(_mem.offset)*10

        if _mem.offsetDir == FLAGS1_OFFSET_MINUS:
            mem.duplex = '-'
        elif _mem.offsetDir == FLAGS1_OFFSET_PLUS:
                mem.duplex = '+'
        else:
                mem.duplex = ''

        # tone data
        self._get_tone(mem, _mem)

        # mode
        temp_modes = self.get_features().valid_modes
        # Convert modulation and bandwidth to int (they may be bitDE objects)
        modulation = int(_mem.modulation)
        bandwidth = int(_mem.bandwidth)
        temp_modul = modulation * 2 + bandwidth

        if temp_modul < len(temp_modes):
            mem.mode = temp_modes[temp_modul]
        elif temp_modul == 5:  # USB with narrow setting
            mem.mode = temp_modes[4]
        elif temp_modul >= len(temp_modes):
            # Invalid modulation (corrupt data), use FM as safe default
            LOG.warning(f"Memory {mem.number}: Invalid modulation={modulation}, bandwidth={bandwidth}, "
                       f"using FM as default")
            mem.mode = "FM"  # Safe default instead of invalid string
            # Reading a memory must never modify the image.

        # tuning step
        tstep = int(_mem.step) & 63
        if tstep < len(STEPS):
            mem.tuning_step = STEPS[tstep]
        else:
            LOG.warning(f"Memory {mem.number}: Invalid step={tstep}, using 2.5 as default")
            mem.tuning_step = 2.5

        # power
        txpower = int(_mem.txpower)
        if txpower == POWER_HIGH:
            mem.power = K10_POWER_LEVELS[7]
        elif txpower == POWER_MEDIUM:
            mem.power = K10_POWER_LEVELS[6]
        elif txpower == POWER_LOW5:
            mem.power = K10_POWER_LEVELS[5]
        elif txpower == POWER_LOW4:
            mem.power = K10_POWER_LEVELS[4]
        elif txpower == POWER_LOW3:
            mem.power = K10_POWER_LEVELS[3]
        elif txpower == POWER_LOW2:
            mem.power = K10_POWER_LEVELS[2]
        elif txpower == POWER_LOW1:
            mem.power = K10_POWER_LEVELS[1]
        else:
            # Invalid power value, use default
            LOG.warning(f"Memory {mem.number}: Invalid txpower={txpower}, using USER as default")
            mem.power = K10_POWER_LEVELS[0]

        # We'll consider any blank (i.e. 0MHz frequency) to be empty
        if (_mem.freq == 0xffffffff) or (_mem.freq == 0):
            mem.empty = True
        else:
            mem.empty = False

        mem.extra = RadioSettingGroup("Extra", "extra")
        mem.extra.append(RadioSetting("no_roger", "No Roger (NoRog)", RadioSettingValueBoolean(int(_mem.step) != 255 and bool(int(_mem.step) & 64))))
        mem.extra.append(RadioSetting("scramble", "Scrambler", RadioSettingValueList(
            ["OFF"]+[str(2600+100*i)+" Hz" for i in range(10)], current_index=min_max_def(int(_mem.scramble),0,10,0))))

        # TXLock
        enc = list_def(_mem.txLock, SET_OFF_ON_LIST, 0)
        val = RadioSettingValueList(SET_OFF_ON_LIST, None, enc)
        rs = RadioSetting("txLock", "TX Lock  (TXLock)", val)
        rs.set_doc('TXLock: If the TX is permit on this channel, allow TX')
        mem.extra.append(rs)

        # BusyCL
        val = RadioSettingValueBoolean(_mem.busyChLockout)
        rs = RadioSetting("busyChLockout", "Busy Ch Lockout (BusyCL)", val)
        rs.set_doc('BusyCL: If the channel is Busy, do not allow TX')
        mem.extra.append(rs)

        # Frequency reverse
        val = RadioSettingValueBoolean(_mem.freq_reverse)
        rs = RadioSetting("frev", "Reverse Frequencies (R)", val)
        rs.set_doc('R: Is this needs to be reversed?')
        mem.extra.append(rs)

        # PTTID
        pttid = list_def(_mem.dtmf_pttid, PTTID_LIST, 0)
        val = RadioSettingValueList(PTTID_LIST, None, pttid)
        rs = RadioSetting("pttid", "PTT ID (PTT ID)", val)
        rs.set_doc('PTT ID:  How do you want the ID to be sent\n' + \
                   '* NONE : Nothing sent\n' + \
                   '* UP CODE : Send UPCODE when TX.\n' + \
                   '* DOWW CODE : Send DWCODE when back to RX\n' + \
                   '* UP+DOWN Code : Send UPCODE and DWCODE\n' + \
                   '* APOLLO QUINDAR : Send beep at start and end of TX')

        mem.extra.append(rs)

        # DTMF DECODE
        val = RadioSettingValueBoolean(_mem.dtmf_decode)
        rs = RadioSetting("dtmfdecode", "DTMF decode (D Decd)", val)
#            mem.extra.append(rs)

        # Compander
        val = RadioSettingValueList(COMPANDER_LIST, None, tmp_comp)
        rs = RadioSetting("compander", "Compander (Compnd)", val)
        rs.set_doc('Compnd: Do you want to compand on this frequency?')
        mem.extra.append(rs)

        if ch_num < MR_CHANNELS_MAX:
            mem.extra.append(RadioSetting("scan_exclude", "Exclude from scan",
                                          RadioSettingValueBoolean(int(_mem3.exclude))))
        val = RadioSettingValueList(self._get_scanlist_display_list(), current_index=tmpscn)
        val.set_mutable(ch_num < MR_CHANNELS_MAX)
        rs = RadioSetting("scanlists", "Scanlists (ChList)", val)
        rs.set_doc('ChList: Is this frequency is part of a scan list?')
        mem.extra.append(rs)

        return mem

    def _aprs_pending_names(self):
        names = self.metadata.get(APRS_EDITS_KEY, [])
        return {n for n in names if isinstance(n,str) and n in APRS_SETTING_NAMES} if isinstance(names,list) else set()

    def _aprs_set_setting(self, name, value):
        data = _aprs_require(self._mmap[APRS_ADDRESS:APRS_ADDRESS+APRS_SIZE])
        before = bytes(data)
        _aprs_set(data,name,value)
        if data != before:
            self._mmap[APRS_ADDRESS] = bytes(data)
            self.metadata = {APRS_EDITS_KEY: sorted(self._aprs_pending_names() | {name})}

    def set_settings(self, settings):
        _mem = self._memobj

        mix_settings = list(self._iter_scan_mix_settings(settings))
        if any(setting.changed() for setting in mix_settings):
            mix_mask = self._get_scan_mix_mask()
            for mix_setting in mix_settings:
                index = int(mix_setting.get_name().replace("scanmix_list_", ""))
                bit = 1 << index
                if int(mix_setting.value):
                    mix_mask |= bit
                else:
                    mix_mask &= ~bit

            if not mix_mask:
                mix_mask = SCAN_LIST_MIX_MASK_ALL
                for mix_setting in mix_settings:
                    mix_setting.value = True

            self._set_scan_mix_mask(mix_mask)

        for element in settings:
            if not isinstance(element, RadioSetting):
                self.set_settings(element)
                continue

            elname = element.get_name()
            if not element.changed():
                continue
            if elname in APRS_SETTING_NAMES:
                if element.changed(): self._aprs_set_setting(elname,element.value)
                continue
            if elname.startswith("fmname_"):
                if element.changed():
                    i = int(elname.split("_")[1])
                    self._mmap[FM_NAMES+16+i*16] = str(element.value).rstrip().encode("ascii").ljust(16,b"\0")
                    self.metadata = {"fm_edits":sorted(set(self.metadata.get("fm_edits",[]))|{i})}
                continue

            # basic settings

            # VFO_A e80 ScreenChannel_A
            if elname == "VFO_A_chn":
                _mem.ScreenChannel_A = int(element.value)
                if _mem.ScreenChannel_A < MR_CHANNELS_MAX:
                    _mem.MrChannel_A = _mem.ScreenChannel_A
                elif _mem.ScreenChannel_A < MR_CHANNELS_MAX + 7:
                    _mem.FreqChannel_A = _mem.ScreenChannel_A
                else:
                    _mem.NoaaChannel_A = _mem.ScreenChannel_A

            # VFO_B e83
            elif elname == "VFO_B_chn":
                _mem.ScreenChannel_B = int(element.value)
                if _mem.ScreenChannel_B < MR_CHANNELS_MAX:
                    _mem.MrChannel_B = _mem.ScreenChannel_B
                elif _mem.ScreenChannel_B < MR_CHANNELS_MAX + 7:
                    _mem.FreqChannel_B = _mem.ScreenChannel_B
                else:
                    _mem.NoaaChannel_B = _mem.ScreenChannel_B

            # TX_VFO  channel selected A,B
            elif elname == "TX_VFO":
                _mem.TX_VFO = int(element.value)

            # call channel
            elif elname == "call_channel":
                _mem.sl.call_channel = int(element.value)

            # squelch
            elif elname == "squelch":
                _mem.squelch = int(element.value)

            # TOT
            elif elname == "tot":
                _mem.max_talk_time = int(element.value)

            # VOX
            elif elname == "vox":
                voxvalue = int(element.value)
                _mem.vox_switch = voxvalue > 0
                _mem.vox_level = (voxvalue - 1) if _mem.vox_switch else 0

            # mic gain
            elif elname == "mic_gain":
                _mem.mic_gain = int(element.value)

            # Channel display mode
            elif elname == "channel_display_mode":
                _mem.channel_display_mode = int(element.value)

            # RX Mode
            elif elname == "rx_mode":
                tmptxmode = int(element.value)
                tmpmainvfo = _mem.TX_VFO + 1
                _mem.crossband = tmpmainvfo * bool(tmptxmode & 2)
                _mem.dual_watch = tmpmainvfo * bool(tmptxmode & 1)

            # Battery Save
            elif elname == "battery_save":
                _mem.battery_save = int(element.value)

            # Backlight auto mode
            elif elname == "backlight_time":
                _mem.backlight_time = int(element.value)

            # Backlight min
            elif elname == "backlight_min":
                _mem.backlight_min = int(element.value)

            # Backlight max
            elif elname == "backlight_max":
                _mem.backlight_max = int(element.value)

            # Backlight TX_RX
            elif elname == "backlight_on_TX_RX":
                _mem.backlight_on_TX_RX = int(element.value)

            # UV-K10 Pro RGB backlight. Setting any component also validates
            # the four-byte record exactly as the firmware menu does.
            elif elname == "rgb_red":
                _mem.rgb_red = int(element.value)
                _mem.rgb_magic = K10_RGB_MAGIC
            elif elname == "rgb_green":
                _mem.rgb_green = int(element.value)
                _mem.rgb_magic = K10_RGB_MAGIC
            elif elname == "rgb_blue":
                _mem.rgb_blue = int(element.value)
                _mem.rgb_magic = K10_RGB_MAGIC

            # UV-K10 Pro GNSS settings. CHIRP cannot distinguish a GPS model
            # from a K10 Basic, so the firmware remains responsible for the
            # module-presence check.
            elif elname == "gps_enabled":
                _mem.gps_enabled = int(element.value)
                _mem.gps_magic = K10_GPS_MAGIC
            elif elname == "gps_timezone":
                _mem.gps_timezone = int(element.value)
                _mem.gps_magic = K10_GPS_MAGIC
            elif elname == "clock_mode":
                _mem.clock_mode = 0xC0 + int(element.value)
            elif elname == "gps_dst":
                _mem.gps_dst = int(element.value)
                _mem.gps_magic = K10_GPS_MAGIC

            elif elname == "keypad_map":
                _mem.keypad_map = int(element.value)

            # MyCall station callsign, NUL-padded as the firmware writes it
            elif elname == "my_call":
                call = k10_my_call(element.value)
                _mem.my_call = call.ljust(K10_MY_CALL_LEN, "\x00")

            # mic_bar
            elif elname == "mic_bar":
                _mem.mic_bar = int(element.value)

            # Batterie txt
            elif elname == "battery_text":
                _mem.battery_text = int(element.value)

            # Tail tone elimination
            elif elname == "ste":
                _mem.ste = int(element.value)

            # VFO Open
            #elif elname == "freq_mode_allowed":
            #    _mem.freq_mode_allowed = int(element.value)

            # Current State
            elif elname == "current_state":
                _mem.current_state = (int(_mem.current_state) & 0xF8) | (int(element.value) & 7)


            # Beep control
            elif elname == "button_beep":
                _mem.button_beep = int(element.value)

            # Scan resume mode
            elif elname == "scan_resume_mode":
                _mem.scan_resume_mode = int(element.value)

            # Keypad lock
            elif elname == "key_lock":
                _mem.key_lock = int(element.value)

            # Auto keypad lock
            elif elname == "auto_keypad_lock":
                _mem.auto_keypad_lock = int(element.value)

            # Power on display mode
            elif elname == "welcome_mode":
                _mem.power_on_dispmode = int(element.value)

            elif elname.startswith("dbm_corr_"):
                if self.upload_advanced:
                    i = int(elname.split("_")[-1])
                    _mem.dbm_corr[i] = int(element.value)

#            elif elname == "password":
#                if element.value.get_value() is None or element.value == "":
#                    _mem.password = 0xFFFFFFFF
#                else:
#                    _mem.password = int(element.value)

            # Reminding of end of talk
            elif elname == "roger_beep":
                _mem.roger_beep = int(element.value)

            # Repeater tail tone elimination
            elif elname == "rp_ste":
                _mem.rp_ste = int(element.value)

            # Logo string 1
            elif elname == "logo1":
                bts = str(element.value).rstrip("\x20\xff\x00")+"\x00"*12
                _mem.logo_line1 = bts[0:12]+"\x00\xff\xff\xff"

            # Logo string 2
            elif elname == "logo2":
                bts = str(element.value).rstrip("\x20\xff\x00")+"\x00"*12
                _mem.logo_line2 = bts[0:12]+"\x00\xff\xff\xff"

            # unlock settings

            # FLOCK
            elif elname == "int_flock":
                _mem.int_flock = int(element.value)

#            # 350TX
#            elif elname == "int_350tx":
#                _mem.int_350tx = int(element.value)

            # KILLED
            elif elname == "int_KILLED":
                _mem.int_KILLED = int(element.value)

#            # 200TX
#            elif elname == "int_200tx":
#                _mem.int_200tx = int(element.value)

#            # 500TX
#            elif elname == "int_500tx":
#                _mem.int_500tx = int(element.value)

            # 350EN
            elif elname == "int_350en":
                _mem.int_350en = int(element.value)

            # SCREN
            elif elname == "int_scren":
                _mem.int_scren = int(element.value)

            # battery type
            elif elname == "Battery_type":
                if self.upload_advanced:
                    _mem.Battery_type = K10_BATTERY_TYPE

            # set low_power f4hwn
            elif elname == "set_pwr":
                _mem.set_pwr = int(element.value)

            # set ptt f4hwn
            elif elname == "set_ptt":
                _mem.set_ptt = int(element.value)

            # set tot f4hwn
            elif elname == "set_tot":
                _mem.set_tot = int(element.value)

            # set eot f4hwn
            elif elname == "set_eot":
                _mem.set_eot = int(element.value)

            # set_contrast f4hwn
            elif elname == "set_contrast":
                _mem.set_contrast = int(element.value)

            # set inv f4hwn
            elif elname == "set_inv":
                _mem.set_inv = int(element.value)

            # set lck f4hwn
            elif elname == "set_lck":
                _mem.set_lck = int(element.value) << 1

            # set met f4hwn
            elif elname == "set_met":
                _mem.set_met = int(element.value)

            # set gui f4hwn
            elif elname == "set_gui":
                _mem.set_gui = int(element.value)

            # set font f4hwn
            elif elname == "set_fnt":
                _mem.set_fnt = int(element.value)

            # set tmr f4hwn
            elif elname == "set_tmr":
                _mem.set_tmr = int(element.value)

            # set off f4hwn
            elif elname == "set_off_tmr":
                _mem.set_off_tmr = int(element.value)

            # set nfm f4hwn
            elif elname == "set_nfm":
                _mem.set_nfm = int(element.value)

            # set rxa f4hwn
            elif elname == "set_rxa_fm":
                _mem.set_rxa_fm = int(element.value)

            elif elname == "set_rxa_am":
                _mem.set_rxa_am = int(element.value)

            # set rxg f4hwn
            elif elname == "set_rxg":
                _mem.set_rxg = int(element.value)

            # set key f4hwn
            elif elname == "set_key":
                _mem.set_key = int(element.value)

            # set scn f4hwn
            elif elname == "set_scn":
                _mem.set_scn = f4hwn_set_scn_to_storage(element.value)

            # set sav f4hwn
            elif elname == "set_sav":
                _mem.set_sav = int(element.value)

            # set menu lock f4hwn
            elif elname == "set_menu_lock":
                _mem.set_menu_lock = int(element.value)

            # fm radio
            for i in range(1, FM_CHANNELS_MAX + 1):
                freqname = "FM_" + str(i)
                if elname == freqname:
                    val = str(element.value).strip()
                    try:
                        val2 = int(float(val)*10)
                    except Exception:
                        val2 = 0xffff

                    if val2 < FMMIN*10 or val2 > FMMAX*10:
                        val2 = 0xffff
#                        raise errors.InvalidValueError(
#                                "FM radio frequency should be a value "
#                                "in the range %.1f - %.1f" % (FMMIN , FMMAX))
                    _mem.fmfreq[i-1] = val2

            # dtmf settings
            if elname == "dtmf_side_tone":
                _mem.dtmf.side_tone = int(element.value)

            elif elname == "dtmf_separate_code":
                _mem.dtmf.separate_code = str(element.value)

            elif elname == "dtmf_group_call_code":
                _mem.dtmf.group_call_code = element.value

            elif elname == "dtmf_decode_response":
                _mem.dtmf.decode_response = int(element.value)

            elif elname == "dtmf_auto_reset_time":
                _mem.dtmf.auto_reset_time = int(element.value)

            elif elname == "dtmf_preload_time":
                _mem.dtmf.preload_time = int(int(element.value)/10)

            elif elname == "dtmf_first_code_persist_time":
                _mem.dtmf.first_code_persist_time = int(int(element.value)/10)

            elif elname == "dtmf_hash_persist_time":
                _mem.dtmf.hash_persist_time = int(int(element.value)/10)

            elif elname == "dtmf_code_persist_time":
                _mem.dtmf.code_persist_time = \
                        int(int(element.value)/10)

            elif elname == "dtmf_code_interval_time":
                _mem.dtmf.code_interval_time = \
                        int(int(element.value)/10)

            elif elname == "dtmf_permit_remote_kill":
                _mem.dtmf.permit_remote_kill = \
                        int(element.value)

            elif elname == "dtmf_dtmf_local_code":
                k = str(element.value).rstrip("\x20\xff\x00") + "\x00"*3
                _mem.dtmf.local_code = k[0:3]

            elif elname == "dtmf_dtmf_up_code":
                k = str(element.value).strip("\x20\xff\x00") + "\x00"*16
                _mem.dtmf.up_code = k[0:16]

            elif elname == "dtmf_dtmf_down_code":
                k = str(element.value).rstrip("\x20\xff\x00") + "\x00"*16
                _mem.dtmf.down_code = k[0:16]

            elif elname == "dtmf_kill_code":
                k = str(element.value).strip("\x20\xff\x00") + "\x00"*5
                _mem.dtmf.kill_code = k[0:5]

            elif elname == "dtmf_revive_code":
                k = str(element.value).strip("\x20\xff\x00") + "\x00"*5
                _mem.dtmf.revive_code = k[0:5]

            elif elname == "live_DTMF_decoder":
                _mem.live_DTMF_decoder = int(element.value)

            # scanlist stuff
            if elname == "slDef":
                selected = SCANLIST_SELECT_VALUES[int(element.value)]
                _mem.sl.slDef = selected
                # On boot, resume mode 1 restores the list from A00F.
                _mem.current_state = (int(_mem.current_state) & 7) | (selected << 3)

            elif elname == "slPriorEnab":
                _mem.sl.slPriorEnab = int(element.value)

            elif elname == "slPriorCh1":
                _mem.sl.slPriorCh1 = int(element.value)

            elif elname == "slPriorCh2":
                _mem.sl.slPriorCh2 = int(element.value)

            elif elname.startswith("scanmix_list_"):
                continue

            elif elname.startswith("listname"):
                idx = int(elname.replace("listname", ""))
                if 0 <= idx < (MR_CHANNELS_LIST - 1):
                    val_str = str(element.value)  # Plus de strip()

                    if val_str:  # Si non vide
                        val_bytes = val_str.encode('ascii', 'ignore')[:3]
                        val_bytes = val_bytes + b'\x20' * (4 - len(val_bytes))
                    else:  # Si vide, remplir avec 0xFF
                        val_bytes = b'\xFF' * 4

                    _mem.listname[idx].name = val_bytes

            # Shortcuts

            if elname == "key1_shortpress_action":
                _mem.key1_shortpress_action = int(element.value)

            elif elname == "key1_longpress_action":
                _mem.key1_longpress_action = int(element.value)

            elif elname == "key2_shortpress_action":
                _mem.key2_shortpress_action = int(element.value)

            elif elname == "key2_longpress_action":
                _mem.key2_longpress_action = int(element.value)

            elif elname == "key3_shortpress_action":
                _mem.key3_shortpress_action = int(element.value)

            elif elname == "key3_longpress_action":
                _mem.key3_longpress_action = int(element.value)

            elif elname == "keyM_longpress_action":
                _mem.keyM_longpress_action = int(element.value)

# this change to send power level chan in the calibration but under macos it give error
# bugfix calibration : remove the comment on next 2 line:
#            elif elname == "upload_calibration":
#                self._upload_calibration = bool(element.value)



    def get_settings(self):
        _mem = self._memobj
        state7_erased = f4hwn_state7_erased(_mem)

# add menu firmware with version and option display if version 3.0 and up
        ValFirm = "Firmware : " + self.FIRMWARE_VERSION
        Compair1 = "F4HWN v5.0"

        if self.FIRMWARE_VERSION == "":
            ValFirm = "Firmware : Only when read from the radio "

        else:
            FIRMWARE_VERSION_RADIO = self.FIRMWARE_VERSION
            ValFirm = ValFirm


        basic = RadioSettingGroup("basic", "Basic Settings")
        advanced = RadioSettingGroup("advanced", "Advanced Settings")
        keya = RadioSettingGroup("keya", "Programmable Keys")
        gps = RadioSettingGroup("gps", "GPS Settings")
        aprs = RadioSettingGroup("aprs", "APRS Settings")
        dtmf = RadioSettingGroup("dtmf", "DTMF Settings")
#        dtmfc = RadioSettingGroup("dtmfc", "DTMF Contacts")
        scanl = RadioSettingGroup("scn", "Scan Lists")
        scanmix = RadioSettingGroup("scnmix", "Mixed Scan Lists")
        unlock = RadioSettingGroup("unlock", "Unlock Settings")
        fmradio = RadioSettingGroup("fmradio", "FM Broadcast Receiver")
        calibration = RadioSettingGroup("calibration", "Calibration")
        help_user = RadioSettingGroup("help_user", "Help For User")

        roinfo = RadioSettingGroup("roinfo", "Driver Information + Link WEB")
        top = RadioSettings()

        top.append(basic)
        top.append(advanced)
        top.append(keya)
        top.append(gps)
        top.append(aprs)
        top.append(dtmf)
        top.append(scanl)
        top.append(scanmix)
        top.append(unlock)
        top.append(fmradio)
        top.append(roinfo)
        # K10 factory calibration is a device-specific, write-protected 4 KiB
        # sector at physical 0x020000. The firmware exposes its first 512 bytes
        # at 0xB000 only as a historical compatibility window. Keep calibration
        # editing out of CHIRP; factory backup/restore belongs to UV Studio and
        # the radio-local BatCal override is intentionally not mapped here.


        # helper function
        def append_label(radio_setting, label, descr=""):
            if not hasattr(append_label, 'idx'):
                append_label.idx = 0

            val = RadioSettingValueString(len(descr), len(descr), descr)
            val.set_mutable(False)
            rs = RadioSetting("label" + str(append_label.idx), label, val)
            append_label.idx += 1
            radio_setting.append(rs)

        # Programmable keys
        def get_action(action_num, erased_default=0):
            """Match settings.c defaults and use the stored ID, not the menu row."""
            action_num = int(action_num)
            if action_num >= 30:
                action_num = erased_default
            elif action_num not in K10_KEYACTION_IDS:
                action_num = 0
            return RadioSettingValueMap(K10_KEYACTIONS, mem_val=action_num)

        val1s = get_action(_mem.key1_shortpress_action, 2)
        rs = RadioSetting("key1_shortpress_action",
                          "Side Key 1 Short Press (F1Shrt)", val1s)
        rs.set_doc('F1Shrt: Select the action to do when pressing F1 key for a ' + \
                   'SHORT time, F1 key is located on the left side, first key under PTT')
        keya.append(rs)

        val1l = get_action(_mem.key1_longpress_action)
        rs = RadioSetting("key1_longpress_action",
                          "Side Key 1 Long Press (F1Long)", val1l)
        rs.set_doc('F1Long: Select the action to do when pressing F1 key for a ' + \
                   'LONG time, F1 key is located on the left side, first key under PTT')
        keya.append(rs)

        val2s = get_action(_mem.key2_shortpress_action, 3)
        rs = RadioSetting("key2_shortpress_action",
                          "Side Key 2 Short Press (F2Shrt)", val2s)
        rs.set_doc('F2Shrt: Select the action to do when pressing F2 key for a ' + \
                   'SHORT time, F2 key is located on the left side, second key under PTT')
        keya.append(rs)

        val2l = get_action(_mem.key2_longpress_action)
        rs = RadioSetting("key2_longpress_action",
                          "Side Key 2 Long Press (F2Long)", val2l)
        rs.set_doc('F2Long: Select the action to do when pressing F2 key for a ' + \
                   'LONG time, F2 key is located on the left side, second key under PTT')
        keya.append(rs)

        val3s = get_action(_mem.key3_shortpress_action)
        rs = RadioSetting("key3_shortpress_action",
                          "Blue Side Key Short Press (F3Shrt)", val3s)
        rs.set_doc('F3Shrt: Select the action for a short press of the blue ' + \
                   'side key specific to the UV-K10 Pro')
        keya.append(rs)

        val3l = get_action(_mem.key3_longpress_action)
        rs = RadioSetting("key3_longpress_action",
                          "Blue Side Key Long Press (F3Long)", val3l)
        rs.set_doc('F3Long: Select the action for a long press of the blue ' + \
                   'side key specific to the UV-K10 Pro')
        keya.append(rs)

        valm = get_action(_mem.keyM_longpress_action)
        rs = RadioSetting("keyM_longpress_action",
                          "Menu Key Long Press (M Long)", valm)
        rs.set_doc('M Long: Select the action to do when pressing M key for a ' + \
                   'LONG time, M key is located below the screen on the left')
        keya.append(rs)

        keypad_map = int(_mem.keypad_map)
        if keypad_map >= len(K10_KEYPAD_MAP_LIST):
            keypad_map = 0
        val = RadioSettingValueList(K10_KEYPAD_MAP_LIST, None, keypad_map)
        rs = RadioSetting("keypad_map", "Physical Key Mapping (KeyMap)", val)
        rs.set_doc('Select K1 for the historical firmware shortcuts or K10 ' + \
                   'for shortcuts matching the UV-K10 Pro key legends.')
        keya.append(rs)

        # GPS settings use their firmware defaults until the 0x5B format
        # marker has been written. The radio itself rejects GPS activation on
        # a K10 Basic when no GNSS module is detected.
        gps_valid = int(_mem.gps_magic) == K10_GPS_MAGIC
        gps_enabled = bool(int(_mem.gps_enabled)) if gps_valid else False
        gps_timezone = int(_mem.gps_timezone) if gps_valid else K10_GPS_TZ_DEFAULT
        if gps_timezone >= len(K10_GPS_TZ_LIST):
            gps_timezone = K10_GPS_TZ_DEFAULT
        gps_dst = bool(int(_mem.gps_dst)) if gps_valid else False
        clock = int(_mem.clock_mode) - 0xC0
        clock = clock if 0 <= clock <= 2 else 1

        val = RadioSettingValueBoolean(gps_enabled)
        rs = RadioSetting("gps_enabled", "GPS", val)
        rs.set_doc('Enable the internal GNSS receiver. This setting is not ' + \
                   'available on a K10 Basic without a GPS module.')
        gps.append(rs)

        val = RadioSettingValueList(K10_GPS_TZ_LIST, None, gps_timezone)
        rs = RadioSetting("gps_timezone", "GPS Time Zone (GpsTZ)", val)
        rs.set_doc('UTC offset applied to the date and time received from GPS.')
        gps.append(rs)

        val = RadioSettingValueBoolean(gps_dst)
        rs = RadioSetting("gps_dst", "GPS Daylight Saving Time (GpsDST)", val)
        rs.set_doc('Manually add one hour for daylight saving time.')
        gps.append(rs)
        gps.append(RadioSetting("clock_mode", "Main display (Clock)",
            RadioSettingValueList(["TIME", "DATE+TIME", "OFF"], current_index=clock)))

        profile = _aprs_require(self._mmap[APRS_ADDRESS:APRS_ADDRESS+APRS_SIZE])
        def aprs_list(name, label, options):
            aprs.append(RadioSetting(name,label,RadioSettingValueList(options,
                current_index=int(_aprs_field(profile,name)))))
        def aprs_text(name, label, maxlen, chars):
            val = RadioSettingValueString(0,maxlen,_aprs_field(profile,name))
            val.set_charset(chars)
            aprs.append(RadioSetting(name,label,val))
        def aprs_int(name,label,lo,hi):
            aprs.append(RadioSetting(name,label,RadioSettingValueInteger(lo,hi,_aprs_field(profile,name))))
        off_on = ["OFF","ON"]
        aprs_list("aprs_enabled","APRS",off_on)
        aprs_int("aprs_freq","APRS frequency (kHz)",18000,999999)
        aprs_list("aprs_power","APPwr",["LOW1","LOW2","LOW3","LOW4","LOW5","MID","HIGH"])
        aprs_list("aprs_bcn","APBcn",["OFF","30s","1m","5m","10m","30m"])
        aprs_list("aprs_source","APPos",["FIXED","GPS"])
        aprs_int("aprs_ssid","SSID",0,15)
        aprs_list("aprs_ack","ACK",off_on)
        aprs_list("aprs_beep","Message beep",off_on)
        aprs_list("aprs_led","Unread LED",["OFF","GREEN","LONG GREEN"])
        aprs_list("aprs_path","Path",["DIRECT","WIDE1-1","WIDE1-1,WIDE2-1","ARISS"])
        aprs_list("aprs_symbol","Symbol",APRS_SYMBOL_CHOICES)
        aprs_text("aprs_comment","Beacon comment",89,APRS_TEXT_CHARS)
        aprs_list("aprs_position_valid","Fixed position configured",off_on)
        aprs_text("aprs_lat","Latitude (DDMM.hhN/S)",8,"0123456789.NS")
        aprs_text("aprs_lon","Longitude (DDDMM.hhE/W)",9,"0123456789.EW")
        aprs_list("aprs_preview","Preview",["OFF","ON NO BACKLIGHT","ON BACKLIGHT"])
        for i,label in enumerate(APRS_FILTER_NAMES):
            aprs_list("aprs_filter_%d"%i,"Receive "+label,off_on)
        aprs_list("aprs_call_tone","CllTon",["TONE1","TONE2","TONE3","TONE4","TONE5"])
        aprs_list("aprs_call_volume","CllVol",["LOW","HIGH"])

        # ----------------- DTMF settings

        tmpval = str(_mem.dtmf.separate_code)
        if tmpval not in DTMF_CODE_CHARS:
            tmpval = '*'
        val = RadioSettingValueString(1, 1, tmpval)
        val.set_charset(DTMF_CODE_CHARS)
        sep_code_setting = RadioSetting("dtmf_separate_code",
                                        "Separate Code", val)
        sep_code_setting.set_doc('Separate Code: ')

        tmpval = str(_mem.dtmf.group_call_code)
        if tmpval not in DTMF_CODE_CHARS:
            tmpval = '#'
        val = RadioSettingValueString(1, 1, tmpval)
        val.set_charset(DTMF_CODE_CHARS)
        group_code_setting = RadioSetting("dtmf_group_call_code",
                                          "Group Call Code", val)
        group_code_setting.set_doc('Group Call Code: ')

        tmpval = min_max_def(_mem.dtmf.first_code_persist_time * 10,
                             30, 1000, 300)
        val = RadioSettingValueInteger(30, 1000, tmpval, 10)
        first_code_per_setting = \
            RadioSetting("dtmf_first_code_persist_time",
                         "First Code Persist Time (ms)", val)
        first_code_per_setting.set_doc('First code persist time: How long to you want the first DTMF ' + \
                                       'will be sent (in milliseconds)')

        tmpval = min_max_def(_mem.dtmf.hash_persist_time * 10, 30, 1000, 300)
        val = RadioSettingValueInteger(30, 1000, tmpval, 10)
        spec_per_setting = RadioSetting("dtmf_hash_persist_time",
                                        "Persist Time (ms)", val)
        spec_per_setting.set_doc('#/* persist time: How long this code # or / or * will be sent (in milliseconds)')

        tmpval = min_max_def(_mem.dtmf.code_persist_time * 10, 30, 1000, 300)
        val = RadioSettingValueInteger(30, 1000, tmpval, 10)
        code_per_setting = RadioSetting("dtmf_code_persist_time",
                                        "Code Persist Time (ms)", val)
        code_per_setting.set_doc('Code persist time: How long the code will be sent (in milliseconds)')

        tmpval = min_max_def(_mem.dtmf.code_interval_time * 10, 30, 1000, 300)
        val = RadioSettingValueInteger(30, 1000, tmpval, 10)
        code_int_setting = RadioSetting("dtmf_code_interval_time",
                                        "Code Interval Time (ms)", val)
        code_int_setting.set_doc('Code interval time: How long to wait between each code sent (in milliseconds)')

        tmpval = str(_mem.dtmf.local_code).upper().strip(
                "\x00\xff\x20")
        for i in tmpval:
            if i in DTMF_CHARS_ID:
                continue
            tmpval = "103"
            break
        val = RadioSettingValueString(3, 3, tmpval if len(tmpval)==3 else "103")
        val.set_charset(DTMF_CHARS_ID)
        ani_id_setting = \
            RadioSetting("dtmf_dtmf_local_code",
                         "Local Code (3 chars 0-9 ABCD) (ANI ID)", val)
        ani_id_setting.set_doc('ANI ID: DTMF communication radio ID')

        tmpval = str(_mem.dtmf.up_code).upper().strip(
                "\x00\xff\x20")
        for i in tmpval:
            if i in DTMF_CHARS_UPDOWN or i == "":
                continue
            else:
                tmpval = "123"
                break
        val = RadioSettingValueString(0, 16, tmpval)
        val.set_charset(DTMF_CHARS_UPDOWN)
        up_code_setting = \
            RadioSetting("dtmf_dtmf_up_code",
                         "Up Code (1-16 chars 0-9 ABCD*#) (UPCode)", val)
        up_code_setting.set_doc('UPCode: DTMF code sent at the beginning of transmission')

        tmpval = str(_mem.dtmf.down_code).upper().strip(
                "\x00\xff\x20")
        for i in tmpval:
            if i in DTMF_CHARS_UPDOWN:
                continue
            else:
                tmpval = "456"
                break
        val = RadioSettingValueString(0, 16, tmpval)
        val.set_charset(DTMF_CHARS_UPDOWN)
        dw_code_setting = \
            RadioSetting("dtmf_dtmf_down_code",
                         "Down Code (1-16 chars 0-9 ABCD*#) (DWCode)", val)
        dw_code_setting.set_doc('DWCode: DTMF code sent at the end of a transmission')

        val = RadioSettingValueBoolean(_mem.dtmf.side_tone)
        dtmf_side_tone_setting = \
            RadioSetting("dtmf_side_tone",
                         "DTMF Sidetone On Speaker When Sent (D ST)", val)
        dtmf_side_tone_setting.set_doc('D ST: DTMF side tone switch, lets you hear transmitted ' + \
                                       'tones in the radio speaker')

        tmpval = list_def(_mem.dtmf.decode_response,
                          DTMF_DECODE_RESPONSE_LIST, 0)
        val = RadioSettingValueList(DTMF_DECODE_RESPONSE_LIST, None, tmpval)
        dtmf_resp_setting = RadioSetting("dtmf_decode_response",
                                         "Decode Response (D Resp)", val)
        dtmf_resp_setting.set_doc('D Resp: DTMF decoding response')

        tmpval = min_max_def(_mem.dtmf.auto_reset_time, 5, 60, 10)
        val = RadioSettingValueInteger(5, 60, tmpval)
        d_hold_setting = RadioSetting("dtmf_auto_reset_time",
                                      "Auto Reset Time (s) (D Hold)", val)
        d_hold_setting.set_doc('D Hold: DTMF auto reset time')

        # D Prel
        tmpval = min_max_def(_mem.dtmf.preload_time * 10, 30, 990, 300)
        val = RadioSettingValueInteger(30, 990, tmpval, 10)
        d_prel_setting = RadioSetting("dtmf_preload_time",
                                      "Pre-Load Time (ms) (D Prel)", val)
        d_prel_setting.set_doc('D Prel: DTMF pre-load time')

        # D LIVE
        val = RadioSettingValueBoolean(_mem.live_DTMF_decoder)
        d_live_setting = \
            RadioSetting("live_DTMF_decoder", "Displays DTMF codes"
                         " received in the middle of the screen (D Live)", val)
        d_live_setting.set_doc('D Live: Displays DTMF codes received by radio in the middle of the screen')

        val = RadioSettingValueBoolean(_mem.dtmf.permit_remote_kill)
        perm_kill_setting = RadioSetting("dtmf_permit_remote_kill",
                                         "Permit Remote Kill", val)

        tmpval = str(_mem.dtmf.kill_code).upper().strip(
                "\x00\xff\x20")
        for i in tmpval:
            if i in DTMF_CHARS_KILL:
                continue
            else:
                tmpval = "77777"
                break
        if not len(tmpval) == 5:
            tmpval = "77777"
        val = RadioSettingValueString(5, 5, tmpval)
        val.set_charset(DTMF_CHARS_KILL)
        kill_code_setting = RadioSetting("dtmf_kill_code",
                                         "Kill Code (5 chars 0-9 ABCD)", val)

        tmpval = str(_mem.dtmf.revive_code).upper().strip(
                "\x00\xff\x20")
        for i in tmpval:
            if i in DTMF_CHARS_KILL:
                continue
            else:
                tmpval = "88888"
                break
        if not len(tmpval) == 5:
            tmpval = "88888"
        val = RadioSettingValueString(5, 5, tmpval)
        val.set_charset(DTMF_CHARS_KILL)
        rev_code_setting = RadioSetting("dtmf_revive_code",
                                        "Revive Code (5 chars 0-9 ABCD)", val)

        val = RadioSettingValueBoolean(_mem.int_KILLED)
        killed_setting = RadioSetting("int_KILLED", "DTMF Kill Lock", val)

        # ----------------- Scan Lists

        scanlist_select_list = self._get_scanlist_select_display_list()
        try:
            tmpscanl = SCANLIST_SELECT_VALUES.index(int(_mem.sl.slDef))
        except ValueError:
            tmpscanl = 0
        val = RadioSettingValueList(scanlist_select_list, None, tmpscanl)
        rs = RadioSetting("slDef", "Default Scan Lists (ScList)", val)
        rs.set_doc('ScList: Selects which lists are used by the memory scan\n' + \
                    '* LIST [1] to LIST [24]\n' + \
                    '* MIX : Selected combination of scan lists\n' + \
                    '* ALL : All channels (except OFF)\n')
        scanl.append(rs)

        scan_mix_mask = self._get_scan_mix_mask()
        scan_mix_values = []
        for i in range(MR_CHANNELS_LIST - 1):
            name = self._get_scanlist_name(i)
            label = f"{i + 1:02d}"
            if name:
                label += f" ({name[:3]})"

            val = RadioSettingValueBoolean(bool(scan_mix_mask & (1 << i)))
            scan_mix_values.append(val)
            rs = RadioSetting(f"scanmix_list_{i}", label, val)
            rs.set_doc(f'Include scan list {i + 1:02d} in MIX')
            scanmix.append(rs)

        def validate_scan_mix(requested_value, current_value):
            if requested_value:
                return True
            if any(bool(value) for value in scan_mix_values
                   if value is not current_value):
                return False
            return True

        for value in scan_mix_values:
            value.set_validate_callback(
                lambda requested_value, current_value=value:
                    validate_scan_mix(requested_value, current_value))

        val = RadioSettingValueBoolean(_mem.sl.slPriorEnab)
        rs = RadioSetting("slPriorEnab", "Priority Channel Scan", val)
        rs.set_doc('Does scan use Priority Channels')
        scanl.append(rs)

        ch_list = []
        for ch in range(1, MR_CHANNELS_MAX + 1):
            ch_list.append("Channel M" + str(ch))
        ch_list.append("None")

        tmpch = list_def(_mem.sl.slPriorCh1, ch_list, MR_CHANNELS_MAX)
        val = RadioSettingValueList(ch_list, None, tmpch)
        rs = RadioSetting("slPriorCh1", "Priority Channel 1", val)
        rs.set_doc('Priority channel 1: Select the channel you want for Priority Channel 1')
        scanl.append(rs)

        tmpch = list_def(_mem.sl.slPriorCh2, ch_list, MR_CHANNELS_MAX)
        val = RadioSettingValueList(ch_list, None, tmpch)
        rs = RadioSetting("slPriorCh2", "Priority Channel 2", val)
        rs.set_doc('Priority channel 2: Select the channel you want for Priority Channel 2')
        scanl.append(rs)

        # List names (24 entries)
        for i in range(MR_CHANNELS_LIST - 1):
            # Get the character array object from memory
            name_obj = _mem.listname[i].name

            valid_bytes = []
            # Iterate through each element in the character array
            for char_element in name_obj:
                # Explicitly cast the charDataElement to an integer to avoid TypeError
                val = int(char_element)

                # Filter for printable ASCII characters only (32-126)
                if 32 <= val <= 126:
                    valid_bytes.append(val)

            # Decode the valid bytes to a string and strip whitespace
            listname = bytes(valid_bytes).decode('ascii', errors='ignore').strip()

            # Create the CHIRP setting object
            val = RadioSettingValueString(0, 3, listname)
            listname_setting = RadioSetting(
                f"listname{i}",
                f"Scan List Name {i+1}",
                val
            )
            listname_setting.set_doc(
                f'Name for scan list {i+1}\n'
                f'Maximum 3 characters'
            )
            scanl.append(listname_setting)

    # basic.append(listname_setting)

        # ----------------- Basic settings

        ch_list = []
        for ch in range(1, MR_CHANNELS_MAX + 1):
            ch_list.append("Channel M" + str(ch))
        for bnd in range(1, 8):
            ch_list.append("Band F" + str(bnd))
        tmpfreq0 = list_def(_mem.ScreenChannel_A, ch_list, 0)
        val = RadioSettingValueList(ch_list, None, tmpfreq0)
        freq0_setting = RadioSetting("VFO_A_chn",
                                     "VFO A Current Channel/Band", val)
        freq0_setting.set_doc('VFO A current channel/band: To select what is displayed on the VFO A\n' + \
                              '* CHANNEL number M1-M1024\n' + \
                              '* BAND F1-F7\n' + \
                              'look at the correspondence between memory and frequency in the memory tab')

        tmpfreq1 = list_def(_mem.ScreenChannel_B, ch_list, 0)
        val = RadioSettingValueList(ch_list, None, tmpfreq1)
        freq1_setting = RadioSetting("VFO_B_chn",
                                      "VFO B Current Channel/Band", val)
        freq1_setting.set_doc('VFO B current channel/band: To select what is displayed in the VFO B\n' + \
                              '* CHANNEL number M1-M1024\n' + \
                              '* BAND F1-F7\n' + \
                              'look at the correspondence between memory and frequency in the memory tab')

        tmptxvfo = list_def(_mem.TX_VFO, TX_VFO_LIST, 0)
        val = RadioSettingValueList(TX_VFO_LIST, None, tmptxvfo)
        tx_vfo_setting = RadioSetting("TX_VFO", "Main VFO", val)
        tx_vfo_setting.set_doc('Main VFO: To select which VFO is active, ' + \
                               '( A at the top, B at the bottom ) ')


        # Set_Low_Power f4hwn
        tmpsetpwr = 0 if state7_erased else list_def(_mem.set_pwr, SET_LOW_LIST, 0)
        val = RadioSettingValueList(SET_LOW_LIST, current_index=tmpsetpwr)
        SetPwrSetting = RadioSetting("set_pwr", "Define Power Value when User selection is selected in POWER (SetPwr)", val)
        SetPwrSetting.set_doc('SetPwr: This is the level TX power when (Power) is set to User,.\n' + \
                              '(see the "Power" column in the memories tab to set the TX level for each channel), ' + \
                              'if the User level is select, it will use this TX power level ')

        # Set_Ptt f4hwn
        tmpsetptt = 0 if state7_erased else list_def(_mem.set_ptt, SET_PTT_LIST, 0)
        val = RadioSettingValueList(SET_PTT_LIST, current_index=tmpsetptt)
        SetPttSetting = RadioSetting("set_ptt", "Ptt Mode: Set PTT Key Operating Mode (SetPTT)", val)
        SetPttSetting.set_doc('SetPTT:\n' + \
                              '* CLASSIC : press and hold to transmit, release to stop the transmission.\n' + \
                              '* ONEPUSH : press once to transmit, no need to hold.\n' + \
                              '       Simply press once to start transmission, and press a second time to stop.\n' + \
                              ' No more finger cramps :) ')

        # Set_tot f4hwn
        tmpsettot = list_def(_mem.set_tot, SET_TOT_EOT_LIST, 0)
        val = RadioSettingValueList(SET_TOT_EOT_LIST, current_index=tmpsettot)
        SetTotSetting = RadioSetting("set_tot", "Set TX Timeout Indicator (SetTOT)", val)
        SetTotSetting.set_doc('SetTOT: Indication of the TX timeout\n' + \
                                '* NONE : no information\n' + \
                                '* SOUND : audio information\n' + \
                                '* VISUAL : screen blinking\n' + \
                                '* ALL : audio and screen blinking')

        # Set_eot f4hwn
        tmpseteot = list_def(_mem.set_eot, SET_TOT_EOT_LIST, 0)
        val = RadioSettingValueList(SET_TOT_EOT_LIST, current_index=tmpseteot)
        SetEotSetting = RadioSetting("set_eot", "Set End Of Transmission Indicator (SetEOT)", val)
        SetEotSetting.set_doc('SetEOT: End Of Transmission indication\n' + \
                                '* NONE : no information\n' + \
                                '* SOUND : audio information\n' + \
                                '* VISUAL : screen blinking\n' + \
                                '* ALL : audio and screen blinking')

        # Set_contrast f4hwn
        tmpcontrast = min_max_def(_mem.set_contrast, 0, 15, 11)
        val = RadioSettingValueInteger(0, 15, tmpcontrast)
        contrastSetting = RadioSetting("set_contrast", "Set Contrast Level (SetCtr)", val)
        contrastSetting.set_doc('SetCtr: Set the display contrast level from 0 to 15, default is 10')

        # Set_inv f4hwn
        tmpsetinv = list_def(_mem.set_inv, SET_OFF_ON_LIST, 0)
        val = RadioSettingValueList(SET_OFF_ON_LIST, current_index=tmpsetinv)
        SetInvSetting = RadioSetting("set_inv", "Invert Display (SetInv)", val)
        SetInvSetting.set_doc('SetInv: black text on light background or light text on black background\n' + \
                              '* OFF : black text (default)\n' + \
                              '* ON : light text')

        # Set_lck, uses
        tmpsetlck = (int(_mem.set_lck) >> 1) if not state7_erased else 0
        val = RadioSettingValueList(SET_LCK_LIST, current_index=tmpsetlck)
        SetLckSetting = RadioSetting("set_lck", "Keypad Lock Scope (SetLck)", val)
        SetLckSetting.set_doc("Lock the keypad or the keypad and PTT.")
        # Set_met f4hwn
        tmpsetmet = list_def(_mem.set_met, SET_MET_LIST, 0)
        val = RadioSettingValueList(SET_MET_LIST, current_index=tmpsetmet)
        SetMetSetting = RadioSetting("set_met", "S-Meter Display Style (SetMet)", val)
        SetMetSetting.set_doc('SetMet: Change the style of the S-meter display\n' + \
                              '* CLASSIC : classic display\n' + \
                              '* TINY : smaller display')
        # Set_gui f4hwn
        tmpsetgui = list_def(_mem.set_gui, SET_MET_LIST, 0)
        val = RadioSettingValueList(SET_MET_LIST, current_index=tmpsetgui)
        SetGuiSetting = RadioSetting("set_gui", "Display Text Style (SetGUI)", val)
        SetGuiSetting.set_doc('SetGUI: Change the display text style\n' + \
                              '* CLASSIC : normal font\n' + \
                              '* TINY : smaller font')

        # Set_fnt f4hwn
        tmpsetfnt = list_def(_mem.set_fnt, SET_FNT_LIST, 0)
        val = RadioSettingValueList(SET_FNT_LIST, current_index=tmpsetfnt)
        SetFntSetting = RadioSetting("set_fnt", "Display Font (SetFnt)", val)
        SetFntSetting.set_doc('SetFnt: Select the text and big-digit font families')

        # Set_tmr f4hwn
        tmpsettmr = list_def(_mem.set_tmr, SET_OFF_ON_LIST, 0)
        val = RadioSettingValueList(SET_OFF_ON_LIST, current_index=tmpsettmr)
        SetTmrSetting = RadioSetting("set_tmr", "Set Timer (SetTmr)", val)
        SetTmrSetting.set_doc('SetTmr: To enable or disable the timer on transmit and receive (on the left of the status bar...)\n' + \
                              '* OFF : Disable \n' + \
                              '* ON : Enable ')

        # Set_off f4hwn
        tmpsetoff = list_def(_mem.set_off_tmr, SET_OFF_TMR_LIST, 0)
        val = RadioSettingValueList(SET_OFF_TMR_LIST, current_index=tmpsetoff)
        SetOffSetting = RadioSetting("set_off_tmr", "Set Off (SetOff)", val)
        SetOffSetting.set_doc('SetOff: Put the radio in battery save, when no RX or keypress \n' + \
                              'To inform you that the radio is in this mode, the Led will flashing in RED \n' + \
                              'the Display will be OFF and hardware go in sleepmode')

        # Set_NFM f4hwn
        tmpsetnfm = list_def(_mem.set_nfm, SET_NFM_LIST, 0)
        val = RadioSettingValueList(SET_NFM_LIST, current_index=tmpsetnfm)
        SetNFMSetting = RadioSetting("set_nfm", "Set NFM (SetNFM)", val)
        SetNFMSetting.set_doc('SetNFM: Set Narrow FM bandwidth \n' + \
                              '* 12.5 kHz \n' + \
                              '* 6.25 kHz')

        # Set_RXA f4hwn
        tmpsetrxafm = list_def(_mem.set_rxa_fm, SET_RXA_FM_LIST, 0)
        val = RadioSettingValueList(SET_RXA_FM_LIST, current_index=tmpsetrxafm)
        SetRxAFMSetting = RadioSetting("set_rxa_fm", "Set RxA (SetRxA) FM", val)
        SetRxAFMSetting.set_doc('SetRxA: Set Rx FM Audio profile \n' + \
                              '* FLAT \n' + \
                              '* CLEAN \n' + \
                              '* MID \n' + \
                              '* BOOST \n' + \
                              '* MAX')

        tmpsetrxaam = list_def(_mem.set_rxa_am, SET_RXA_AM_LIST, 0)
        val = RadioSettingValueList(SET_RXA_AM_LIST, current_index=tmpsetrxaam)
        SetRxAAMSetting = RadioSetting("set_rxa_am", "Set RxA (SetRxA) AM", val)
        SetRxAAMSetting.set_doc('SetRxA: Set Rx FM Audio profile \n' + \
                              '* TIGHT \n' + \
                              '* CLEAN \n' + \
                              '* OPEN')

        # Set_RXG f4hwn
        tmpsetrxg = list_def(_mem.set_rxg, SET_OFF_ON_LIST, 1)
        val = RadioSettingValueList(SET_OFF_ON_LIST, current_index=tmpsetrxg)
        SetRxGSetting = RadioSetting("set_rxg", "RX Noise Gate (SetRxG)", val)
        SetRxGSetting.set_doc('SetRxG: RX audio noise gate\n' + \
                              '* OFF : keeps very weak modulation audible\n' + \
                              '* ON : mutes the hiss between words (default)\n' + \
                              'Always ON while the RX compander is active')

        # Set_KEY f4hwn
        tmpsetkey = list_def(_mem.set_key, SET_KEY_LIST, 0)
        val = RadioSettingValueList(SET_KEY_LIST, current_index=tmpsetkey)
        SetKEYSetting = RadioSetting("set_key", "Set KEY (SetKey)", val)
        SetKEYSetting.set_doc('SetKey: Set KEY to enable RescueOps mode')


        # Set_Scn f4hwn
        tmpsetscn = 0 if state7_erased else f4hwn_set_scn_to_menu(_mem.set_scn)
        val = RadioSettingValueList(SET_SCN_LIST, current_index=tmpsetscn)
        SetScnSetting = RadioSetting("set_scn", "Set Scn (SetScn)", val)
        SetScnSetting.set_doc('SetScn : Set Scan mode\n' + \
                              '* NORMAL : classic scan mode, checks each channel or frequency with the usual full tune.\n' + \
                              '* FAST : faster scan mode using a quick signal precheck before the full tune.')

        # Set_Sav f4hwn
        tmpsetsav = 0 if state7_erased else list_def(_mem.set_sav, SET_SAV_LIST, 0)
        val = RadioSettingValueList(SET_SAV_LIST, current_index=tmpsetsav)
        SetSavSetting = RadioSetting("set_sav", "Set Sav (SetSav)", val)
        SetSavSetting.set_doc('SetSav : Set Saver mode\n' + \
                              '* OFF : none.\n' + \
                              '* LOGO : show startup LOGO.\n' + \
                              '* LOGO+ : show startup LOGO with horizontal scroll.\n' + \
                              '* MATRIX : show the matrix.')

        # Set_Menu_Lock f4hwn
        tmpsetmenulock = list_def(_mem.set_menu_lock, SET_OFF_ON_LIST, 0)
        val = RadioSettingValueList(SET_OFF_ON_LIST, current_index=tmpsetmenulock)
        SetMenuLockSetting = RadioSetting("set_menu_lock", "Set RescueOps", val)
        SetMenuLockSetting.set_doc('Enable or disable RescueOps mode')

        tmpsq = min_max_def(_mem.squelch, 0, 9, 1)
        val = RadioSettingValueInteger(0, 9, tmpsq)
        squelch_setting = RadioSetting("squelch", "Squelch (Sql)", val)
        squelch_setting.set_doc('Sql: Squelch sensitivity level from 0 to 9, 0 to disable squelch')

        ch_list = []
        for ch in range(1, MR_CHANNELS_MAX + 1):
            ch_list.append("Channel M" + str(ch))

        tmpc = list_def(_mem.sl.call_channel, ch_list, 0)
        val = RadioSettingValueList(ch_list, None, tmpc)
        call_channel_setting = RadioSetting("call_channel", "One-Key Call Channel (1 Call)", val)
        call_channel_setting.set_doc('1 Call: One-key call channel, lets you quickly switch to the ' + \
                                     'designed channel with the "9 Call" key ')

        val = RadioSettingValueBoolean(_mem.key_lock)
        keypad_lock_setting = RadioSetting("key_lock", "Keypad Locked", val)
        keypad_lock_setting.set_doc('Keypad locked: Lock the keypad now')

        tmpval = list_def(_mem.auto_keypad_lock, AUTO_KEYPAD_LOCK_LIST, 1)
        val = RadioSettingValueList(AUTO_KEYPAD_LOCK_LIST, None, tmpval)
        auto_keypad_lock_setting = RadioSetting("auto_keypad_lock", "Auto Lock Keypad After Delay (KeyLck)", val)
        auto_keypad_lock_setting.set_doc('KeyLck: Keypad lock\n' + \
                                         'OFF (no keypad lock)\n' \
                                         'or Delay (from 15s to 10m) of inactivity')

        tmptot = list_def(_mem.max_talk_time,  TALK_TIME_LIST, 1)
        val = RadioSettingValueList(TALK_TIME_LIST, None, tmptot)
        tx_t_out_setting = RadioSetting("tot", "Max TX Timeout (TxTOut)", val)
        tx_t_out_setting.set_doc('TxTOut: Select the TX time limit\n' + \
                                 'See option (SetTOT) of F4HWN')

        tmpbatsave = list_def(_mem.battery_save, BATSAVE_LIST, 5)
        val = RadioSettingValueList(BATSAVE_LIST, None, tmpbatsave)
        bat_save_setting = RadioSetting("battery_save", "Battery Saver (BatSav)", val)
        bat_save_setting.set_doc('BatSav: Battery saver option, ratio between active time and sleep time')

        tmpmicgain = list_def(_mem.mic_gain, MIC_GAIN_LIST, 2)
        val = RadioSettingValueList(MIC_GAIN_LIST, None, tmpmicgain)
        mic_gain_setting = RadioSetting("mic_gain", "Mic Gain (Mic)", val)
        mic_gain_setting.set_doc('Mic: Set the microphone sensitivity level (Gain)')

        val = RadioSettingValueBoolean(_mem.mic_bar)
        mic_bar_setting = RadioSetting("mic_bar", "Microphone Level Bar Display (MicBar)", val)
        mic_bar_setting.set_doc('MicBar: Display the microphone level bar while transmitting')
        tmpchdispmode = list_def(_mem.channel_display_mode,
                                 CHANNELDISP_LIST, 0)
        val = RadioSettingValueList(CHANNELDISP_LIST, None, tmpchdispmode)
        ch_disp_setting = RadioSetting("channel_display_mode",
                                       "Channel Display Mode (ChDisp)", val)
        ch_disp_setting.set_doc('ChDisp: What to display on screen:\n' + \
                                '* NAME\n' + \
                                '* CHANNEL NUMBER\n' + \
                                '* FREQ\n' + \
                                '* NAME + FREQ')
        tmpdispmode = list_def(min(int(_mem.power_on_dispmode), 4), WELCOME_LIST, 0)
        val = RadioSettingValueList(WELCOME_LIST, None, tmpdispmode)
        p_on_msg_setting = RadioSetting("welcome_mode", "Power On Display Message (POnMsg)", val)
        p_on_msg_setting.set_doc('POnMsg: When powering up the radio, what to display:\n' + \
                                 '* ALL : message line 1 + voltage + sound\n' + \
                                 '* SOUND : beep beep 2 only\n' + \
                                 '* MESSAGE : message lines 1 and 2 only\n' + \
                                 '* VOLTAGE : battery voltage only\n' + \
                                 '* NONE : nothing')



        val = RadioSettingValueString(0, K10_MY_CALL_LEN, k10_my_call(_mem.my_call),
                                      autopad=False,
                                      charset=K10_MY_CALL_CHARS + K10_MY_CALL_CHARS.lower())
        my_call_setting = RadioSetting("my_call", "Station Callsign (MyCall)", val)
        my_call_setting.set_doc('MyCall: the station callsign every app uses (APRS, '
                                'APRS TX, APRS DIGI, CW Mem, Beacon, KISS TNC, Fox hunt).\n'
                                'Up to 10 characters: A-Z, 0-9 and /. APRS sends only\n'
                                '1 to 6 letters or digits (the AX.25 limit): use the APRS\n'
                                'SSID instead of /P. Empty: the menu shows NONE and the\n'
                                'apps show Set MyCall.')

        # Off while the 0xC1 marker is missing, as in the firmware.
        val = RadioSettingValueBoolean(int(_mem.rf_log_magic) == K10_RF_LOG_MAGIC and
                                       int(_mem.rf_log) == 1)
        rf_log_setting = RadioSetting("rf_log", "RX/TX Log (RfLog)", val)
        rf_log_setting.set_doc('RfLog: log every RX and TX (frequency, channel, duration,\n'
                               'S-meter or power, battery) in the radio. The RF Log app\n'
                               '(RF LOG key action) and UV Studio show the log. Off by\n'
                               'default; assigning RF LOG to a key no longer turns it on.')

        logo1 = str(_mem.logo_line1).strip("\x20\x00\xff") + "\x00"
        logo1 = _getstring(logo1.encode('ascii', errors='ignore'), 0, 12)
        val = RadioSettingValueString(0, 12, logo1)
        logo1_setting = RadioSetting("logo1", "Message Line 1 (12 characters max)", val)
        logo1_setting.set_doc('Message line 1: The first message line,\n' + \
                              'with a maximum of 12 characters\n' + \
                              'See option (POnMsg) to display it')

        logo2 = str(_mem.logo_line2).strip("\x20\x00\xff") + "\x00"
        logo2 = _getstring(logo2.encode('ascii', errors='ignore'), 0, 12)
        val = RadioSettingValueString(0, 12, logo2)
        logo2_setting = RadioSetting("logo2", "Message Line 2 (12 characters max)", val)
        logo2_setting.set_doc('Message line 2: the second message line,\n' + \
                              'with a maximum of 12 characters\n' + \
                              'See option (POnMsg) to display it')

        tmpbattxt = list_def(_mem.battery_text, BAT_TXT_LIST, 2)
        val = RadioSettingValueList(BAT_TXT_LIST, None, tmpbattxt)
        bat_txt_setting = RadioSetting("battery_text", "Battery Level Display (BatTxt)", val)
        bat_txt_setting.set_doc('BatTxt: Display additional battery info on the status bar\n' + \
                                '* PERCENT : Percentage of remaining power\n' + \
                                '* VOLTAGE : Voltage\n' + \
                                '* NONE : Nothing')
        tmpback = list_def(_mem.backlight_time, BACKLIGHT_LIST, 0)
        val = RadioSettingValueList(BACKLIGHT_LIST, None, tmpback)
        back_lt_setting = RadioSetting("backlight_time", "Backlight Time (BLTime)", val)
        back_lt_setting.set_doc('BLTime: Backlight duration, how long the backlight will stay on\n' + \
                                'after the end of an action')


        tmpback = list_def(_mem.backlight_min, BACKLIGHT_LVL_LIST, 0)
        val = RadioSettingValueList(BACKLIGHT_LVL_LIST, None, tmpback)
        bl_min_setting = RadioSetting("backlight_min", "Minimum Backlight Level (BLMin)", val)
        bl_min_setting.set_doc('BLMin: Minimum backlight brightness, when the screen backlight turns off\n' + \
                               'it will dim to this value')


        tmpback = list_def(_mem.backlight_max, BACKLIGHT_LVL_LIST, 10)
        val = RadioSettingValueList(BACKLIGHT_LVL_LIST, None, tmpback)
        bl_max_setting = RadioSetting("backlight_max", "Maximum Backlight Level (BLMax)", val)
        bl_max_setting.set_doc('BLMax: Maximum backlight brightness, when the screen backlight turns on\n' + \
                               'it will light up to this value')


        tmpback = list_def(_mem.backlight_on_TX_RX, BACKLIGHT_TX_RX_LIST, 0)
        val = RadioSettingValueList(BACKLIGHT_TX_RX_LIST, None, tmpback)
        blt_trx_setting = RadioSetting("backlight_on_TX_RX", "Backlight on TX/RX (BLTxRx)", val)
        blt_trx_setting.set_doc('BLTxRx : Backlight activation on TX or RX or both TX and RX or no backlight at all\n' + \
                                '* OFF : OFF in all cases\n' + \
                                '* TX : turn ON when TX only\n' + \
                                '* RX : ON when RX only\n' + \
                                '* TX/RX : ON when TX and RX')

        if int(_mem.rgb_magic) == K10_RGB_MAGIC:
            rgb_values = (int(_mem.rgb_red), int(_mem.rgb_green),
                          int(_mem.rgb_blue))
        else:
            rgb_values = K10_RGB_DEFAULT

        val = RadioSettingValueInteger(0, 255, rgb_values[0])
        rgb_red_setting = RadioSetting("rgb_red", "Backlight Red (SetRGB)", val)
        rgb_red_setting.set_doc('UV-K10 Pro backlight red component, from 0 to 255.')

        val = RadioSettingValueInteger(0, 255, rgb_values[1])
        rgb_green_setting = RadioSetting("rgb_green", "Backlight Green (SetRGB)", val)
        rgb_green_setting.set_doc('UV-K10 Pro backlight green component, from 0 to 255.')

        val = RadioSettingValueInteger(0, 255, rgb_values[2])
        rgb_blue_setting = RadioSetting("rgb_blue", "Backlight Blue (SetRGB)", val)
        rgb_blue_setting.set_doc('UV-K10 Pro backlight blue component, from 0 to 255.')


        val = RadioSettingValueBoolean(_mem.button_beep)
        beep_setting = RadioSetting("button_beep", "Keypad Beep (Beep)", val)
        beep_setting.set_doc('Beep: Beep sound when a key is pressed')


        tmpalarmmode = list_def(_mem.roger_beep, ROGER_LIST, 0)
        val = RadioSettingValueList(ROGER_LIST, None, tmpalarmmode)
        roger_setting = RadioSetting("roger_beep", "End Of Transmission Beep (Roger)", val)
        roger_setting.set_doc('Roger: Squelch tail eliminator, eliminates noise at the end of a transmission')


        val = RadioSettingValueBoolean(_mem.ste)
        ste_setting = RadioSetting("ste", "Squelch Tail Elimination (STE)", val)
        ste_setting.set_doc('STE: Squelch tail eliminator, eliminates noise at the end of a transmission')

        tmprte = list_def(_mem.rp_ste, RTE_LIST, 0)
        val = RadioSettingValueList(RTE_LIST, None, tmprte)
        rp_ste_setting = RadioSetting("rp_ste", "Repeater Squelch Tail Elimination (RP STE)", val)
        rp_ste_setting.set_doc('RP STE: Repeater squelch tail eliminator')

        tmpvox = min_max_def((_mem.vox_level + 1) * _mem.vox_switch, 0, 10, 0)
        val = RadioSettingValueList(VOX_LIST, None, tmpvox)
        vox_setting = RadioSetting("vox", "Voice-Operated Switch (VOX)", val)
        vox_setting.set_doc('VOX: Voice TX activation sensitivity level')

        tmprxmode = (bool(_mem.crossband) << 1) + bool(_mem.dual_watch)
        val = RadioSettingValueList(RXMODE_LIST, None, tmprxmode)
        rx_mode_setting = RadioSetting("rx_mode", "RX Mode (RxMode)", val)
        rx_mode_setting.set_doc('RxMode:\n' + \
                                '* MAIN ONLY : Transmits and listens on the main frequency (MO)\n' + \
                                '* DUAL RX RESPOND : Listens both frequencies, if signal received on the secondary frequency, it locks to \n' + \
                                'it for a couple of seconds so you can respond to the call (DR)\n' + \
                                '* CROSS BAND : Always transmits on the primary and listens on the secondary frequency (XB)\n' + \
                                '* MAIN TX DUAL RX : Always transmits on the primary, listens to both (DW)')

        #val = RadioSettingValueBoolean(_mem.freq_mode_allowed)
        #freq_mode_allowed_setting = RadioSetting("freq_mode_allowed", "Frequency Mode Allowed", val)
        #freq_mode_allowed_setting.set_doc('Frequency mode allowed')


        tmpscanres = list_def(_mem.scan_resume_mode, SCANRESUME_LIST, 0)
        val = RadioSettingValueList(SCANRESUME_LIST, None, tmpscanres)
        scn_rev_setting = RadioSetting("scan_resume_mode", "Scan Resume Mode (ScnRev)", val)
        scn_rev_setting.set_doc('ScnRev: Scan Resume Mode\n' + \
                                '* CARRIER : Listen X seconds after signal disappears and resume\n' + \
                                '* STOP : After receiving a signal, stop the scan\n' + \
                                '* TIMEOUT : Resume scan after X seconds pause')

        # ----------------- Extra settings

       # Upload Advanced Settings checkbox
        val = RadioSettingValueBoolean(False)

        def validate_upload_advanced(value):
            if value and not self.upload_advanced:
                msg = "This will overwrite advanced settings on the radio."
                ret = wx.MessageBox(msg, "Warning", wx.OK | wx.CANCEL |
                                    wx.CANCEL_DEFAULT | wx.ICON_WARNING)
                value = ret == wx.OK
            self.upload_advanced = value
            return value

        val.set_validate_callback(validate_upload_advanced)
        rs = RadioSetting("upload_advanced", "Upload Advanced Settings", val)
        rs.set_doc('Check this box to upload the advanced settings to the radio.\n'
                   'Covers: the fixed K10 battery profile and S-meter corrections.\n'
                   'Leave unchecked to preserve existing values on the radio.')
        advanced.append(rs)

        # The K10 firmware accepts only enum value 5. Keep the setting visible
        # for clarity, but never map this single-item list back to value 0.
        val = RadioSettingValueList(BATTYPE_LIST, current_index=0)
        bat_type_setting = RadioSetting("Battery_type", "Battery Type (BatTyp)", val)
        bat_type_setting.set_doc('The UV-K10 Pro uses the BP1826SA 2600 mAh ' + \
                                 'battery profile (stored firmware value 5).')

        advanced.append(bat_type_setting)

        # S-meter dBm correction per band
        dBmCorrDefault = [-15, -16, -10, -4, -7, -6, -1]
        band_names = ["Band 1: < 108 MHz", "Band 2: 108 - 137 MHz", "Band 3: 137 - 174 MHz",
                      "Band 4: 174 - 350 MHz", "Band 5: 350 - 400 MHz", "Band 6: 400 - 470 MHz", "Band 7: > 470 MHz"]

        for i, (name, default) in enumerate(zip(band_names, dBmCorrDefault)):
            tmp = int(_mem.dbm_corr[i])
            if tmp not in range(-64, 64):
                tmp = default
            val = RadioSettingValueInteger(-64, 64, tmp)
            rs = RadioSetting(f"dbm_corr_{i}", f"S-meter correction {name} (dBm)", val)
            rs.set_doc(f'S-meter dBm correction for {name}.\n'
                       f'Default: {default} dBm.\n'
                       f'Inject -93 dBm and adjust until display reads -93 dBm.')
            advanced.append(rs)


        # Power on password
#        def validate_password(value):
#            value = value.strip(" ")
#            if value.isdigit():
#                return value.zfill(6)
#            if value != "":
#                raise InvalidValueError("Power on password "
#                                        "can only have digits")
#            return ""

#        pswd_str = str(int(_mem.password)).zfill(6) \
#            if _mem.password < 1000000 else ""
#        val = RadioSettingValueString(0, 6, pswd_str)
#        val.set_validate_callback(validate_password)
#        pswd_setting = RadioSetting("password", "Power on password", val)

        # ----------------- FM radio

        append_label(fmradio, "Channel Memory Radio (MR)", "Frequency (MHz)")

        for i in range(1, FM_CHANNELS_MAX + 1):
            fmfreq = _mem.fmfreq[i-1]/10.0
            freq_name = str(fmfreq)
            if fmfreq < FMMIN or fmfreq > FMMAX:
                freq_name = ""
            rs = RadioSetting("FM_" + str(i), "Ch " + str(i),
                              RadioSettingValueString(0, 5, freq_name))
            rs.set_doc('FM Broadcast frequency: Enter the frequency in MHz, example: 96.9\n' + \
                       'To listen the FM Broadcast band, press F+0 (VFO) or long 0 (Memory), then if you want to scan for\n' + \
                       'stations around, press *. Scan result will erase the existing FM broadcast list.')
            fmradio.append(rs)
            p = FM_NAMES + i*16
            raw = bytes(self._mmap[p:p+16]) if self._mmap[FM_NAMES:FM_NAMES+16]==FM_HEADER else b""
            name = "".join(chr(c) for c in raw[:15].split(b"\0")[0] if 32<=c<=126)
            fmradio.append(RadioSetting("fmname_%d"%(i-1),"FM %d name"%i,
                RadioSettingValueString(0,15,name,autopad=False,charset=APRS_TEXT_CHARS)))

        # ----------------- Unlock settings

        # F-LOCK
        def validate_int_flock(value):
            mem_val = self._memobj.int_flock
            if mem_val != 10 and value == FLOCK_LIST[10]:
                msg = "\"" + value + "\" can only be enabled from radio menu"
                raise InvalidValueError(msg)
            return value

        tmpflock = list_def(_mem.int_flock, FLOCK_LIST, 0)
        val = RadioSettingValueList(FLOCK_LIST, None, tmpflock)
        val.set_validate_callback(validate_int_flock)
        f_lock_setting = RadioSetting("int_flock", "TX Frequency Lock (F Lock)", val)
        f_lock_setting.set_doc('F Lock: Sets the TX frequency band plan')

        val = RadioSettingValueBoolean(_mem.int_350en)
        en350_setting = RadioSetting("int_350en", "Unlock 350-400 MHz RX (350 En)", val)
        en350_setting.set_doc('Enables reception on 350 MHz')

        # ----------------- Driver Info

        if self.FIRMWARE_VERSION == "":
            firmware = "To get the firmware version please download " \
                       "the image from the radio first"
        else:
            firmware = self.FIRMWARE_VERSION

        append_label(roinfo,"Firmware",ValFirm)
        append_label(roinfo,"Driver",DRIVER_VERSION)
        append_label(roinfo,"Based on","VE2ZJM and F4HWN UV-K10 Pro 8.0.0")
        append_label(roinfo,"Shortcuts","F+0 FM VFO, long 0 FM Memory, F+4 Search Freq, F+* Search Tone, F+9 Call TX")
        basic.append(my_call_setting)
        basic.append(SetPwrSetting)
        basic.append(SetPttSetting)
        basic.append(SetTotSetting)
        basic.append(SetEotSetting)
        basic.append(contrastSetting)
        basic.append(SetInvSetting)
        basic.append(SetLckSetting)
        basic.append(SetMetSetting)
        basic.append(SetGuiSetting)
        basic.append(SetTmrSetting)
        basic.append(SetOffSetting)
        basic.append(SetNFMSetting)



        append_label(basic,
                     "=" * 6 + " End of F4HWN settings " + "=" * 300, "=" * 300)

        append_label(basic,
                     "=" * 6 + " General settings " + "=" * 300, "=" * 300)

        basic.append(squelch_setting)
        basic.append(rx_mode_setting)
        basic.append(call_channel_setting)
        basic.append(auto_keypad_lock_setting)
        basic.append(tx_t_out_setting)
        basic.append(bat_save_setting)
        basic.append(scn_rev_setting)

        append_label(basic,
                     "=" * 6 + " Display settings " + "=" * 300, "=" * 300)

        basic.append(bat_txt_setting)
        basic.append(mic_bar_setting)
        basic.append(ch_disp_setting)
        basic.append(p_on_msg_setting)
        basic.append(logo1_setting)
        basic.append(logo2_setting)

        append_label(basic, "=" * 6 + " Backlight settings "
                     + "=" * 300, "=" * 300)

        basic.append(back_lt_setting)
        basic.append(bl_min_setting)
        basic.append(bl_max_setting)
        basic.append(blt_trx_setting)
        basic.append(rgb_red_setting)
        basic.append(rgb_green_setting)
        basic.append(rgb_blue_setting)

        append_label(basic, "=" * 6 + " Audio related settings "
                     + "=" * 300, "=" * 300)

        basic.append(mic_gain_setting)
        basic.append(beep_setting)
        basic.append(roger_setting)
        basic.append(ste_setting)
        basic.append(rp_ste_setting)
        append_label(basic, "=" * 6 + " Radio state " + "=" * 300, "=" * 300)

        basic.append(freq0_setting)
        basic.append(freq1_setting)
        basic.append(tx_vfo_setting)
        basic.append(keypad_lock_setting)

#        advanced.append(freq_mode_allowed_setting)
#            advanced.append(pswd_setting)

#            dtmf.append(sep_code_setting)
#            dtmf.append(group_code_setting)
        dtmf.append(first_code_per_setting)
        dtmf.append(spec_per_setting)
        dtmf.append(code_per_setting)
        dtmf.append(code_int_setting)
#            dtmf.append(ani_id_setting)
        dtmf.append(up_code_setting)
        dtmf.append(dw_code_setting)
        dtmf.append(d_prel_setting)
        dtmf.append(dtmf_side_tone_setting)
        dtmf.append(d_live_setting)

#            dtmf.append(dtmf_resp_setting)
#            dtmf.append(d_hold_setting)
#            dtmf.append(perm_kill_setting)
#            dtmf.append(kill_code_setting)
#            dtmf.append(rev_code_setting)
#            dtmf.append(killed_setting)

        unlock.append(f_lock_setting)
        unlock.append(en350_setting)

        return top

    def set_memory(self, memory):
        """
        Store details about a high-level memory to the memory map
        This is called when a user edits a memory in the UI
        """
        number = memory.number-1
        if not 0 <= number < MR_CHANNELS_MAX + 14:
            raise errors.RadioError("Invalid channel number")
        att_num = number if number < MR_CHANNELS_MAX else MR_CHANNELS_MAX + (number - MR_CHANNELS_MAX) // 2

        # Get a low-level memory object mapped to the image
        # Access the correct structure based on channel type
        if number < MR_CHANNELS_MAX:
            # Regular memory channel (0-1023)
            _mem_chan = self._memobj.channel[number]
        else:
            # Two VFOs per band, stored at 0x9000
            vfo_index = number - MR_CHANNELS_MAX
            _mem_chan = self._memobj.vfo_channel[vfo_index]

        _mem_attr = self._memobj.ch_attr[att_num]

        new_channel = int(_mem_chan.freq) in (0, 0xffffffff)
        old_step = int(_mem_chan.step)

        # empty memory
        if memory.empty:
            _mem_chan.set_raw(b"\xFF" * 16)

            if number < MR_CHANNELS_MAX:
                _mem_chname = self._memobj.channelname[number]
                _mem_chname.set_raw(b"\x20" * 16)

                # deleted marker: 0xFFFF
                _mem_attr.set_raw(b"\xFF\xFF")

            return memory

        # Imports and partial edits may supply a list, a settings group,
        # or no extra fields. An absent setting is not an explicit OFF.
        extras = memory.extra or []
        if not hasattr(extras, "keys"):
            extras = {setting.get_name(): setting for setting in extras}

        def get_setting(name, old):
            if name in extras:
                return int(extras[name].value)
            return 0 if new_channel else int(old)

        if number < MR_CHANNELS_MAX:
            erased = _mem_attr.get_raw() == b"\xff\xff"
            previous = 0 if erased else int(_mem_attr.scanlist)
            selected = get_setting("scanlists", previous)
            if not 0 <= selected <= SCAN_LIST_MODE_ALL:
                raise errors.RadioError("Invalid scan list for channel %d" % memory.number)
            if new_channel or erased:
                # Erased flash also has the firmware's exclude bit set.
                _mem_attr.set_raw(b"\x00\x00")
            _mem_attr.scanlist = selected
            _mem_attr.exclude = get_setting("scan_exclude", _mem_attr.exclude)

        # A/B VFO records share their fixed band's attribute entry.
        band = (self._find_band(memory.freq) if number < MR_CHANNELS_MAX
                else att_num - MR_CHANNELS_MAX)

        # mode
        tmp_mode = self.get_features().valid_modes.index(memory.mode)
        _mem_chan.modulation = tmp_mode // 2
        _mem_chan.bandwidth = tmp_mode % 2
        if memory.mode == "USB":
            _mem_chan.bandwidth = 1  # narrow

        # frequency/offset
        _mem_chan.freq = int(memory.freq) // 10
        _mem_chan.offset = int(memory.offset) // 10

        if memory.duplex == "":
            _mem_chan.offsetDir = FLAGS1_OFFSET_NONE
        elif memory.duplex == '-':
            _mem_chan.offsetDir = FLAGS1_OFFSET_MINUS
        elif memory.duplex == '+':
            _mem_chan.offsetDir = FLAGS1_OFFSET_PLUS

        _mem_attr.band = band

        # Only regular channels have names.
        if number < MR_CHANNELS_MAX:
            _mem_chname = self._memobj.channelname[number]
            tag = memory.name.ljust(10) + "\x00"*6
            _mem_chname.name = tag  # Store the alpha tag

        # tone data
        self._set_tone(memory, _mem_chan)

        # step
        _mem_chan.step = STEPS.index(memory.tuning_step)

        # tx power
        if str(memory.power) == str(K10_POWER_LEVELS[7]):
            _mem_chan.txpower = POWER_HIGH
        elif str(memory.power) == str(K10_POWER_LEVELS[6]):
            _mem_chan.txpower = POWER_MEDIUM
        elif str(memory.power) == str(K10_POWER_LEVELS[5]):
            _mem_chan.txpower = POWER_LOW5
        elif str(memory.power) == str(K10_POWER_LEVELS[4]):
            _mem_chan.txpower = POWER_LOW4
        elif str(memory.power) == str(K10_POWER_LEVELS[3]):
            _mem_chan.txpower = POWER_LOW3
        elif str(memory.power) == str(K10_POWER_LEVELS[2]):
            _mem_chan.txpower = POWER_LOW2
        elif str(memory.power) == str(K10_POWER_LEVELS[1]):
            _mem_chan.txpower = POWER_LOW1
        else:
            _mem_chan.txpower = POWER_USER

        # -------- EXTRA SETTINGS

        no_roger = old_step != 0xff and bool(old_step & 0x40)
        _mem_chan.step = int(_mem_chan.step) | (get_setting("no_roger", no_roger) << 6)
        _mem_chan.scramble = get_setting("scramble", _mem_chan.scramble)
        _mem_chan.txLock = get_setting("txLock", _mem_chan.txLock)
        _mem_chan.busyChLockout = get_setting("busyChLockout", _mem_chan.busyChLockout)
        _mem_chan.dtmf_pttid = get_setting("pttid", _mem_chan.dtmf_pttid)
        _mem_chan.freq_reverse = get_setting("frev", _mem_chan.freq_reverse)
        _mem_chan.dtmf_decode = get_setting("dtmfdecode", _mem_chan.dtmf_decode)
        if number < MR_CHANNELS_MAX or "compander" in extras:
            _mem_attr.compander = get_setting("compander", _mem_attr.compander)

        return memory
