
"""Check EAL room layout against map navigation points. eal_check.py <eal dir> <Maps dir>"""
import struct,glob,os,itertools,collections,sys
def ci(d,o):
  b=d[o];o+=1;neg=b&128;v=b&63
  if b&64:
    s=6
    while 1:
      b=d[o];o+=1;v|=(b&127)<<s;s+=7
      if not b&128 or s>32: break
  return (-v if neg else v),o
def points(p):
  d=open(p,'rb').read();sig,ver,fl,nc,no,ec,eo,ic,io=struct.unpack_from('<9I',d);ver&=0xffff
  N=[];o=no
  for i in range(nc):
    if ver>=64: L,o=ci(d,o);N.append(d[o:o+L-1].decode('latin1'));o+=L+4
    else: e=d.index(b'\0',o);N.append(d[o:e].decode('latin1'));o=e+5
  I=[];o=io
  for i in range(ic):
    a,o=ci(d,o);b,o=ci(d,o);o+=4;n,o=ci(d,o);I.append(N[n])
  o=eo;R=[]
  for i in range(ec):
    c,o=ci(d,o);s,o=ci(d,o);o+=4;n,o=ci(d,o);f=struct.unpack_from('<I',d,o)[0];o+=4;z,o=ci(d,o);q=0
    if z:q,o=ci(d,o)
    if c<0 and I[-c-1] in('PlayerStart','PathNode','InventorySpot') and z:R.append((f,q))
  for f,o in R:
    if f&0x02000000:
      nd,o=ci(d,o);x,o=ci(d,o);o+=12
      if nd:x,o=ci(d,o)
    while 1:
      n,o=ci(d,o);k=N[n]
      if k=='None':break
      b=d[o];o+=1;t=b&15;sz=(b>>4)&7
      if t==10:x,o=ci(d,o)
      if sz<5:L=[1,2,4,12,16][sz]
      elif sz==5:L=d[o];o+=1
      elif sz==6:L=struct.unpack_from('<H',d,o)[0];o+=2
      else:L=struct.unpack_from('<I',d,o)[0];o+=4
      if t==3:continue
      if b&128:
        a=d[o];o+=1
        if a&128:o+=1
      if k=='Location':yield struct.unpack_from('<3f',d,o)
      o+=L
C={}
for f in sorted(glob.glob(sys.argv[1]+'/*/*.eal')):
  k=os.path.basename(f)[:-4]
  d=open(f,'rb').read();o=d.index(b'gema');z=struct.unpack_from('<I',d,o+4)[0];g=d[o+8:o+8+z]
  _,nz,_,nn,nl,df=struct.unpack_from('<6I',g);env=struct.unpack_from('<%di'%nz,g,24)
  a=24+4*nz*(nz+4);b=a+44*nn;e=b+8*nl
  if e+4>len(g): print(k,'layout does not fit, by',e+4-len(g));continue
  nd=[struct.unpack_from('<6f5I',g,a+44*i) for i in range(nn)];lv=struct.unpack_from('<%di'%(2*nl),g,b)[1::2]
  nb=struct.unpack_from('<I',g,e)[0]
  o=d.index(b'nams',d.index(b'envp'));z=struct.unpack_from('<I',d,o+4)[0]
  en=[d[o+8+i:o+40+i].split(b'\0')[0].decode('latin1') for i in range(0,z,32)]
  C[k]=(env,lv,nd,df,en,list(points(sys.argv[2]+'/'+k+'.unr')),nb,len(g)-e-4-28*nb)
def leaf(nd,x,sg):
  i=0
  for _ in range(5000):
    n=nd[i];s=sum((x[j]-n[j])*n[3+j] for j in range(3));c=n[6] if s*sg>=0 else n[7]
    if c>>31:return c&0x7fffffff
    if c>=len(nd):return None
    i=c
sc={}
for pm in itertools.permutations(range(3)):
  for q in itertools.product((1,-1),repeat=3):
    for sg in(1,-1):
      h=t=0
      for env,lv,nd,df,en,P,nb,rest in C.values():
        for p in P[::12]:
          l=leaf(nd,[p[pm[j]]*q[j] for j in range(3)],sg);t+=1;h+=l is not None and l<len(lv) and 0<=lv[l]<len(env)
      sc[pm,q,sg]=round(h/t,3)
top=sorted(sc.items(),key=lambda x:-x[1]);print(top[:5],t)
(pm,q,sg),_=top[0];H=T=0
for k,(env,lv,nd,df,en,P,nb,rest) in C.items():
  c=collections.Counter()
  for p in P:
    l=leaf(nd,[p[pm[j]]*q[j] for j in range(3)],sg);v=lv[l] if l is not None and l<len(lv) else None
    T+=1
    if v is None or not 0<=v<len(env): c['OUTSIDE']+=1
    else: H+=1;c[en[env[v]] if 0<=env[v]<len(en) else env[v]]+=1
  print(k,'boxes',nb,'rest',rest,'default',en[df],dict(c.most_common(5)),'outside',c['OUTSIDE'])
print('inside',H,'of',T)
