"""Builds probe/soak.cpp (the harness, NOT FOR A UNIT) into W/soak.pack: python3.12 -I soak_build.py W (W a new folder)."""
import json,os,shutil,subprocess,sys
N=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); W=sys.argv[1]; of=os.path.expanduser('~/open-field')
os.makedirs(W+'/build')
for p in('tools','linker','module','profiles'): shutil.copytree(of+'/'+p,W+'/'+p)
os.symlink(of+'/open-xy',W+'/open-xy'); shutil.copytree(N+'/insert',W+'/insert')
d=json.load(open(N+'/insert/recipe.json')); d['card']['frame']='soak_frame'; d['build']='build_soak'
d['sources']=['insert/probe/soak.s','insert/probe/soak.cpp','insert/soak_card.s','insert/insert_table.s']
json.dump(d,open(W+'/insert/soak.json','w'))
for w in(['tools/pack_build.py','card','--recipe','insert/soak.json','--out','insert/soak_card.s'],['tools/pack_build.py','build3','--recipe','insert/soak.json','--profile','insert/profile.json','--out','soak.pack']):
  r=subprocess.run([sys.executable,'-I','-B']+w,cwd=W,capture_output=True,text=True)
  if r.returncode: sys.exit(r.stdout+r.stderr)
print('built',os.path.getsize(W+'/soak.pack'))
