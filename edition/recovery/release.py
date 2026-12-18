"""Offline signing for Muse Radio layout B. Never publishes or sends a key."""
from pathlib import Path
import argparse,hashlib,struct,os
from cryptography.hazmat.primitives import hashes,serialization as ser
from cryptography.hazmat.primitives.asymmetric import ec
root=Path(__file__).resolve().parent
def verify(test,reason):
    if not test: raise ValueError(reason)
def key_bytes(key):
    return key.public_key().public_bytes(ser.Encoding.DER,ser.PublicFormat.SubjectPublicKeyInfo)
def header(key):
    return '#pragma once\nstatic const unsigned char museTrust[]={'+','.join(map(str,key_bytes(key)))+'};\n'
def main():
    a=argparse.ArgumentParser()
    a.add_argument('--key',type=Path,required=True)
    a.add_argument('--init',action='store_true')
    a.add_argument('--build',type=Path)
    a.add_argument('--number',type=int)
    a.add_argument('--out',type=Path)
    args=a.parse_args()
    path=args.key.resolve()
    verify(not path.is_relative_to(root.parents[1]),'Keep the private key outside the repo')
    pub=root/'ota/MuseTrust.h'
    if args.init:
        import win32crypt
        verify(not pub.exists() and not path.exists(),'Refusing to overwrite key material')
        key=ec.generate_private_key(ec.SECP256R1())
        raw=key.private_bytes(ser.Encoding.DER,ser.PrivateFormat.PKCS8,ser.NoEncryption())
        path.parent.mkdir(parents=True,exist_ok=True)
        with path.open('xb') as f:f.write(win32crypt.CryptProtectData(raw,'Muse OTA B',None,None,None,1))
        pub.parent.mkdir(exist_ok=True)
        pub.write_text(header(key))
        return
    if path.suffix=='.dpapi':
        import win32crypt
        key=ser.load_der_private_key(win32crypt.CryptUnprotectData(path.read_bytes(),None,None,None,1)[1],None)
    else:
        key=ser.load_pem_private_key(path.read_bytes(),os.environ['MUSE_SIGN_PASSWORD'].encode())
    verify(pub.read_text()==header(key),'Wrong signing key')
    n=args.number
    data=(args.build/'firmware.bin').read_bytes()
    h=hashlib.sha256
    verify(24<=n<=999999 and 0x300000<len(data)<=0x500000 and data[0]==233 and data[12:14]==b'\x09\0' and data[23]==1 and data[-32:]==h(data[:-32]).digest(),'Bad ESP32-S3 application')
    verify(h((args.build/'partitions.bin').read_bytes()).hexdigest()=='72939a5b7e10eaffda4d6696090afdd161999256f465556107cdbc30e400d1ff','Wrong partitions')
    verify(b'MuseRadio-DEMO\0' in data[80:112] and f'2.0-squeezelite-b{n}\0'.encode() in data and key_bytes(key) in data and b'10.89.0.1:8088' not in data,'Wrong target, revision, simulation or public key')
    msg=struct.pack('<8sII32s',b'MUSE-S3B',n,len(data),h(data).digest())
    sig=key.sign(msg,ec.ECDSA(hashes.SHA256()))
    key.public_key().verify(sig,msg,ec.ECDSA(hashes.SHA256()))
    envelope=msg+bytes([len(sig)])+sig.ljust(72,b'\0')
    args.out.mkdir(parents=True,exist_ok=True)
    for name,payload in [('muse-b.v1',envelope),('muse-radio-b.bin',data)]:
        with (args.out/name).open('xb') as f:f.write(payload)
    print('Local assets for GitHub tag muse-b-'+str(n),h(data).hexdigest())
if __name__=='__main__':main()
