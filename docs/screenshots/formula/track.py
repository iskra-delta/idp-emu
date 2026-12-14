"""Build the Partner G road display lists and UDG patterns for FORMULA.COM."""
from math import cos, pi
from collections import Counter
from itertools import groupby
from functools import lru_cache
from struct import pack
from pathlib import Path

COLS, ROWS = 88, 36
FRAMES = 400
ROAD = 25
font = []

def glyph(pattern):
    if pattern not in font:
        font.append(pattern)
    return font.index(pattern)

def tile(test):
    return bytes(sum(1 << (2*x) for x in range(4) if test(x,y)) for y in range(8))

EMPTY = glyph(bytes(8))
GRASS = (EMPTY, 0x24)
DARK = (EMPTY, 4)

def word(n):
    return pack('<H',n)

# Each strip holds the cross section of one depth band. The row table
# slides it sideways. Slope changes replace only the edges and the dash.

def half(i):
    return 1 + 2*i

def course(t):
    # Grade and heading over one lap. Ease in and out of each turn.
    keys = [(0,0,14),(28,0,14),(63,14,11),(83,14,11),(125,-11,16),
            (145,-11,17),(178,0,13),(205,0,11),(244,-15,14),(265,-15,16),
            (305,13,12),(325,13,11),(368,0,16),(388,0,14),(400,0,14)]
    for (a,b,h),(c,d,k) in zip(keys,keys[1:]):
        if a<=t<c:
            f=(1-cos(pi*(t-a)/(c-a)))/2
            turn=b+(d-b)*f
            horizon=round(h+(k-h)*f)
            break
    offsets=[0]*(ROAD+1)
    for i in reversed(range(ROAD)):
        dist=max(0,1-i/(ROWS-horizon))
        target=round(turn*dist**2)
        limit=half(i+1)-half(i)
        offsets[i]=min(offsets[i+1]+limit,max(offsets[i+1]-limit,target))
    return horizon,offsets

@lru_cache(None)
def cross(i,delta,bright,dash,post):
    # Boundaries arrive at identical coordinates on adjacent character rows.
    cells={}
    for side in (-1,1):
        slope=half(i+1)-half(i)+side*delta
        for j in range(6):
            col=side*(half(i)+j)-(side<0)
            if j>=slope+2:
                cells[col]=GRASS
                continue
            def ink(x,y):
                u=4*j+(x if side==1 else 3-x)
                k=u-(slope*(2*y+1)//4)
                return 0<=k<2 or (3<=k<7 and bright)
            cells[col]=(glyph(tile(ink)),0x14 if bright else 4)
        # A pair of marker posts every other stripe. They grow and sweep
        # toward the edges of the screen as their distance falls.
        if 4<=i<=15:
            pos = side*(half(i)+6+i//3)-(side<0)
            tall = min(8,i-1)
            def reflector(x,y):
                u=x if side==1 else 3-x
                return y>=8-tall and 0<u<=(1 if i<7 else 2 if i<12 else 3) and y!=9-tall
            cells[pos] = (glyph(tile(reflector)),0x14) if post else GRASS
    for col in range(-2,3):
        if -half(i)>col or col>=half(i): continue
        def mark(x,y):
            u=col*4+x-delta*(2*y+1)//4
            return i>1 and dash and -1<=u<(1 if i<12 else 2)
        cells[col]=(glyph(tile(mark)),0x14 if dash else 4)
    # A blank dash has the same appearance at both intensities.
    # Canonicalise it so a brightness change costs no port writes.
    return {x: DARK if cell == (EMPTY, 0x14) else cell
            for x, cell in cells.items()}

def profile(i,t):
    # Equal lengths in world space project to progressively shorter
    # markings at the vanishing point.
    z=65/(i+2)+t/10
    return int(z*2)%2, z%1<0.42, int(z/2)!=int((65/(i+3)+t/10)/2)

def shape(i,t,off):
    return cross(i,off[i+1]-off[i],*profile(i,t))

trajectory=[course(t) for t in range(FRAMES)]
for t,(h,off) in enumerate(trajectory):
    for i in range(ROAD):
        shape(i,t,off)
print('road patterns',len(font))


# The sky, ridge and trees have separate scrolling windows. The same
# blank strip is used above the ridge as the pitch of the camera changes.

def landscape():
    def sample(width,height,draw):
        return [[tile(lambda dx,dy: draw(4*x+dx,8*y+dy)) for x in range(width)] for y in range(height)]
    def clouds(x,y):
        for cx,r,base in [(36,31,13),(61,21,13),(20,12,13),(130,22,8),(147,13,8),(189,14,14)]:
            dx=abs(x-cx)
            dy=base-y
            if 0<=dy and dx<r and (dx/r)**2+(dy/(r*.41))**2<1:
                return dy==0 or (dx/r)**2+((dy+2)/(r*.41))**2>1 or (x+y)%2==0
        return 0
    def ridge(x,y):
        peaks=[(0,36),(21,25),(37,31),(68,7),(76,15),(90,3),(119,30),
               (133,22),(143,29),(157,18),(168,21),(183,10),(219,37),(236,27),(256,36)]
        for (a,h),(b,k) in zip(peaks,peaks[1:]):
            if a<=x<b:
                top=round(h+(k-h)*(x-a)/(b-a))
                z=y-top
                if z<0: return 0
                if z<2: return 1
                if y<21 and z<5+(x*7%4): return k<h or (x+y)%2==0
                if y<34: return k<h and z<13 and (x+y)%2==0
                return (x+y)%2==0 if y<46 else (x+2*y)%4!=0
    def pines(x,y):
        # Two uneven staggered ranks of firs.
        return any(abs(x%32-a) <= (y-b)//3 + int((y-b)%4==3) and y>=b
                   for a,b in [(5,3),(12,7),(18,0),(24,6),(28,4)]) or y==15
    return [(sample(52,2,clouds),4),(sample(64,6,ridge),4),(sample(8,2,pines),0x24)]

# Quantise only the scenery. All road patterns stay exact.
layers=landscape()
counts=Counter(p for layer,_ in layers for row in layer for p in row)

def distance(a,b):
    return sum((x^y).bit_count() for x,y in zip(a,b))
errors={p:min(distance(p,g) for g in font) for p in counts}
while len(font)<128:
    p=max(counts,key=lambda p: errors[p]**2*counts[p])
    if not errors[p]: break
    glyph(p)
    for q in counts:
        errors[q]=min(errors[q],distance(p,q))
nearest={p:min(range(len(font)),key=lambda i:distance(p,font[i])) for p in counts}

ram=[DARK]*72

def strip(cells):
    start=len(ram)
    ram.extend(cells)
    return start
blank=strip([DARK]*COLS)
bases=[]
for layer,attr in layers:
    bases.append([strip([(nearest[row[i%len(row)]],attr) for i in range(COLS+len(row)-1)]) for row in layer])
road=[]
for i in range(ROAD):
    pad=max(half(i)+6-COLS//2,max(abs(off[i]) for h,off in trajectory))
    center=COLS//2+pad
    cells=[GRASS if not -half(i)<=j-center<half(i) else DARK for j in range(2*center)]
    assert all(0 <= x+center < len(cells) for x in shape(i,0,trajectory[0][1]))
    road.append(strip(cells)+center)
print('UDGs',len(font),'of 128, cells per plane',len(ram),'of 4096')

def table(t):
    horizon,offsets=trajectory[t]
    curve=offsets[0]
    shifts=[(t*52//FRAMES+curve//4)%52, (curve+31)%64, (t*32//FRAMES+curve*2)%8]
    pointers=[[p+dx for p in layer] for layer,dx in zip(bases,shifts)]
    sky=horizon-10
    top=[blank]*((sky+1)//2)+pointers[0]+[blank]*(sky//2)+pointers[1]+pointers[2]
    track=[road[i]-COLS//2-offsets[i] for i in range(ROWS-horizon)]
    assert len(top + track) == ROWS
    assert all(72 <= p <= len(ram) - COLS for p in top + track)
    return b''.join(map(word, top + track))

def patches(t):
    for i in range(ROAD):
        old=shape(i,(t-1)%FRAMES,trajectory[t-1][1])
        cur=shape(i,t,trajectory[t][1])
        changes=sorted(x for x in cur if old[x]!=cur[x])
        while changes:
            x=changes.pop(0)
            end=x
            while changes and changes[0]<=end+2 and end+1 in cur:
                end=changes.pop(0)
            yield (i,word(road[i]+x)+bytes([end-x+1])+bytes(v for j in range(x,end+1) for v in cur[j]))

allpatches=[list(patches(t)) for t in range(FRAMES)]

# During the eight scan lines of a character row, the last scan is
# reserved for row-table fetch. Budget six writes and one cursor jump.

def schedule(frame):
    batches=[]
    for p in sorted(frame,key=lambda p:-p[1][2]):
        for pair in batches:
            if len(pair)==1 and pair[0][1][2]+p[1][2]<=6:
                pair.append(p)
                break
        else:
            batches.append([p])
    return sorted([sorted(pair) for pair in batches])

def split(t):
    pending=allpatches[t].copy()
    early=[]
    for row in range(18,23):
        eligible=[p for p in pending if trajectory[t-1][0]+p[0]<row]
        if not eligible:
            break
        pick=max(eligible,key=lambda p:p[1][2])
        early.append([pick])
        pending.remove(pick)
    return early,schedule(pending)

# Complete the most distant runs after the beam passes them, then
# rewrite the table and finish the nearer runs before the next scan.
for t,(h,offsets) in enumerate(trajectory):
    early,late=split(t)
    assert all(row+trajectory[t-1][0]<18+slot
               for slot,batch in enumerate(early) for row,_ in batch)
    assert 0 < len(late) < ROWS-1
    assert all(slot<h+row for slot,batch in enumerate(late) for row,_ in batch)
    assert all(sum(v[2] for row,v in batch)<=6 for batch in early+late)

# Assemble the initial display and a dictionary of update commands.
for i in range(ROAD):
    for x,cell in shape(i,0,trajectory[0][1]).items():
        assert 0<=road[i]+x<len(ram)
        ram[road[i]+x]=cell
ram[:72]=[(x,4) for x in table(0)]
assert len(ram)<=4096 and len(font)<=128
base=0x300
data=bytearray(b''.join(g+bytes(8) for g in font).ljust(2048,b'\0'))
for (code,attr),run in groupby(ram):
    count=len(list(run))
    while count:
        n=min(count,255)
        data+=bytes([n,code,attr])
        count-=n
data.append(0)

def intern(items):
    d={}
    for item in items:
        if item not in d:
            d[item]=word(base+len(data))
            data.extend(item)
    return d
blocks=intern(table(t)[j:j+12] for t in range(FRAMES) for j in range(0,72,12))
commands=intern(v for frame in allpatches for _,v in frame)
lists=base+len(data)
assert lists<0x8000  # high bit of the first address marks a second run

def emit(groups):
    for batch in groups:
        for j,(_,v) in enumerate(batch):
            flag=128 if len(batch)==2 and j==0 else 0
            data.extend([commands[v][0],commands[v][1]|flag])
    data.extend(word(0))

# The display starts at step zero and the last list returns to it.
for t in [*range(1,FRAMES),0]:
    early,late=split(t)
    emit(early)
    data+=b''.join(blocks[table(t)[j:j+12]] for j in range(0,72,12))
    emit(late)
end=base+len(data)
print('program end',hex(end))
assert end + 256 <= 0xc000  # leave room for the Z80 stack
here=Path(__file__).parent
(here/'road.bin').write_bytes(data)
(here/'layout.inc').write_text(f'font equ {base}\ncells equ {len(ram)}\nlists equ {lists}\nfinish equ {end}\n')
