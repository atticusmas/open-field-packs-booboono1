import json,sys
d,v=sys.argv[1],json.loads(sys.argv[2])
for n in range(1,9):
    p='%s/user/tape%02d.json'%(d,n); j=json.load(open(p)); j['insert_fx']=v; json.dump(j,open(p,'w'),separators=(',',':'))
