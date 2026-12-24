#!/usr/bin/env python3
# run.py ELF [sentinel]  -> prints serial output once sentinel seen (default "DONE"), kills qemu
import sys, os, subprocess, time, tempfile
Q=os.environ.get("EX","qemu-system-sh4eb")
elf=sys.argv[1]; sentinel=sys.argv[2] if len(sys.argv)>2 else "DONE"
mach=os.environ.get("MACH","classpad,cache-model=on")
icount=os.environ.get("ICOUNT","shift=0,sleep=off")
log=tempfile.NamedTemporaryFile(suffix=".ser",delete=False).name
args=[Q,"-M",mach,"-kernel",elf,"-display","none","-monitor","none","-serial","file:"+log,"-no-reboot"]
if icount: args+=["-icount",icount]
p=subprocess.Popen(args,stderr=subprocess.DEVNULL)
t0=time.time(); out=""
try:
    while time.time()-t0 < float(os.environ.get("TMO","20")):
        time.sleep(0.05)
        try: out=open(log,"rb").read().decode("latin1")
        except: out=""
        if sentinel in out: break
finally:
    p.kill(); p.wait()
sys.stdout.write(out.replace("\r",""))
os.unlink(log)
