"""Verify linked x64 PE files, basic security flags, manifest, and exact installer payloads.
Does not execute Windows code or prove a digital signature or runtime behavior.
Run from the repository root after building.
"""
from pathlib import Path
import hashlib
import re
import struct

def u16(b,s): return struct.unpack_from('<H',b,s)[0]
def u32(b,s): return struct.unpack_from('<I',b,s)[0]
class PE:
    def __init__(self, path):
        self.b=path.read_bytes(); b=self.b
        assert b[:2]==b'MZ'
        co=u32(b,0x3c); assert b[co:co+4]==b'PE\0\0'
        assert u16(b,co+4)==0x8664, 'not x64'
        self.opt=co+24; assert u16(b,self.opt)==0x20b, 'not PE32+'
        assert u16(b,self.opt+68)==2, 'not Windows GUI'
        assert u16(b,self.opt+70)&0x4160==0x4160, 'missing ASLR, high entropy, NX or CFG'
        section=self.opt+u16(b,co+20); self.sections=[]
        for i in range(u16(b,co+6)):
            t=section+i*40; self.sections.append((u32(b,t+12),u32(b,t+16),u32(b,t+20)))
        self.root=self.off(u32(b,self.opt+112+8*2))
        assert u32(b,self.opt+112+8*4+4)==0, 'unexpected embedded certificate'
    def off(self,rva):
        for start,size,raw in self.sections:
            if start<=rva<start+size:return raw+rva-start
        raise ValueError(hex(rva))
    def entries(self,relative):
        b=self.b; base=self.root+relative
        for i in range(u16(b,base+12)+u16(b,base+14)):
            p=base+16+i*8; yield u32(b,p),u32(b,p+4)
    def resource(self,kind,number):
        types=dict(self.entries(0)); ids=dict(self.entries(types[kind]&0x7fffffff))
        assert ids[number]&0x80000000
        _,at=next(iter(self.entries(ids[number]&0x7fffffff)))
        assert at&0x80000000==0
        rva,size=struct.unpack_from('<II',self.b,self.root+at)
        off=self.off(rva);return self.b[off:off+size]
def main():
    base=Path('bin')
    header = Path('src/version.h').read_text(encoding='utf-8')
    version = '.'.join(re.search(r'^#define DT_VERSION_' + field + r'\s+(\d+)', header, re.M).group(1) for field in ('MAJOR','MINOR','PATCH'))
    definition = re.search(r'^#define DT_VERSION (.+)$', header, re.M).group(1)
    suffix = re.search(r'"(-[^"]+)"\s*$', definition)
    if suffix: version += suffix.group(1)
    for name in ['DesktopTilt.exe','DesktopTiltSettings.exe','DesktopTiltSetup.exe']:
        p=base/name; pe=PE(p)
        assert version.encode('utf-16le') in pe.resource(16,1)
        assert b'asInvoker' in pe.resource(24,1)
        print(f'{name}: x64 PE, GUI, unsigned, ASLR/NX/CFG, asInvoker, {version}; SHA256={hashlib.sha256(pe.b).hexdigest()}')
    setup=PE(base/'DesktopTiltSetup.exe')
    files=['DesktopTilt.ini','DesktopTilt.en.ini','DesktopTilt.exe','DesktopTiltSettings.exe','licenses.txt']
    for n,name in enumerate(files,1):
        assert setup.resource(10,n)==(base/name).read_bytes(),f'embedded resource {name} differs'
        print('Setup payload matches:',name)
    print('PASS: static PE/manifest and exact installer resource verification.')
if __name__=='__main__':main()
