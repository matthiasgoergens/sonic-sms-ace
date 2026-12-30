# builds the controller byte stream for the loader; every byte sent before stage 3 avoids opposite directions (up+down, left+right, on both pads)
#
# Stage 1 runs at EDA0, right after the bubble's inir has read it. It writes stage 2 with "add a,n" and controller reads.
# Stage 2 reads 256 bytes to C100, two controller states per byte, and jumps there. Stage 3 is any program.
# usage: mk.py out.bin   (a test program that writes DE AD BE to C800 and stops)
import sys
ok=[b for b in range(256) if b&3 and b&12 and b&0xC0]
S=set(ok)
def two(t,carry=False):
    for a in sorted(ok,key=lambda b:-bin(b).count('1')):
        if (t-a)&255 in S:return a,(t-a)&255
    raise SystemExit('no pair for %02X'%t)
def stage2(dest,n=256):
    return bytes([0xF3,0x21,dest&255,dest>>8,0x06,n&255,0xDB,0xEA,0x5F,0xDB,0xEA,0x83,0x77,0x23,0x10,0xF5+1,0xC3,dest&255,dest>>8])
def stage1(s2,hl=0xEEA0):
    code=[];feed=[]
    def addl(d):
        a,b=two(d&255);code.extend([0x7D,0xC6,a,0xC6,b,0x6F])
    base=0xEEA0+len(s2)-1
    for t,op in((base>>8,0x67),(base&255,0x6F)):   # HL set from the controller: nothing is assumed about the registers
        p,k=two(t);code.extend([0xDB,0xEA,0xC6,k,op]);feed.append(p)
    for i in range(len(s2)-1,-1,-1):
        p,k=two(s2[i]);code.extend([0xDB,0xEA,0xC6,k,0x77]);feed.append(p)
        if i:addl(-1)
    code.append(0xE9)
    assert len(code)<=256,len(code)
    assert all(b in S for b in code),[hex(b) for b in code if b not in S]
    return bytes(code)+bytes([0xFF]*(256-len(code))),bytes(feed)
def enc(data):
    o=[]
    for t in data:o.extend(two(t))
    return bytes(o)
if __name__=='__main__':
    dest=0xC100
    s2=stage2(dest);s1,f=stage1(s2);test=bytes([0xF3,0x3E,0xDE,0x32,0,0xC8,0x3E,0xAD,0x32,1,0xC8,0x3E,0xBE,0x32,2,0xC8,0x18,0xFE]);test+=bytes(256-len(test))
    st=s1+f+enc(test);assert all(b in S for b in st);open(sys.argv[1],'wb').write(st);print(len(st),'bytes; stage 1',256-s1.count(0xFF),'stage 2',len(s2),file=sys.stderr)
