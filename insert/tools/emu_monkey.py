import random,sys
r=random.Random(int(sys.argv[1])); end=int(sys.argv[2])*1000; print('6000 press 4\n6400 press 34'); t=7000
while t<end:
  c=r.random()
  if c<.22: print(t,'down 0'); t+=r.choice([60,120,300,600]); print(t,'up 0')
  elif c<.5: print(t,'turn',r.randrange(4),r.choice([-30,-8,-4,-1,1,4,8,30]))
  elif c<.6: print(t,'press',r.choice([34,35,34,33,36,37]))
  elif c<.72: print(t,'press',r.choice([6,7,8,9]))
  elif c<.85: print(t,'press',r.choice([4,4,4,2,3,5]))
  elif c<.9: print(t,'down 38'); t+=40; print(t,'press',r.choice([4,5,6,34])); t+=60; print(t,'up 38')
  else: k=r.randrange(10,33); print(t,'down',k); t+=r.randrange(30,300); print(t,'up',k)
  t+=r.randrange(40,500)
