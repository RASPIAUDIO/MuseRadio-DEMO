"""Embed the exact USB-installed baseline, independently for each environment."""
import hashlib, sys, re
from pathlib import Path
src=Path(sys.argv[1])
raw=src.read_bytes()
fixture='--fixture' in sys.argv
version=re.search(rb'2\.0-squeezelite-b(\d+)\x00',raw)
if not (0x300000<len(raw)<=0x500000 and raw[0]==0xe9 and raw[12:14]==b'\x09\x00'
        and version and (b'10.89.0.1:8088' in raw)==fixture and raw[23]==1 and hashlib.sha256(raw[:-32]).digest()==raw[-32:]):
    raise SystemExit('Not a verified Muse layout B application for this environment')
target=Path(__file__).resolve().parent/'.pio'/('fixture_digest.h' if fixture else 'player_digest.h')
target.parent.mkdir(exist_ok=True)
target.write_text('#pragma once\nstatic constexpr unsigned baseVersion='+version[1].decode()+';\nstatic constexpr size_t baseSize='+str(len(raw))+';\nstatic const uint8_t baseSha[32]={'+','.join(str(b) for b in hashlib.sha256(raw).digest())+'};\n')
print('Pinned',len(raw),hashlib.sha256(raw).hexdigest())
