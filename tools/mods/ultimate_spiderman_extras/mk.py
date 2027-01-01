#!/usr/bin/env python3
"""Ultimate Spider-Man (USA, 41560035): the mod "Extras in the game's menu".

    mk.py default.xbe mod.txt

Compiles extras.c and thunks.S to the addresses of extras.ld (functions of the
game's libraries that nothing calls) and writes the mod: that code, and the
places of the game that go to it. Every line carries the bytes it expects, read
from your own copy's default.xbe. Needs gcc with -m32, and binutils."""
import os, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
CFLAGS = ("-m32 -Os -march=pentium3 -mfpmath=sse -ffast-math -fno-pic -fomit-frame-pointer -mpreferred-stack-boundary=2 "
          "-ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables -fno-ident -fcf-protection=none "
          "-fno-tree-vectorize -fno-tree-slp-vectorize -fno-builtin -ffunction-sections -fdata-sections "
          "-fno-tree-loop-distribute-patterns -fno-align-functions -Wall -Wno-unused").split()
XBE = open(sys.argv[1], 'rb').read()
BASE, = struct.unpack_from('<I', XBE, 0x104)
NSEC, SECS = struct.unpack_from('<2I', XBE, 0x11C)
SEC = [struct.unpack_from('<5I', XBE, SECS - BASE + 56 * i) for i in range(NSEC)]


def rd(va, n):
    for _, v, _, off, size in SEC:
        if v <= va and va + n <= v + size:
            return XBE[va - v + off:va - v + off + n]
    raise SystemExit('%08x: not in the XBE' % va)


TMP = tempfile.mkdtemp()
D = TMP + '/'
run = lambda *a: subprocess.run(a, check=True)
run('gcc', *CFLAGS, '-c', HERE + '/extras.c', '-o', D + 'extras.o')
run('gcc', '-m32', '-c', HERE + '/thunks.S', '-o', D + 'thunks.o')
run('ld', '-m', 'elf_i386', '-T', HERE + '/extras.ld', '-e', '0', D + 'extras.o', D + 'thunks.o', '-o', D + 'ex.elf')
hx=lambda b:' '.join('%02X'%x for x in b); out=[]; n=bytes.fromhex
sym={p[2]:int(p[0],16) for p in (l.split() for l in subprocess.run(['nm',D+'ex.elf'],capture_output=True,text=True).stdout.split('\n')) if len(p)==3}
def put(v,new,old=None):
    o=rd(v,len(new)); assert old is None or o==old,(hex(v),o.hex()); out.append('0x%08X: %s -> %s'%(v,hx(o),hx(new)))
def opnd(ins,oldaddr,c):
    b=rd(ins,12); i=b.index(struct.pack('<I',oldaddr)); put(ins+i,struct.pack('<I',sym[c]),struct.pack('<I',oldaddr))
def imm(ins,old,new): assert rd(ins,1)==b'\x68'; put(ins+1,struct.pack('<f',new),struct.pack('<f',old))
def C(s): out.append('# '+s)
call=lambda at,to:b'\xe8'+struct.pack('<i',to-at-5)
jmp=lambda at,to:b'\xe9'+struct.pack('<i',to-at-5)
def hook(at,t,old,j=call):
    old=n(old); put(at,j(at,sym[t])+b'\x90'*(len(old)-5),old)
C("The new code, its texts and numbers, in place of functions of the libraries that nothing calls.")
for s in ('.c1','.c2','.c3','.c4'):
    subprocess.run(['objcopy','-O','binary','-j',s,D+'ex.elf',D+'x.bin'],check=True); b=open(D+'x.bin','rb').read()
    va=next(int(l.split()[3],16) for l in subprocess.run(['objdump','-h',D+'ex.elf'],capture_output=True,text=True).stdout.split('\n') if l.split()[1:2]==[s])
    for k in range(0,len(b),64):                # (the first bytes say that it is the right place)
        q=b[k:k+64]; o=rd(va+k,len(q)); out.append('0x%08X: %s -> %s'%(va+k,' '.join([hx(o[:8])]+['??']*(len(q)-8)),hx(q)))
C("Each step: the lens, the run, the switches. Each picture: the rain and the wind, before the world's list is closed.")
hook(0xb53a0,'t_lens','0F2F0D548B4800'); put(0x12c781,call(0x12c781,sym['t_scene']),call(0x12c781,0x2fe140))
C("The run on R1 (Black): the clip's speed and the way it makes, in the movers of the walk and the run (classes 0x20A, 0x208, 0x209).")
for v in (0x462440,0x466350,0x462d78): put(v+0x40,struct.pack('<II',sym['t_play'],sym['t_move']),struct.pack('<II',0x9f030,0x9efb0))
C("The city's limits (boxes that turn the hero back): the two walks over their lists.")
hook(0x12772a,'t_city1','81F9A8595100'); put(0x127791,call(0x127791,sym['t_city2']),n('3DAC595100'))
C("The indicators (RENDER_FE_UI), where the game looks at the switch.")
hook(0x1c4ef3,'t_hudc','8A8894000000'); hook(0x1c7218,'t_huda','8A8194000000')
C("The time of day and weather: a world that starts, a script or a scene asks for one; the one chosen in the menu comes first.")
for a,f in ((0x101fc0,'t_world'),(0x203c7a,'t_ask'),(0x2e4e42,'t_ask')): put(a,call(a,sym[f]),call(a,0x13d00))
C("The camera: the hero stays in the frame of the narrower lens; the distance (2.1, 1.7 or 2.5 times his size; the game's is 2.25).")
opnd(0xb0431,0x4c02c4,'c_hero'); opnd(0xb3ead,0x489078,'c_enemy'); imm(0xb04bf,.8,.862); imm(0xb44c1,.8,.85); hook(0xaf197,'t_dist','F30F590528DF4400')
C("The stick answers sooner up and down and more evenly half-way; the height chosen with it is kept, and the view may look further down.")
opnd(0xb24e5,0x488b40,'c_stick'); opnd(0xb26b8,0x488a7c,'c_curve')
hook(0xb47e1,'t_ground','F30F1025D48A4800'); opnd(0xb2148,0x4889fc,'c_behind'); opnd(0xb04f8,0x48892c,'c_down')
C("Fights: the camera goes less far, turns less by itself towards the enemies and leaves the height to the player.")
opnd(0xb40ea,0x488c20,'c_zoom0'); opnd(0xb4103,0x488a78,'c_zoom1'); imm(0xb438d,.6,.45); imm(0xb42ac,.35,.5); imm(0xb42b4,.3,.17); imm(0xb39d1,.35,.2); imm(0xb39be,.5,.6)
C("The pause menu's Options: the two hidden rows are drawn and chosen, the last one turns the page, and the texts, the values")
C("and the keys of rows 2 to 6 are the mods' on their pages.")
for a in (0x1dc496,0x1dc49b,0x1dc4a0,0x1dc4a5): assert rd(a,1)==b'\x74'; put(a,b'\x90\x90')
for a,o in ((0x1dbc62,'750A'),(0x1dbd52,'750A'),(0x1dbc75,'750A'),(0x1dbd65,'750C')): put(a,b'\xeb'+n(o)[1:],n(o))
put(0x1dac4f,n('89850C010000')+jmp(0x1dac55,0x1dacf2),n('8BF06A00B8A0000000E8D3')); put(0x1dc21a,jmp(0x1dc21a,0x1dc2cf)+b'\x90',n('8B8E44010000'))
put(0x1dba86,b'\x08',b'\x06'); put(0x1dbbbb,b'\x08',b'\x06'); put(0x1db90d,b'\xeb',b'\x75')
hook(0x1db23e,'t_label','8B4108891520735000'); hook(0x1db304,'t_open','BF02000000'); hook(0x1db7d5,'t_cross','8B8558010000')
hook(0x1dca70,'t_value','83F8060F848A000000',jmp); hook(0x1dcb10,'t_next','83F802568B',jmp); hook(0x1dcd28,'t_next6','83F8067554',jmp)
T="""name: Extras in the game's menu
name-pt: Extras no menu do jogo
description: Everything in one mod, chosen in the pause menu, Options (MORE OPTIONS turns the page): run with R1, with its effect; time of day and weather, with rain that falls; the whole city open; the modern camera and its distance; free camera in fights, no screen blur, no indicators, no damage, all costumes. Kept in your save. It replaces "Modern camera" and "Time of day and weather": turn those two off.
description-pt: Tudo num mod só, escolhido no menu de pausa, em Options (MORE OPTIONS vira a página): correr com R1, com efeito de corrida; horário e clima, com chuva caindo; a cidade inteira aberta; a câmera moderna e a distância dela; câmera livre nas lutas, sem borrão, sem indicadores, sem dano, todos os trajes. Fica guardado no seu save. Ele substitui a "Câmera moderna" e o "Horário e clima no menu": desligue os dois.
author: hakuX Plus

[default.xbe]
# The new code's source: tools/mods/ultimate_spiderman_extras. What the
# camera and the movers do and where was learnt from USMProject's notes on the
# PC version and read again in this one.
"""
open(sys.argv[2], 'w').write(T+'\n'.join(out)+'\n'); print(len(out),'lines')
