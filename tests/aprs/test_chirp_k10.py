"""Run with CHIRP sources on PYTHONPATH, simulated transport only."""
import builtins
builtins._=lambda s:s
import sys, logging, struct, tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]))
sys.modules.setdefault("wx",type("WX",(),{}))
import GoguAprs_K10Pro_0_1_3 as m
logging.disable(logging.WARNING)
wire=bytearray(65536)
wire[m.FM_NAMES:m.FM_END]=bytes([255])*(m.FM_END-m.FM_NAMES)
profile=bytearray(128)
profile[4:11]=b"TA4ABC\0"
profile[13]=0x20
profile[15:17]=b"/["
profile[122:124]=bytes([0xa8,0x86])
profile[124:128]=(144800).to_bytes(4,"little")
wire[m.APRS_ADDRESS:m.APRS_ADDRESS+128]=profile
wire[0xa190:0xa196]=profile[4:10]
wire[:4]=(14480000).to_bytes(4,"little")
wire[14]=0x42
wire[15]=3
writes=[]
def write(port,data,addr):
    assert addr+len(data)<=m.PROG_SIZE or addr==m.APRS_ADDRESS or m.FM_NAMES<=addr<addr+len(data)<=m.FM_END
    writes.append(addr)
    wire[addr:addr+len(data)]=data
read_block, write_block = m._readmem, m._writemem
m._readmem=lambda port,addr,n:bytes(wire[addr:addr+n])
m._writemem=write
m._sayhello=lambda port:m.EXPECTED
m._resetradio=lambda port:None
radio=m.GoguAprsK10Radio(type('Port',(),{})())
radio.status_fn=lambda status:None
radio.sync_in()
settings=radio.get_settings()
def fields(group):
    for e in group:
        if isinstance(e,m.RadioSetting): yield e.get_name(),e
        else: yield from fields(e)
items=dict(fields(settings))
assert len([i for i in items if i.startswith('fmname_')])==48
for k,v in [('aprs_power','LOW2'),('aprs_source','GPS'),('aprs_bcn','30m'),('aprs_call_tone','TONE4'),('aprs_call_volume','LOW'),('fmname_47','GOGU TEST'),('my_call','TA4DEF')]:
    items[k].value=v
for k,v in enumerate(['APRS','CALL TX','APRS LOG','APRS BEACON','FM RADIO','GPS INFO']):
    items['key%d_%spress_action'%(1+k//2,['short','long'][k%2])].value=v
radio.set_settings(settings)
mem=radio.get_memory(1)
assert mem.extra['no_roger'].value and int(mem.extra['scramble'].value)==3
mem.extra['no_roger'].value=False
radio.set_memory(mem)
assert radio.get_mmap()[14][0]==2
mem.extra['no_roger'].value=True
radio.set_memory(mem)
assert radio.get_mmap()[14][0]==0x42
wire[m.APRS_ADDRESS+11]=12
radio.sync_out()
assert wire[m.APRS_ADDRESS+11]==12 and wire[m.APRS_ADDRESS+122:m.APRS_ADDRESS+124]==bytes([0xa3,0xd9])
assert wire[m.FM_END-16:m.FM_END].startswith(b'GOGU TEST')
assert wire[0xa190:0xa196]==b'TA4DEF'
radio.sync_in()
items=dict(fields(radio.get_settings()))
assert str(items['fmname_47'].value).strip()=='GOGU TEST'
assert [int(items['key%d_%spress_action'%(1+k//2,['short','long'][k%2])].value) for k in range(6)]==[26,27,29,28,5,25]
print("PASS: CHIRP channel NoRog and scramble, F1-F3, MyCall, APBcn, APPwr, APPos, CllTon, CllVol, live merge, FM 48, protected ranges")

for mode, name in enumerate(["TIME", "DATE+TIME", "OFF"]):
    settings = radio.get_settings()
    dict(fields(settings))["clock_mode"].value = name
    radio.set_settings(settings)
    radio.sync_out()
    assert wire[0xa19c] == 0xc0 + mode
    radio.sync_in()
    assert str(dict(fields(radio.get_settings()))["clock_mode"].value) == name
print("PASS: Clock modes through CHIRP upload and download")

# Layout from misc.h ChannelAttributes_t and settings.c. Use independent
# offsets, not values calculated by the driver under test.
for i in range(1024):
    wire[16*i:16*i+16] = wire[:16]
    wire[0x8000+2*i:0x8002+2*i] = bytes([2 | ((i % 4) << 3) |
                                         (0x80 if i % 7 == 0 else 0), i % 26])
for i in range(7):
    wire[0x8800+i*2:0x8802+i*2] = bytes([i, 25])
for i in range(14):
    wire[0x9000+i*16:0x9010+i*16] = wire[:16]
wire[0x880E:0x8812] = b"UHF "
wire[0x886A:0x886E] = b"VHF "
wire[0xA130:0xA138] = bytes.fromhex("98 ff 03 00 04 21 00 5a")
wire[0xA00F] = 24*8+1
wire[0xA170:0xA178] = bytes.fromhex("01 00 80 4d 49 58 01 91")
radio.sync_in()
def scan_bytes(data):
    return (data[0x8000:0x886e],data[0xa00f:0xa010],
            data[0xa130:0xa138],data[0xa170:0xa178])
original=scan_bytes(bytes(wire))
for n in range(1,1025):
    mem=radio.get_memory(n)
    assert int(mem.extra['scanlists'].value)==(n-1)%26, n
    assert bool(mem.extra['scan_exclude'].value)==((n-1)%7==0), n
    mem.name="M%04d"%n
    if n%3==1:
        mem.extra=[]
    elif n%3==2:
        mem.extra=list(mem.extra)
    radio.set_memory(mem)
for name in radio.get_features().valid_special_chans:
    mem=radio.get_memory(name)
    assert not mem.extra["scanlists"].value.get_mutable()
    radio.set_memory(mem)
assert original==scan_bytes(radio.get_mmap())
settings=radio.get_settings()
items=dict(fields(settings))
assert str(items["slDef"].value)=="VHF [24]"
assert int(items["slPriorCh1"].value)==1023 and int(items["slPriorCh2"].value)==1024
assert [i for i in range(24) if bool(items["scanmix_list_%d"%i].value)]==[0,23]
radio.set_settings(settings)
radio.sync_out()
assert original==scan_bytes(bytes(wire))
print("PASS: 1024 MR, 14 VFO, all 26 membership values, partial edits, exclusion, priority and MIX")

items["slDef"].value="MIX"
items["scanmix_list_1"].value=True
items["listname23"].value="NET"
radio.set_settings(settings)
for n,selection in [(1,25),(512,24),(1024,0)]:
    mem=radio.get_memory(n)
    mem.extra["scanlists"].value=selection
    mem.extra["scan_exclude"].value=False
    radio.set_memory(mem)
radio.sync_out()
assert wire[0xA130]==0x9a and wire[0xA00F]==(26<<3)|1
assert wire[0xA131:0xA138]==original[2][1:]
assert wire[0xA170:0xA178]==bytes.fromhex("03 00 80 4d 49 58 01 91")
assert wire[0x886a:0x886e]==b"NET "
assert wire[0x8001]==25 and wire[0x83ff]==24 and wire[0x87ff]==0
radio.sync_in()
assert str(radio.get_memory(512).extra['scanlists'].value)=="NET [24]"
assert int(radio.get_memory(1024).extra['scanlists'].value)==0
mem=radio.get_memory(512)
mem.empty=True
radio.set_memory(mem)
assert radio.get_mmap()[0x83fe:0x8400]==b"\xff\xff"
mem=radio.get_memory(512)
mem.empty=False
mem.freq=144800000
mem.extra['scanlists'].value=12
radio.set_memory(mem)
assert radio.get_mmap()[0x83fe:0x8400]==bytes([2,12])
radio.sync_out()
wire[0x83ff]=0
try:
    m._verify_scan_and_keys(radio)
except m.errors.RadioError as exc:
    assert '0x83FF' in str(exc)
else:
    raise AssertionError('scan verification missed a dropped write')
print("PASS: manual OFF/ALL, list 24, rename, resume, MIX, erased slot reuse and readback mismatch")

with tempfile.TemporaryDirectory() as folder:
    filename=str(Path(folder)/"k10.img")
    radio.save(filename)
    reopened=m.GoguAprsK10Radio(filename)
    assert scan_bytes(reopened.get_mmap())==scan_bytes(radio.get_mmap())
    assert int(reopened.get_memory(512).extra['scanlists'].value)==12
    assert str(reopened.get_memory(1).extra['scanlists'].value)=="ALL"
    assert str(reopened.get_memory(1024).extra['scanlists'].value)=="OFF"

class SerialReply:
    def __init__(self, reply):
        self.reply=struct.pack(">HBB",0xabcd,len(reply),0)+m.xorarr(reply)+b"\0\0\xdc\xba"
    def read(self,n):
        result,self.reply=self.reply[:n],self.reply[n:]
        return result
    def write(self,data):
        return len(data)

address=0x8800
data=bytes(wire[address:address+110])
reply=struct.pack("<HHHBB",0x051c,114,address,110,0)+data
assert read_block(SerialReply(reply),address,110)==data
assert write_block(SerialReply(struct.pack("<HHH",0x051e,2,address)),data[:8],address)
for op,body,addr in [(read_block,reply,address-128),
                     (read_block,reply[:-1],address),
                     (write_block,struct.pack("<HHH",0x051e,2,address),address+8)]:
    try:
        if op==read_block:
            op(SerialReply(body),addr,110)
        else:
            op(SerialReply(body),data[:8],addr)
    except m.errors.RadioError:
        pass
    else:
        raise AssertionError("wrong block accepted")
print("PASS: CHIRP image reload, serial response address, size and write acknowledgment")

# Read-only browse and unrelated settings must not repair malformed fields
# or rewrite an absent MIX marker. Priority channel 0xffff is not M1.
wire[10:12]=b'\xff\xff'
wire[0xa131:0xa135]=b'\xff'*4
wire[0xa170:0xa178]=b'\xff'*8
radio.sync_in()
before=radio.get_mmap().get_packed()
radio.get_memory(1)
settings=radio.get_settings()
assert str(dict(fields(settings))['slPriorCh1'].value)=='None'
radio.set_settings(settings)
assert radio.get_mmap().get_packed()==before
print("PASS: read-only channel display, erased priority and untouched MIX settings")

# Exercise every compiled action on all seven independently stored presses.
# Names below are paired with IDs from settings.h, not dropdown row numbers.
actions = {
    0:"NONE",1:"POWER",2:"MONITOR",3:"SCAN",5:"FM RADIO",7:"LOCK KEYPAD",
    8:"VFO A / VFO B",9:"VFO / MEM",10:"MODE",11:"RX MODE",12:"MAIN ONLY",
    13:"PTT MODE",14:"WIDE / NARROW",15:"MUTE",18:"BEAM",21:"FOX HUNT",
    22:"BEACON",23:"TONE CALL",24:"GPS",25:"GPS INFO",26:"APRS",
    27:"CALL TX",28:"APRS BEACON",29:"APRS LOG"}
assert {num:label for label,num in m.K10_KEYACTIONS}==actions
slots = {"key1_shortpress_action":0xa0a9,"key1_longpress_action":0xa0aa,
         "key2_shortpress_action":0xa0ab,"key2_longpress_action":0xa0ac,
         "key3_shortpress_action":0xa180,"key3_longpress_action":0xa181,
         "keyM_longpress_action":0xa0a8}
for addr in slots.values():
    wire[addr]=255
radio.sync_in()
items=dict(fields(radio.get_settings()))
assert [int(items[key].value) for key in slots]==[2,0,3,0,0,0,0]
ids=list(actions)
for i in range(len(ids)):
    settings=radio.get_settings()
    items=dict(fields(settings))
    target={k:ids[(i+j)%len(ids)] for j,k in enumerate(slots)}
    for key,ident in target.items():
        items[key].value=actions[ident]
    items['button_beep'].value=bool(i%2)
    items['keypad_map'].value=['K1','K10'][i%2]
    before=bytes(wire)
    radio.set_settings(settings)
    radio.sync_out()
    for key,addr in slots.items():
        expected=target[key]
        if addr==0xa0a8:
            expected=expected*2+i%2
        assert wire[addr]==expected,(key,expected,wire[addr])
    assert wire[0xa18a]==i%2
    assert wire[0xa182:0xa18a]==before[0xa182:0xa18a]
    assert wire[0xa0ad:0xa0b0]==before[0xa0ad:0xa0b0]
    assert scan_bytes(bytes(wire))==scan_bytes(before)
    radio.sync_in()
    items=dict(fields(radio.get_settings()))
    assert all(str(items[k].value)==actions[v] for k,v in target.items())
    assert int(items['button_beep'].value)==i%2
    assert str(items['keypad_map'].value)==['K1','K10'][i%2]
print("PASS: 168 action assignments, F1/F2/F3, MENU, beep bit, K1/K10 and adjacent bytes")
