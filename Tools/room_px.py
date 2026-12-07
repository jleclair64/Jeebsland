# Mean colour of picture regions (no PIL needed): python Tools/room_px.py <png> x0,y0,x1,y1 [...]; prints R G B 0-255. Used to set the room tints by measurement (interior_fix.py CORR_*).
import sys, zlib, struct, numpy as np
def load(p):
    d=open(p,'rb').read(); i=8; idat=b''
    while i<len(d):
        n,t=struct.unpack('>I4s',d[i:i+8]); c=d[i+8:i+8+n]
        if t==b'IHDR': w,h,bd,ct=struct.unpack('>IIBB',c[:10])
        if t==b'IDAT': idat+=c
        i+=12+n
    ch={2:3,6:4}[ct]; raw=zlib.decompress(idat); s=w*ch; out=np.zeros((h,s),np.int32); prev=np.zeros(s,np.int32); p=0
    for y in range(h):
        f=raw[p]; line=np.frombuffer(raw[p+1:p+1+s],np.uint8).astype(np.int32); p+=1+s
        if f==0: cur=line
        elif f==2: cur=(line+prev)&255
        else:
            cur=np.zeros(s,np.int32)
            for x in range(s):
                a=cur[x-ch] if x>=ch else 0; b=prev[x]; c2=prev[x-ch] if x>=ch else 0
                if f==1: pr=a
                elif f==3: pr=(a+b)//2
                else:
                    pa=abs(b-c2); pb=abs(a-c2); pc=abs(a+b-2*c2); pr=a if pa<=pb and pa<=pc else (b if pb<=pc else c2)
                cur[x]=(line[x]+pr)&255
        out[y]=cur; prev=cur
    return out.reshape(h,w,ch)[:,:,:3]
im=load(sys.argv[1])
for r in sys.argv[2:]:
    x0,y0,x1,y1=map(int,r.split(','))
    print(r, im[y0:y1,x0:x1].reshape(-1,3).mean(0).round(1))
