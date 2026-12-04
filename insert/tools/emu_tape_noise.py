import random,struct,array,sys
disk=sys.argv[1]; r=random.Random(1); amp=[0x18000000,0x0c000000,0x06000000,0x03000000]
blk=[]
for t in range(4):
  a=array.array('i')
  for i in range(16384): a.append(int(r.uniform(-1,1)*amp[t])); a.append(int(r.uniform(-1,1)*amp[t]/2))
  blk.append(a.tobytes())
with open(disk+'/.emmc.img','r+b') as f:
  for n in range(1,9):
    for t in range(4):
      f.seek(((8192+2048*(n-1))*4+t)*131072); f.write(blk[t])
    open(disk+'/user/tape%02d_map.bin'%n,'wb').write(b'MB'+struct.pack('<H',1)+b''.join(struct.pack('<969H',*([t]*969)) for t in range(4)))
