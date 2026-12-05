"""Fetch the packs a unit lists, for an emulator disk that matches it.

  python3.12 -I emu_fetch_packs.py WORK

WORK holds unit_packs.txt (lines "name.pack BYTES vVERSION", as unit_list.mjs prints them after "F "), of/ (open-field
main unpacked: git archive origin/main) and gets dl/. Each pack is taken from open-field's catalog by its exact size and
SHA-256 (the author's repository at the listed commit, or open-field's own tree). Prints what the catalog does not hold:
find those by name and size elsewhere (an author's repository, Faust's open-field-packs). Never put the packs in this
repository.
"""
import json,glob,os,sys,hashlib,urllib.request,urllib.parse
S=sys.argv[1]; cat={}
for f in glob.glob(S+'/of/catalog/packs/*.json'):
    j=json.load(open(f)); 
    if 'path' in j: cat.setdefault(os.path.basename(j['path']),[]).append(j)
miss=[]
for line in open(S+'/unit_packs.txt'):
    line=line.strip(); name,rest=line.rsplit(' ',2)[0],line.rsplit(' ',2)[1:]
    size=int(rest[0]); ver=int(rest[1][1:])
    m=[j for j in cat.get(name,[]) if j.get('bytes')==size and j.get('sha256')]
    if not m: miss.append(line); continue
    j=m[0]; out=S+'/dl/'+name
    if 'repository' not in j:
        loc=S+'/of/'+j['path']
        if os.path.exists(loc) and hashlib.sha256(open(loc,'rb').read()).hexdigest()==j['sha256']: open(out,'wb').write(open(loc,'rb').read())
        else: miss.append(line+' LOCAL?')
        continue
    repo=j['repository'].replace('https://github.com/','')
    if os.path.exists(out) and hashlib.sha256(open(out,'rb').read()).hexdigest()==j['sha256']: continue
    url='https://raw.githubusercontent.com/%s/%s/%s'%(repo,j['commit'],urllib.parse.quote(j['path']))
    try: d=urllib.request.urlopen(url,timeout=60).read()
    except Exception as e: miss.append(line+' FETCH '+str(e)); continue
    if hashlib.sha256(d).hexdigest()!=j['sha256']: miss.append(line+' BADHASH'); continue
    open(out,'wb').write(d)
print('got',len(os.listdir(S+'/dl'))); print('not from catalog:'); print('\n'.join(miss))
