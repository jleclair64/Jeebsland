# Solves a room tint from two measured pictures (Tools/room_px.py) per channel: picture colour ~ tint^g in linear light. Edit the numbers in fam.
import math
def lin(c): c/=255; return c/12.92 if c<=0.04045 else ((c+0.055)/1.055)**2.4
fam={"plaster":((231.7,171.3,109.1),(212.6,190.1,199.9),(0.83,1.41,3.07),(212,200,182)),
     "wood":((199.2,73.9,13.3),(118.9,85.4,166.9),(0.33,1.08,7.5),(120,78,48)),
     "floor":((136.9,42.8,26.7),(86.2,86.4,72.3),(0.46,2.0,2.3),(95,62,42)),
     "furn":((133.6,63.7,31.6),(96.9,109.8,106.0),(0.69,2.07,6.2),(105,68,42))}
for k,(m0,m1,c,t) in fam.items():
    out=[]
    for i in range(3):
        g=math.log(lin(m1[i])/lin(m0[i]))/math.log(c[i])
        out.append(round((lin(t[i])/lin(m0[i]))**(1/g),3))
    print(k,out)
