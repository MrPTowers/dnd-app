# pairs of non-floor pieces inside each other, by name; decoded from the codes themselves
import re,gzip,base64,struct,uuid,sys,glob,os
from collections import Counter
A={}
for l in open('src/core/map_slab_pieces.inc'):
    m=re.match(r'\{"(\w+)", "([^"]+)", (.*?)\}',l)
    if m: f=[x.strip() for x in m[3].split(',')]; A[m[2]]=(m[1],*map(float,f[:3]),f[3]=='true',*map(float,f[4:]))
C=Counter(); D=Counter(); used=Counter(); ex={}
for t in glob.glob(sys.argv[1]+'/*.raw'):
  for line in open(t):
    b=gzip.decompress(base64.b64decode(line.split()[4])); n=struct.unpack_from('<H',b,6)[0]; o=10; L=[]; I=[]
    for i in range(n): L.append((str(uuid.UUID(bytes_le=b[o:o+16])),struct.unpack_from('<H',b,o+16)[0])); o+=20
    for g,a in L:
        for _ in range(a):
            q,=struct.unpack_from('<Q',b,o); o+=8; k,w,h,d,p,ox,oy,oz=A[g]; r=q>>54; x,y,z=(q&0x3ffff)/100,(q>>18&0x3ffff)/100,(q>>36&0x3ffff)/100
            for _ in range(r//6): ox,oz=oz,-ox
            if r%12==6: w,d=d,w
            if p: x+=ox-w/2; z+=oz-d/2; y+=oy
            used[k]+=1
            if 'floor' not in k and k not in('dais','puddle'): I.append((x,y,z,x+w,y+h,z+d,k))
    I.sort()
    for i,a in enumerate(I):
        for c in I[i+1:]:
            if c[0]>a[3]-.06: break
            if all(min(a[j+3],c[j+3])-max(a[j],c[j])>.06 for j in range(3)):
                k=tuple(sorted((a[6],c[6]))); C[k]+=1; ex[k]=os.path.basename(t)
                if 'door' in k[0]+k[1]: D[k]+=1
for k,v in C.most_common(60): print(v,k,ex[k])
print('doors:',dict(D)); print('unused:',[a[0] for a in A.values() if not used[a[0]]])
