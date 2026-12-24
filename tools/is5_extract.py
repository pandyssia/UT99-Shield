
import struct,zlib,os,sys
# Extract InstallShield 5 cabinets: is5.py <data1.hdr> <data1.cab> <outdir>
h=open(sys.argv[1],'rb').read();c=open(sys.argv[2],'rb').read();out=sys.argv[3]
u=lambda o:struct.unpack_from('<I',h,o)[0]
def s(o):
    e=h.index(b'\0',o);return h[o:e].decode('latin1')
cd=u(12);ft=cd+u(cd+12);nd=u(cd+0x1c);nf=u(cd+0x28)
print('ver %x dirs %d files %d'%(u(4),nd,nf))
tab=[u(ft+4*i) for i in range(nd+nf)]
dirs=[s(ft+t) for t in tab[:nd]]
for t in tab[nd:]:
    n,di,fl,ex,co=struct.unpack_from('<IIHII',h,ft+t);off=u(ft+t+18+0x14)
    if not n or fl&8: continue
    name=dirs[di]+'/'+s(ft+n);d=c[off:off+co]
    st='ok'
    if fl&4:
        r=b'';p=0
        try:
            while p<len(d) and len(r)<ex:
                L=struct.unpack_from('<H',d,p)[0];p+=2
                r+=zlib.decompressobj(-15).decompress(d[p:p+L]);p+=L
        except Exception as e: st=str(e)
    else: r=d
    if len(r)!=ex: st+=' size %d/%d'%(len(r),ex)
    q=os.path.abspath(os.path.join(out,name.replace('\\','/').replace(':','').lstrip('/')))
    if not q.startswith(os.path.abspath(out)+os.sep): print('unsafe',name);continue
    os.makedirs(os.path.dirname(q),exist_ok=True);open(q,'wb').write(r)
    print(ex,hex(fl),name,st)
