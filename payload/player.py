# picture and sound player, at most 256 bytes at C100. "receive a byte" and "wait for the next picture" are separate pieces.
# usage: player.py out.bin   (the whole boot stream, controller bytes for stages 1 to 3)
#
# Stream format, one chunk after the other: a count byte n, then
#   n = 0           picture done, wait for the next vertical blank
#   n = 1..63       two bytes for the video chip's address port, n bytes for its data port
#   n = 129         two bytes for the address port only (a register write)
#   n = 64 + k      k bytes for the sound chip
#   n = 192 + k     two address bytes, then 8*k data bytes
import sys;import mk
RB=[0xDB,0xDC,0x5F,0xDB,0xDC,0x83]      # in a,(DC); ld e,a; in a,(DC); add a,e : one byte from two harmless controller states
c=[];lab={};fix=[];jpf=[]
def JP(op,n):c.extend([op,0,0]);jpf.append((len(c)-2,n))
def L(n):lab[n]=len(c)
def E(*b):c.extend(b)
def JR(op,n):c.extend([op,0]);fix.append((len(c)-1,n))
E(0xF3,0x31,0xF0,0xDF)                  # di; ld sp,DFF0
L('chunk');E(*RB);E(0xB7);JP(0xCA,'frame');E(0x47)          # count: 0 = picture done
E(0xCB,0x70);JP(0xC2,'psg')                                # bit 6: sound, or a long block when bit 7 is set too
E(*RB);E(0xD3,0xBF);E(*RB);E(0xD3,0xBF)                    # video address or register
E(0xCB,0x78);JR(0x20,'chunk')                              # bit 7: no data
L('data')
for _ in range(1):E(*RB);E(0xD3,0xBE)
JR(0x10,'data');JP(0xC3,'chunk')
L('long');E(*RB);E(0xD3,0xBF);E(*RB);E(0xD3,0xBF)        # eight bytes a round
L('l8')
for _ in range(8):E(*RB);E(0xD3,0xBE)
JR(0x10,'l8');JP(0xC3,'chunk')
L('psg');E(0xCB,0xB0,0xCB,0x78,0xCB,0xB8);JR(0x20,'long');L('p1');E(*RB);E(0xD3,0x7F);JR(0x10,'p1');JP(0xC3,'chunk')
L('frame');L('w');E(0xDB,0xBF,0xB7);c.extend([0xF2,0,0]);k=len(c)-2;t=0xC100+lab['w'];c[k]=t&255;c[k+1]=t>>8;JP(0xC3,'chunk')
for i,n in jpf:
    t=0xC100+lab[n];c[i]=t&255;c[i+1]=t>>8
for i,n in fix:
    d=lab[n]-(i+1);assert -128<=d<128;c[i]=d&255
assert len(c)<=256;prog=bytes(c)+bytes(256-len(c))
s2=mk.stage2(0xC100);s1,f=mk.stage1(s2);st=s1+f+mk.enc(prog)
assert all(b in mk.S for b in st);open(sys.argv[1],'wb').write(st);print('player',len(c),'bytes, boot stream',len(st))
