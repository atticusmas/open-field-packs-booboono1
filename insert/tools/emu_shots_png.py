import zlib,struct,sys,glob,os
def load(f):
  raw=open(f,'rb').read(); rows=[]
  for y in range(216):
    r=bytearray()
    for x in range(480):
      i=(y+((479-x)<<8))*2; v=raw[i]|raw[i+1]<<8; a,b,c=(v>>11)&31,(v>>5)&63,v&31
      r+=bytes((a<<3|a>>2,b<<2|b>>4,c<<3|c>>2))
    rows.append(bytes(r))
  return rows
def save(p,rows,w):
  d=b''.join(b'\0'+r for r in rows); ch=lambda t,b: struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
  open(p,'wb').write(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR',struct.pack('>IIBBBBB',w,len(rows),8,2,0,0,0))+ch(b'IDAT',zlib.compress(d))+ch(b'IEND',b''))
fs=sys.argv[2:]; n=3; out=[]
for k in range(0,len(fs),n):
  im=[load(f) for f in fs[k:k+n]]
  while len(im)<n: im.append([bytes(480*3)]*216)
  for y in range(216): out.append(b'\xff\0\0\xff\0\0'.join(i[y] for i in im))
  out+= [b'\xff\0\0'*(480*n+2*(n-1))]*2
save(sys.argv[1],out,480*n+2*(n-1))
