#!/usr/bin/env bash
# towns polish (agent banker): street-level survey eyes, printed as one -ShotEyes value. Arg 1: sun phase (0 noon, 0.3 dusk)
S=${1:-0}
awk -v S="$S" 'BEGIN{
 # name x y  (ring of 6 looks out from each centre, 170 cm eye, 3 deg down)
 split("-3550 18290|51050 56250|-95500 -3500|-3550 21500|51700 53900", C, "|");
 out="";
 for(i=1;i<=5;i++){ split(C[i],p," "); for(y=0;y<360;y+=60){ e=sprintf("%d_%d_170_%d_-3_%s",p[1],p[2],y,S); out=out (out==""?"":"+") e } }
 # road house 7 and road house 4 from 20 m, four sides
 split("52982 34629|60223 53099", H, "|");
 for(i=1;i<=2;i++){ split(H[i],p," "); for(a=45;a<360;a+=90){ r=a*3.14159265/180; ex=p[1]+2000*cos(r); ey=p[2]+2000*sin(r); y=(a+180)%360; out=out "+" sprintf("%d_%d_250_%d_-8_%s",ex,ey,y,S) } }
 print out }'
