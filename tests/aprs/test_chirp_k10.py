"""Run with CHIRP sources on PYTHONPATH, simulated transport only."""
import builtins
builtins._=lambda s:s
import sys, logging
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
