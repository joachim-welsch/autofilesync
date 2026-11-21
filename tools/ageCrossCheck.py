# Independent implementation of the age v1 format (X25519 recipient) with python-cryptography,
# to cross-check the C++ module: decrypts ours_*.age and writes theirs_*.age / .plain.
import sys, os, base64, hmac, hashlib, struct
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey, X25519PublicKey
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from cryptography.hazmat.primitives import hashes, serialization
CH="qpzry9x8gf2tvdw0s3jn54khce6mua7l"
def polymod(v):
    g=[0x3b6a57b2,0x26508e6d,0x1ea119fa,0x3d4233dd,0x2a1462b3]; c=1
    for x in v:
        b=c>>25; c=(c&0x1ffffff)<<5^x
        for i in range(5): c^=g[i] if (b>>i)&1 else 0
    return c
def hrpx(h): return [ord(x)>>5 for x in h]+[0]+[ord(x)&31 for x in h]
def bits(d,f,t,pad):
    acc=0;n=0;o=[]
    for x in d:
        acc=acc<<f|x;n+=f
        while n>=t: n-=t;o.append(acc>>n&((1<<t)-1))
    if pad and n: o.append(acc<<(t-n)&((1<<t)-1))
    return o
def bdec(s):
    s=s.lower();p=s.rfind('1');h=s[:p];d=[CH.index(c) for c in s[p+1:]]
    assert polymod(hrpx(h)+d)==1
    return h,bytes(bits(d[:-6],5,8,False))
def benc(h,b):
    d=bits(b,8,5,True);pm=polymod(hrpx(h)+d+[0]*6)^1
    return h+'1'+''.join(CH[x] for x in d+[(pm>>5*(5-i))&31 for i in range(6)])
b64=lambda b: base64.b64encode(b).decode().rstrip('=')
ub64=lambda s: base64.b64decode(s+'='*(-len(s)%4))
def hk(ikm,salt,info): return HKDF(hashes.SHA256(),32,salt,info).derive(ikm)
raw=lambda k: k.public_bytes(serialization.Encoding.Raw,serialization.PublicFormat.Raw)
def decrypt(data,sk):
    lines=data.split(b'\n'); assert lines[0]==b'age-encryption.org/v1'
    i=1; fk=None; pk=raw(sk.public_key())
    while not lines[i].startswith(b'---'):
        if lines[i].startswith(b'-> X25519 '):
            share=ub64(lines[i][10:].decode()); body=ub64(lines[i+1].decode())
            wk=hk(sk.exchange(X25519PublicKey.from_public_bytes(share)),share+pk,b'age-encryption.org/v1/X25519')
            fk=ChaCha20Poly1305(wk).decrypt(b'\0'*12,body,None)
        i+=1
    hdr=b'\n'.join(lines[:i])+b'\n---'
    mac=hmac.new(hk(fk,None,b'header'),hdr,hashlib.sha256).digest()
    assert b64(mac).encode()==lines[i][4:], 'header mac'
    off=len(hdr)+1+43+1; nonce=data[off:off+16]; pay=data[off+16:]
    k=ChaCha20Poly1305(hk(fk,nonce,b'payload')); out=b''; n=0
    while True:
        c=pay[:65536+16]; pay=pay[65536+16:]; last=len(pay)==0
        out+=k.decrypt(struct.pack('>Q',n).rjust(11,b'\0')+(b'\1' if last else b'\0'),c,None); n+=1
        if last: return out
def encrypt(plain,pk):
    fk=os.urandom(16); e=X25519PrivateKey.generate(); share=raw(e.public_key())
    wk=hk(e.exchange(X25519PublicKey.from_public_bytes(pk)),share+pk,b'age-encryption.org/v1/X25519')
    body=ChaCha20Poly1305(wk).encrypt(b'\0'*12,fk,None)
    hdr=b'age-encryption.org/v1\n-> X25519 '+b64(share).encode()+b'\n'+b64(body).encode()+b'\n---'
    out=hdr+b' '+b64(hmac.new(hk(fk,None,b'header'),hdr,hashlib.sha256).digest()).encode()+b'\n'
    nonce=os.urandom(16); out+=nonce; k=ChaCha20Poly1305(hk(fk,nonce,b'payload')); n=0
    chunks=[plain[i:i+65536] for i in range(0,len(plain),65536)] or [b'']
    for j,c in enumerate(chunks):
        out+=k.encrypt(struct.pack('>Q',n).rjust(11,b'\0')+(b'\1' if j==len(chunks)-1 else b'\0'),c,None); n+=1
    return out
d=sys.argv[1]; ident,recip=open(d+'/key.txt').read().split()
h,skb=bdec(ident); assert h=='age-secret-key-'
sk=X25519PrivateKey.from_private_bytes(skb)
assert benc('age',raw(sk.public_key()))==recip, 'recipient differs'
h2,pkb=bdec(recip); assert pkb==raw(sk.public_key())
pat=lambda n: bytes(((i*131+i//7)&0xff) for i in range(n))
for f in sorted(os.listdir(d)):
    if f.startswith('ours_'):
        n=int(f[5:-4]); data=open(d+'/'+f,'rb').read()
        assert decrypt(data,sk)==pat(n), f
        print('python opened', f, len(data))
for n in (0,1,65535,65536,65537,200000):
    p=os.urandom(n); open(f'{d}/theirs_{n}.plain','wb').write(p); open(f'{d}/theirs_{n}.age','wb').write(encrypt(p,pkb))
print('python wrote theirs_*')
