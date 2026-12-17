"""Report attributed output bytes by library, not archive file sizes or heap usage."""
import argparse, csv, re
from collections import defaultdict
from pathlib import Path

def report(path):
    sections = {'.iram0.text':'iram','.flash.text':'code','.flash.rodata':'rodata',
                '.dram0.data':'data','.dram0.bss':'bss','.ext_ram.bss':'psram_bss'}
    row=re.compile(r'^\s+(?:\.\S+\s+)?0x[0-9a-f]+\s+0x([0-9a-f]+)\s+(.+(?:\.a\(.+\.o\)|\.o))\s*$')
    stats=defaultdict(lambda:dict.fromkeys(sections.values(),0))
    section=None
    with path.open(encoding='utf8',errors='replace') as f:
        for line in f:
            if line.startswith('.'):
                section=sections.get(line.split()[0])
            if not section: continue
            match=row.match(line)
            if not match: continue
            size=int(match.group(1),16)
            obj=match.group(2).replace('\\','/').split('(')[0]
            key=obj.rsplit('/',1)[-1]
            stats[key][section]+=size
    for v in stats.values():
        v['app']=sum(v[k] for k in ('iram','code','rodata','data'))
    return sorted(stats.items(), key=lambda item:-item[1]['app'])

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("map",type=Path)
    parser.add_argument("csv",type=Path)
    args=parser.parse_args()
    sizes=report(args.map)
    assert sizes,"No output sections found"
    with args.csv.open('w',newline='',encoding='utf8') as f:
        writer=csv.writer(f)
        writer.writerow(['object',*sizes[0][1].keys()])
        for name,counts in sizes:
            writer.writerow([name,*counts.values()])
