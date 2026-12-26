"""Stage the signed WROVER Recovery, with only a public SPKI and optional lab CA."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
BOARDS = ('muse-luxe','mangacast-wrover','muse-proto')

def write(path,data):
    if not path.is_file() or path.read_bytes()!=data:
        path.write_bytes(data)

def trust(public, fixture=None):
    from cryptography.hazmat.primitives import serialization as s
    from cryptography.hazmat.primitives.asymmetric import ec
    der=Path(public).read_bytes()
    key=s.load_der_public_key(der)
    if (not isinstance(key,ec.EllipticCurvePublicKey) or not isinstance(key.curve,ec.SECP256R1)
        or key.public_bytes(s.Encoding.DER,s.PublicFormat.SubjectPublicKeyInfo)!=der):
        raise ValueError('Expected just a P-256 public SPKI')
    out = '#pragma once\n#define W_OTA_ENABLED 1\n'
    out += 'static const unsigned char releaseKey[]={'+','.join(map(str,der))+'};\n'
    if fixture:
        from cryptography import x509
        pem=x509.load_pem_x509_certificate(Path(fixture).read_bytes()).public_bytes(s.Encoding.PEM)
        out+='#define W_HTTPS_FIXTURE 1\nstatic const char fixtureCA[]={'+','.join(map(str,pem))+',0};\n'
    return out.encode()

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stage',type=Path)
    parser.add_argument('--board',choices=BOARDS,required=True)
    parser.add_argument('--public',type=Path,required=True)
    parser.add_argument('--fixture',type=Path,help='Test CA PEM for isolated emulator only')
    args=parser.parse_args()
    directory=args.stage.resolve()
    marker=directory/'.wrover-recovery'
    if HERE.parent.parent in directory.parents or directory==HERE.parent.parent or (
            directory.exists() and not marker.exists() and any(directory.iterdir())):
        parser.error('Choose an unused output path outside the source tree')
    directory.mkdir(parents=True,exist_ok=True)
    marker.touch()
    for f in ('CMakeLists.txt','platformio.ini','sdkconfig.defaults','lab.csv'):
        write(directory/f,(HERE/'rescue'/f).read_bytes())
    src=directory/'main'
    src.mkdir(exist_ok=True)
    for f in [*(HERE/'shared').glob('*.h'),*(HERE/'rescue'/'main').glob('*')]:
        write(src/f.name,f.read_bytes())
    write(src/'WTrust.h',trust(args.public,args.fixture))
    write(src/'MuseWroverProfile.h',('#pragma once\n#define BOARD_ID "'+args.board+'"\n'
        '#define MUSE_WROVER_PROTO '+str(int(args.board=='muse-proto'))+'\n'
        '#define MUSE_WROVER_MNCAST '+str(int(args.board=='mangacast-wrover'))+'\n'
        '#define MUSE_WROVER_LUXE '+str(int(args.board=='muse-luxe'))+'\n').encode())
    subprocess.run([sys.executable,'-m','platformio','run','--disable-auto-clean','-e','wrover_rescue'],cwd=directory,check=True)
    out=directory/'.pio/build/wrover_rescue'
    binary=(out/'firmware.bin').read_bytes()
    if (len(binary)>0xb0000 or args.public.read_bytes() not in binary or
        (b'10.89.0.1:8443' in binary)!=bool(args.fixture) or (args.board+'\0').encode() not in binary):
        raise ValueError("Invalid WROVER Recovery build")
    saved=directory/'artifacts'/('fixture' if args.fixture else 'github')/args.board
    saved.mkdir(parents=True,exist_ok=True)
    for f in ['firmware.bin','bootloader.bin','partitions.bin']:
        shutil.copyfile(out/f,saved/f)
    print(args.board,'Recovery',len(binary),'free',0xb0000-len(binary))

if __name__=='__main__':
    main()
