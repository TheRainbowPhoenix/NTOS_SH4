"""fit.py LIMIT IMAGE COMMAND...: image and the deepest stack of the run must stay below the limit"""
import os, re, subprocess, sys
limit, image = int(sys.argv[1]), os.path.getsize(sys.argv[2])
r = subprocess.run(sys.argv[3:], env=dict(os.environ, SIMSTATS='1'), capture_output=True, text=True)
stack = int(re.search(r'(\d+) bytes of stack', r.stderr + r.stdout)[1])
print('image %d + stack %d = %d of %d, %d free' % (image, stack, image + stack, limit, limit - image - stack))
sys.exit(r.returncode or image + stack > limit)
