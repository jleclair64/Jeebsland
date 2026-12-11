# Summary of a -WalkInTour log (Docs/Interiors/WalkIn.md): in and out per room, what stopped him, foreign hits, ground near a floor. python Tools/walkin_toursum.py LOG (any Python 3)
import sys,re,collections
t=open(sys.argv[1],encoding='utf-8',errors='ignore').read()
m=re.search(r'JEEBTOUR (\d+) walk-in rooms: (.*)',t); ids=m.group(2).split() if m else []
r=collections.defaultdict(dict); stuck=collections.defaultdict(list)
for a,b in re.findall(r'JEEBTOUR (\S+): (GOT IN|GOT OUT|DID NOT[^\n(]*)',t): r[a][b.strip()]=1
for a,b,_ in re.findall(r'JEEBTOUR (\S+): STUCK on ([^\n]*?) at \(([^)]*)\)',t): stuck[a].append(b)
ok=[i for i in ids if 'GOT IN' in r[i] and 'GOT OUT' in r[i]]
print(len(ids),'rooms;',len(ok),'in and out')
for i in ids:
    if i not in ok: print('FAIL',i,sorted(r[i]),collections.Counter(stuck[i]).most_common(3))
for i in ok:
    c=collections.Counter(x for x in stuck[i] if 'BoxComponent' not in x)
    if c: print('note',i,c.most_common(2))
f=collections.Counter(re.findall(r'JEEBTOUR (\S+): FOREIGN (\w+?)_\d+ ',t))
print('FOREIGN',' '.join('%s:%s=%d'%(a,b,n) for (a,b),n in sorted(f.items()) if b!='Npc'))
g=[l for l in re.findall(r'WALK-IN GROUND ([^\n]*)',t) if 'under' not in l or re.search(r'is (\d+) cm under',l) and int(re.search(r'is (\d+) cm under',l).group(1))<3]
print('GROUND near/over floor:',len(g))
for l in g[:25]: print('  ',l[:110])
print(len(re.findall(r'an open thatched house',t)),'open thatched road houses;', len(re.findall(r'FOREIGN',t)),'FOREIGN lines')
