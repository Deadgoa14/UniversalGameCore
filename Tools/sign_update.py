"""Sign a UTF-8 balance document using an operator-owned RSA private key. Requires OpenSSL 3."""
from pathlib import Path
import argparse, subprocess, base64, json, math

def public_key(key):
    raw=subprocess.check_output(['openssl','pkey','-in',str(key),'-pubout','-outform','DER'])
    return base64.b64encode(raw).decode('ascii')

def sign(data,key):
    assert isinstance(data['values'],dict) and 0<len(data['values'])<=512
    assert all(type(n) in (int,float) and math.isfinite(n) for n in data['values'].values())
    payload=json.dumps(data,ensure_ascii=False,sort_keys=True,separators=(',',':'),allow_nan=False).encode()
    signature=subprocess.run(['openssl','dgst','-sha256','-sign',str(key)],input=payload,stdout=subprocess.PIPE,check=True).stdout
    return json.dumps({'payload':base64.b64encode(payload).decode(),'signature':base64.b64encode(signature).decode()},separators=(',',':'))

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('destination',type=Path)
    parser.add_argument('--key',type=Path,required=True)
    args=parser.parse_args()
    if args.key.resolve().is_relative_to(Path(__file__).resolve().parents[1]): parser.error('Keep the private key outside the project.')
    if args.key.resolve()==args.destination.resolve(): parser.error('Choose a separate output file.')
    data=json.loads(args.source.read_text(encoding='utf-8-sig'))
    args.destination.write_text(sign(data,args.key),encoding='ascii')
    print('PublicKey='+public_key(args.key))
