#!/usr/bin/env python3
"""dsp_as.py: every form of the DSP instructions that asm/sh4enc.c knows, against GNU as (sh4-linux-gnu binutils)."""
import os
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.makedirs("/tmp/dspas", exist_ok=True)
open("/tmp/dspas/enc.c", "w").write('''#include <stdio.h>
#include <string.h>
#include "%s/asm/sh4enc.c"
int sh4_label(char *n){ return -1; }
int main(){ char l[200], t[200]; int w[2]; while(fgets(l,200,stdin)){ l[strcspn(l,"\\n")]=0; strcpy(t,l); int n=sh4_encode(t,0,w); if(n<0) printf("BAD\\n"); else if(n==1) printf("%%04x\\n",w[0]&65535); else printf("%%04x %%04x\\n",w[0]&65535,w[1]&65535);} }
''' % H)
import itertools,subprocess,re,random
L=[]
X=['X0','X1']; Y=['Y0','Y1']; XA=['R4','R5']; YA=['R6','R7']
for op in ('@%s','@%s+','@%s+R8'):
    for a in XA+['R0','R1']:
        for d in ('X0','X1','Y0','Y1'): L.append('MOVX.W %s,%s'%(op%a,d)); L.append('MOVX.L %s,%s'%(op%a,d))
        for s in ('A0','A1','X0','X1'): L.append('MOVX.W %s,%s'%(s,op%a)); L.append('MOVX.L %s,%s'%(s,op%a))
for op in ('@%s','@%s+','@%s+R9'):
    for a in YA+['R2','R3']:
        for d in ('Y0','Y1','X0','X1'): L.append('MOVY.W %s,%s'%(op%a,d)); L.append('MOVY.L %s,%s'%(op%a,d))
        for s in ('A0','A1','Y0','Y1'): L.append('MOVY.W %s,%s'%(s,op%a)); L.append('MOVY.L %s,%s'%(s,op%a))
D=['A0','A1','X0','X1','Y0','Y1','M0','M1']
for op in ('@-%s','@%s','@%s+','@%s+R8'):
    for a in ('R2','R3','R4','R5'):
        for d in D+['A0G','A1G']:
            for z in 'WL': L.append('MOVS.%s %s,%s'%(z,op%a,d)); L.append('MOVS.%s %s,%s'%(z,d,op%a))
SX=['X0','X1','A0','A1']; SY=['Y0','Y1','M0','M1']
alu=[]
for o in 'PADD PSUB PAND POR PXOR PSHA PSHL PADDC PSUBC'.split():
    for x in SX:
        for y in SY:
            for d in D: alu.append('%s %s,%s,%s'%(o,x,y,d))
for y in SY:
    for x in SX: alu.append('PSUB %s,%s,A0'%(y,x))
for o in 'PABS PRND PCOPY PDEC PINC PNEG PSWAP PDMSB'.split():
    for s in SX+SY:
        for d in D: alu.append('%s %s,%s'%(o,s,d))
for d in D: alu.append('PCLR '+d)
for x in SX:
    for y in SY: alu.append('PCMP %s,%s'%(x,y))
for o in ('PSHA','PSHL'):
    for i in (-32,-16,-1,0,1,7,16,32):
        for d in D: alu.append('%s #%d,%s'%(o,i,d))
for r in ('MACH','MACL'):
    for d in D: alu.append('PSTS %s,%s'%(r,d)); alu.append('PLDS %s,%s'%(d,r))
L+=alu; L+=['DCT '+a for a in alu]+['DCF '+a for a in alu]
mul=['PMULS %s,%s,%s'%(e,f,g) for e in ('X0','X1','Y0','A1') for f in ('Y0','Y1','X0','A1') for g in ('M0','M1','A0','A1')]
L+=mul
for o in ('PADD','PSUB'):
    for x in SX:
        for y in SY:
            for u in ('X0','Y0','A0','A1'): 
                for m in random.sample(mul,4): L.append('%s %s,%s,%s %s'%(o,x,y,u,m))
mv=['MOVX.W @R4+,X0 MOVY.W @R6+,Y0','MOVX.W A0,@R5 MOVY.W @R7+R9,Y1','MOVX.W @R4+R8,X1 MOVY.W A1,@R6+','MOVX.W @R4,X0','MOVY.W @R7+,Y1','NOPX NOPY','NOPX MOVY.W @R6+,Y0','MOVX.W @R5+,X1 NOPY']
L+=mv
for a in random.sample(L[-900:-8],150)+random.sample(alu,200): L.append(a+' '+random.choice(mv))
open('/tmp/dspas/l.txt','w').write('\n'.join(L)+'\n')
subprocess.run('gcc -w -o /tmp/dspas/enc /tmp/dspas/enc.c',shell=True,check=True)
mine=subprocess.run('/tmp/dspas/enc < /tmp/dspas/l.txt',shell=True,capture_output=True,text=True).stdout.split('\n')
# gas: one file, bad lines dropped by error numbers
def gas(ls):
    src='\n'.join('\t.align 2\nq%d:\t%s'%(i,l.lower()) for i,l in enumerate(ls))+'\nqend:\n'
    open('/tmp/dspas/g.s','w').write(src)
    r=subprocess.run(['sh4-linux-gnu-as','-big','--isa=sh4al-dsp','-o','/tmp/dspas/g.o','/tmp/dspas/g.s'],capture_output=True,text=True)
    return {(int(m)//2-1) for m in re.findall(r'g\.s:(\d+): Error',r.stderr)}
bad=gas(L); ok=[i for i in range(len(L)) if i not in bad]; b2=gas([L[i] for i in ok]); assert not b2,list(b2)[:3]
subprocess.run(['sh4-linux-gnu-objcopy','-O','binary','-j','.text','/tmp/dspas/g.o','/tmp/dspas/g.bin'],check=True)
sy=subprocess.run(['sh4-linux-gnu-nm','/tmp/dspas/g.o'],capture_output=True,text=True).stdout
pos={int(m[1]):int(m[0],16) for m in re.findall(r'([0-9a-f]+) t q(\d+)\n',sy)}
data=open('/tmp/dspas/g.bin','rb').read(); from collections import Counter
C=Counter(); ex={}
for k,i in enumerate(ok):
    p=pos[k]; m=mine[i].split(); w=[data[p:p+2].hex(),data[p+2:p+4].hex()]
    g=w[:2] if int(w[0],16)&0xfc00==0xf800 else w[:1]
    s='same' if m==g else ('refused' if m==['BAD'] else 'WRONG'); 
    key=(s,re.sub(r' .*','',L[i].replace('DCT ','DC ').replace('DCF ','DC ').replace('DC ','DC_'))); C[key]+=1; ex.setdefault(key,(L[i],m,g))
for i in bad:
    if mine[i]!='BAD': key=('accepted, as refuses',L[i].split()[0]); C[key]+=1; ex.setdefault(key,(L[i],mine[i],0))
for k in sorted(C): 
    if k[0]!='same': print(k,C[k],ex[k])
print(sum(v for k,v in C.items() if k[0]=='same'),'same of',len(ok))

assert not any(k[0] in ('WRONG', 'accepted, as refuses') for k in C)
