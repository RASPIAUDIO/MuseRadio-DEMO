"""Lossless storage for the large floating-point AAC and Vorbis window tables.
Use only when the target has PSRAM. All work happens before the first decoder starts.
"""
from pathlib import Path
import re
import struct


def encode(words):
    # Fourth finite difference modulo 2**32. Most values fit one nibble.
    mask = 0xffffffff
    for _ in range(4):
        words = [(v-prev) & mask for v, prev in zip(words, [0]+words)]
    result = []
    for w in words:
        if (w+7) & mask < 15:
            result.append((w+7) & mask)
        else:
            result.append(15)
            result.extend((w>>s)&15 for s in range(0,32,4))
    return bytes(x | y<<4 for x,y in zip(result[::2],result[1::2]))


def stage(root):
    data = {}
    files = ("vorbis_decoder/lookup.h","aac_decoder/libfaad/tables.h")
    def table(match):
        typ, name, size, body = match.groups()
        if name == 'iq_table':
            count = 8192
            values = [struct.unpack('<I', struct.pack('<f',float(w)))[0] for w in body.split(',') if w.strip()]
        else:
            count = int(size)
            values = [int(w,16) for w in body.split(',') if w.strip()]
        if count != len(values) or name in data or count % 2:
            raise ValueError(f'Check original decoder table {name}')
        packed=encode(values)
        data[name]=packed
        dtype = 'float' if typ=='real_t' else 'int32_t'
        return f'extern {dtype} mn_{name}[{count}];\n#define {name} mn_{name}\n'
    for f in files:
        p = root/f
        s = p.read_text(encoding="utf-8")
        s = re.sub(r'(?:static )?const (real_t|int32_t) (iq_table|vwin(?:1024|2048|4096|8192))\[(\w+)\] = \{([^}]+)\};',table,s,count=1 if f==files[1] else 4)
        p.write_text(s,encoding="utf-8",newline="\n")
    assert set(data)=={'vwin1024','vwin2048','vwin4096','vwin8192','iq_table'}
    return data
def emit(data):
    src = ["""
#include <stdint.h>
#include <string.h>
// Decode fourth differences with unsigned wrap. 15 escapes a full word.
// Everything is ready before the decoder tasks start.
static void unpackWords(void* dst, unsigned count, const uint8_t* src) {
    unsigned cursor=0;
    auto read=[&](){
        unsigned index=cursor++;
        return uint32_t((src[index>>1] >> ((index&1)*4)) & 15);
    };
    uint32_t d[4]={};
    for(unsigned i=0;i<count;++i) {
        uint32_t x=read();
        if(x==15) {
            x=0;
            for(unsigned shift=0;shift<32;shift+=4) x|=read()<<shift;
        } else x-=7;
        for(auto& acc:d) x=(acc+=x);
        memcpy(static_cast<uint8_t*>(dst)+i*4,&x,4);
    }
}
"""]
    calls = []
    for key, packed in data.items():
        typ = 'float' if key=='iq_table' else 'int32_t'
        count = 8192 if key=='iq_table' else int(key[4:])//2
        src.append(f'EXT_RAM_BSS_ATTR {typ} mn_{key}[{count}];')
        src.append(f'static const uint8_t packed_{key}[]={{')
        src.extend(','.join(map(str,packed[i:i+32]))+',' for i in range(0,len(packed),32))
        src.append('};')
        calls.append(f'    unpackWords(mn_{key}, {count}, packed_{key});')
    return '\n'.join(src+['static void mnDecodeTables() {']+calls+['}',''])
