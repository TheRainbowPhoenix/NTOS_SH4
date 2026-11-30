from pathlib import Path
import sys,json,hashlib,shutil,argparse
root=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser()
parser.add_argument('--workspace',type=Path,required=True,help='workspace containing SH4CC-STRESS and SH4CC-SHECC-comparison')
repo=parser.parse_args().workspace.resolve()
sys.path.insert(0,str(repo/'SH4CC-SHECC-comparison/ruk-ewxord'))
import ruk.jcore.cpu,ruk.jcore.memory
sys.path.insert(0,str(repo/'SH4CC-STRESS'))
import run as stress
stress.OUT=root/'sh4cc/build/bench-vendors';stress.OUT.mkdir(parents=True,exist_ok=True)
(stress.OUT/'runtime').mkdir(exist_ok=True)
shutil.copyfile(repo/'SH4CC-STRESS/results/runtime/runtime.lib',stress.OUT/'runtime/runtime.lib')
results=[]
for src in sorted((root/'sh4cc/benchmarks/cases').glob('*.c')):
 row={'case':src.stem,'sha256':hashlib.sha256(src.read_bytes()).hexdigest(),'compilers':{}}
 for kind in ('shc','shcl'):
  print('running',kind,src.stem,flush=True)
  r=stress.vendor_run(src.resolve(),src.stem,kind);row['compilers'][kind]=r
  print(kind,src.stem,r['status'],r.get('function_bytes'),r.get('instructions'),flush=True)
 results.append(row);(stress.OUT/'results.json').write_text(json.dumps(results,indent=2))
