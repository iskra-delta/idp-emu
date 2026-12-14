"""Generate the fixed Partner font and timed display lists for CITY.COM."""
from collections import Counter
from itertools import groupby
from pathlib import Path
from struct import pack

HERE = Path(__file__).parent
WIDTH, ROWS = 132, 18
FRAMES = 224
BLACK, SHADE, INK, LIT = 0, 1, 2, 3
UDG, BRIGHT, REVERSE = 4, 20, 36
FULL = (1 << 64) - 1
font = [0]
EMPTY = (0, UDG)


def word(n):
    return pack('<H', n)


def glyph(bits, attr=UDG):
    if bits not in font:
        font.append(bits)
    return font.index(bits), attr


def pattern(test):
    return sum(1 << (4*y+x) for y in range(16) for x in range(4) if test(x,y))


# The same pipe tiles are used at every height. One black pixel on
# each outside edge keeps the profile visible against lit windows.
def pipe(lip=False, inverted=False):
    w = 44 if lip else 36
    def metal(x, y):
        if x < 2 or x >= w-2 or (lip and y in (0, 1, 14, 15)):
            return False
        if lip:
            if y in (2, 13):
                return True
            if y in (3, 11, 12):
                return False
            if 6 <= y < 9 and x in (13, 14, 29, 30):
                return False
        if x in (4, 10, w-5):
            return False
        if w-16 <= x < w-12:
            return (x+y) % 2 == 0
        return True

    result = []
    for x in range(0, w, 4):
        bits = pattern(lambda a,b: metal(x+a, 15-b if inverted else b))
        if x >= w-12:
            cell = glyph(FULL ^ bits, REVERSE)
        else:
            cell = glyph(bits, BRIGHT if x == 4 else UDG)
        result.append(cell)
    return result


SHAFT = pipe()
TOP = pipe(True, True)
BOTTOM = pipe(True)
LIPS = (3, 6, 2, 5)
GAP = 7


class Canvas:
    def __init__(self, cols, rows):
        self.width = 4 * cols
        self.height = 16 * rows
        self.pix = [bytearray(self.width) for _ in range(self.height)]

    def rect(self, x, y, w, h, shade):
        for r in range(y, y+h):
            if 0 <= r < self.height:
                for c in range(x, x+w):
                    self.pix[r][c % self.width] = shade

    def tiles(self):
        rows = []
        for y in range(0, self.height, 16):
            row = []
            for x in range(0, self.width, 4):
                bits = pattern(lambda a,b: self.pix[y+b][x+a])
                tones = [v for scan in self.pix[y:y+16] for v in scan[x:x+4] if v]
                if not tones:
                    row.append(EMPTY)
                elif sum(tones)*2 < 3*len(tones):
                    row.append((FULL ^ bits, REVERSE))
                else:
                    row.append((bits, BRIGHT if max(tones)==LIT else UDG))
            rows.append(row)
        return rows


def sky():
    s = Canvas(WIDTH, 3)
    for j in range(47):
        x = 4*((j*4597+j*j*111+3*j**3) % WIDTH)+1
        y = 16*((j+j//5)%3) + (4 if j%2 else 11)
        s.rect(x,y,1,1,INK)
        if j%7 == 0:
            s.rect(x-1,y,3,1,INK)
            s.rect(x,y-2,1,5,INK)
    s.rect(332,1,45,46,BLACK)
    for x in range(-21,22):
        for y in range(-21,22):
            if x*x+y*y <= 441 and (x-10)**2+(y+6)**2 > 361:
                s.rect(354+x,23+y,1,1,LIT)
    return s.tiles()


def clouds():
    c = Canvas(56, 3)
    for left, base, scale in [(5,30,1), (123,42,0.78)]:
        for u in range(96):
            high = 0
            for cx, r in [(12,10),(30,16),(52,22),(75,13),(86,8)]:
                d = r*r-(u-cx)**2
                if d >= 0:
                    high = max(high, int((d**.5+4)*scale))
            high = high//2*2
            for v in range(high):
                if v >= high-2 or (v >= high-6 and (u+v)%2==0) or v==0:
                    c.rect(left+u,base-v,1,1,INK)
        c.rect(left-5,base,106,1,INK)
        c.rect(left+65,base-4,39,1,INK)
        c.rect(left+9,base+4,33,1,SHADE)
    return c.tiles()


def distant():
    c = Canvas(84, 3)
    for i, y in enumerate((30,18,26,11,22,34,28,18,6,22,32,25,16,30,12,24,33,16,11,27,22)):
        x = 16*i
        c.rect(x,y,16,48-y,SHADE)
        c.rect(x+4,y-4,8,4,SHADE)
        if i%4==3:
            c.rect(x+8,y-11,1,10,SHADE)
        for a in range(4,15,4):
            for b in range(48, y+4, -6):
                c.rect(x+a,b-2,2,2,BLACK)
    c.rect(0,46,336,2,BLACK)
    return c.tiles()


def towers():
    city = Canvas(112, 7)
    box = city.rect
    box(0,0,448,112,SHADE)
    # Dim window bands below the far skyline, behind the towers.
    for x in range(0,448,8):
        for y in (4, 10, 20, 26, 36, 42, 52, 58):
            if (x//8 + y//16)%4:
                box(x+1,y,2,2,BLACK)
    def block(x,y,w,h):
        box(x,y,w,h,BLACK)
        box(x+1,y+1,w-2,1,INK)
        box(x+1,y+2,1,h-2,INK)
        box(x+w-2,y+2,1,h-2,SHADE)
    for i,(y,style) in enumerate([(48,2),(64,3),(32,0),(48,1),(48,1),(64,2),(32,1),
                                  (64,3),(48,0),(64,1),(48,3),(48,2),(32,0),(64,1)]):
        x = i*32
        if style == 0:
            box(x+14,y-30,4,20,BLACK)
            box(x+15,y-30,1,20,INK)
            box(x+14,y-31,3,3,LIT)
            block(x+10,y-20,12,15)
            block(x+5,y-10,22,11)
            for col in (8,12,16,20):
                box(x+col,y-7,2,7,INK)
        elif style == 1:
            block(x+4,y-7,16,7)
            box(x+24,y-14,1,14,INK)
            box(x+21,y-11,7,1,INK)
        elif style == 2:
            block(x+4,y-4,24,5)
        else:
            for j in range(5):
                box(x+14-j,y-25+j,4+2*j,1,INK)
            box(x+10,y-20,12,14,BLACK)
            box(x+11,y-20,3,14,INK)
            box(x+10,y-9,12,1,INK)
            for dx in (11,20):
                box(x+dx,y-7,1,7,BLACK)
        block(x,y,32,112-y)
        for floor in range(y,112,16):
            for dx in range(4,28,4):
                if style==0 and dx in (4,24):
                    box(x+dx,floor+2,1,14,INK)
                    continue
                for j in range(3):
                    v = (dx*7+i*13+j*5+floor//8) % 13
                    if v>1:
                        box(x+dx+1,floor+3+j*5,3 if style==2 else 2,3,INK if v>4 else SHADE)
    return city.tiles()


def sand():
    s = Canvas(16,2)
    s.rect(0,0,64,2,LIT)
    s.rect(0,12,64,2,INK)
    s.rect(0,16,64,16,SHADE)
    for x in range(64):
        for y in range(3,11):
            if (x+y)%16<8:
                s.rect(x,y,1,1,INK)
        for y in range(16,21):
            if (x+y)%2:
                s.rect(x,y,1,1,BLACK)
    for x,y,w in [(0,24,3),(15,28,2),(22,23,1),(38,26,3),(49,24,2),(54,29,1)]:
        s.rect(x,y,w,1,BLACK)
    return s.tiles()


# Quantise the backdrops just once at assembly time.
layers = [sky(), clouds(), distant(), towers(), sand()]
# Keep the moving sand grains and the two star shapes exact.
for row in layers[-1]:
    for bits, _ in row:
        glyph(bits)
for row in layers[0]:
    for bits, _ in row:
        if bits.bit_count() in (1,7):
            glyph(bits)
counts = Counter(bits for layer in layers for row in layer for bits,_ in row)
error = {bits:min((bits^g).bit_count() for g in font) for bits in counts}
while len(font)<128 and max(error.values()):
    bits = max(counts, key=lambda p: counts[p]*error[p]**2)
    glyph(bits)
    for p in counts:
        error[p] = min(error[p],(p^bits).bit_count())
nearest = {p:min(range(len(font)),key=lambda g: (font[g]^p).bit_count()) for p in counts}
strips = [[(nearest[p],a) for p,a in row] for layer in layers for row in layer]

# Initial offsets stagger the three strip wraps across different frames.
# The five moving layers advance 1/4, 3/8, 1/2, 1 and 3/2 cells per step.
def scroll(t):
    return [0]*3 + [(t//4+32)%56]*3 + [(t*3//8+27)%84]*3 + [(t//2+8)%112]*7 + [(t*3//2)%16]*2


def screen(t):
    # The AVDC follows the short moving windows, one address per row.
    cells = [(0, UDG)] * (2*ROWS)
    for y,(strip,shift) in enumerate(zip(strips,scroll(t))):
        addr = len(cells)+shift
        cells[2*y] = (addr%256, UDG)
        cells[2*y+1] = (addr//256, UDG)
        n = WIDTH if y<3 else WIDTH+len(strip)-1
        cells.extend(strip[x%len(strip)] for x in range(n))
        if y>=16:
            continue
        for j,lip in enumerate(LIPS):
            if lip<y<=lip+GAP:
                continue
            tiles = TOP if y==lip else BOTTOM if y==lip+GAP+1 else SHAFT
            center = (16 + 56*j - t + 8) % FRAMES - 8
            x = center-len(tiles)//2
            for dx,cell in enumerate(tiles):
                if 0<=x+dx<WIDTH:
                    cells[addr+x+dx] = cell
    assert len(cells)<=4096
    return cells


# Amortise cursor changes by joining nearby writes. At most fourteen
# consecutive writes fit safely inside one 16-line character row.
def diff(prev, cur):
    left=2*ROWS
    for y,strip in enumerate(strips):
        right=left+WIDTH+(0 if y<3 else len(strip)-1)
        points=[x for x in range(left,right) if prev[x]!=cur[x]]
        while points:
            start=points[0]
            k=0
            while k+1<len(points) and points[k+1]<start+14 and points[k+1]-points[k]<=11:
                k+=1
            yield y,start,tuple(cur[start:points[k]+1])
            del points[:k+1]
        left=right


def schedule(changes):
    # Second field rows 1..14 trail the old image. Rows 15..17
    # rewrite the row table. The next field races the scan to row 15.
    slot=1
    result={}
    for y,x,run in sorted(changes):
        slot=max(slot, y+1)
        if 15<=slot<=17:
            slot=18
        result[slot]=(y,x,run)
        slot+=1
    return result


screens=[screen(t) for t in range(FRAMES)]
runs=[list(diff(screens[t-1], screens[t])) for t in range(FRAMES)]
plans=[schedule(frame) for frame in runs]
print('RAM',len(screens[0]),'glyphs',len(font),'runs',sum(map(len,runs)),max(map(len,runs)))
print('Minimum rows before beam', min(18+y-slot for p in plans for slot,(y,x,run) in p.items()))
# Verify the scheduled display lists including the last-to-first transition.
for t,plan in enumerate(plans):
    ram = screens[t-1].copy()
    current = screens[t]
    assert all(0 <= code < 128 and attr & UDG for code,attr in current[36:])
    for slot in range(1,34):
        if slot in plan:
            y,x,run = plan[slot]
            assert 1 <= len(run) <= 14 and 36 <= x <= len(ram)-len(run)
            ram[x:x+len(run)] = run
        if 15 <= slot <= 17:
            start = 12*(slot-15)
            ram[start:start+12] = current[start:start+12]
        if slot >= 18:
            row = 2*(slot-18)
            ptr = ram[row][0] + 256*ram[row+1][0]
            assert 36 <= ptr <= len(ram)-WIDTH
            assert ram[ptr:ptr+WIDTH] == current[ptr:ptr+WIDTH]
    assert ram == current
assert screen(FRAMES) == screens[0]

BASE=0x300
data=bytearray()
for bits in font:
    for y in range(16):
        data.append(sum(1<<(2*x) for x in range(4) if bits&(1<<(4*y+x))))
data.extend(bytes(2048-len(data)))
for (code,attr),group in groupby(screens[0]):
    count=len(list(group))
    while count:
        n=min(count,255)
        data.extend((n,code,attr))
        count-=n
data.append(0)
addresses={}
for frame in runs:
    for y,x,run in frame:
        if run not in addresses:
            addresses[run]=word(BASE+len(data))
            data.append(len(run))
            data.extend(v for cell in run for v in cell)
lists=BASE+len(data)
for t in [*range(1,FRAMES),0]:
    plan=plans[t]
    assert all(1<=slot<=32 and y<slot<18+y for slot,(y,x,run) in plan.items())
    for slot in range(1,33):
        if slot in plan:
            y,x,run=plan[slot]
            data+=word(x)+addresses[run]
        elif slot==15:
            data.extend(code for code,attr in screens[t][:36])
        elif slot not in (16,17):
            data+=word(0)
end=BASE+len(data)
print('end',hex(end))
assert end+256<=0xc000
HERE.joinpath('city.bin').write_bytes(data)
HERE.joinpath('layout.inc').write_text(f'font equ {BASE}\nlists equ {lists}\nfinish equ {end}\n')
