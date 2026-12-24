"""Draws a slab's pieces from above and lists any that are in a wall or off the board. Needs Pillow.
  python3 wip/view.py <dump output> <lowest y> <highest y> <out.png> <x0> <y0> <x1> <y1>
"""
import os,sys,re,gzip,base64,struct,uuid
from PIL import Image,ImageDraw
A={}
for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','src','core','map_slab_pieces.inc')):
    m=re.match(r'\{"(\w+)", "([^"]+)", (.*?)\}',l)
    if m:
        f=[x.strip() for x in m[3].split(',')]; A[m[2]]=(m[1],*map(float,f[:3]),f[3]=='true',*map(float,f[4:]))
P=44
t,lo,hi,out=sys.argv[1],float(sys.argv[2]),float(sys.argv[3]),sys.argv[4]; box=list(map(float,sys.argv[5:9]))
items=[]
for line in open(t):
    raw=base64.b64decode(line.split()[4]); b=gzip.decompress(raw)
    _,v,n,cr=struct.unpack_from('<IHHH',b); o=10; L=[]
    for i in range(n): L.append((str(uuid.UUID(bytes_le=b[o:o+16])),struct.unpack_from('<H',b,o+16)[0])); o+=20
    for g,a in L:
        for _ in range(a):
            q,=struct.unpack_from('<Q',b,o); o+=8
            k,w,h,d,prop,ox,oy,oz=A[g]; r=q>>54; x,y,z=(q&0x3ffff)/100,(q>>18&0x3ffff)/100,(q>>36&0x3ffff)/100
            for _ in range(r//6): ox,oz=oz,-ox
            if r%12==6: w,d=d,w
            if prop: x+=ox-w/2; z+=oz-d/2; y+=oy
            items.append((k,x,y,z,w,h,d,r))
H=max(i[3]+i[6] for i in items if 'floor' in i[0]); W=max(i[1]+i[4] for i in items if 'floor' in i[0])
print(t,len(raw),'bytes',len(items),'pieces',W,H)
fl=[i for i in items if 'floor' in i[0]]
for i in items:
    if i[1]<-.02 or i[3]<-.02 or i[1]+i[4]>W+.02 or i[3]+i[6]>H+.02: print(' OFF THE BOARD',i)
wa=[i for i in items if re.search('_wall|_filler|_block',i[0])]
for i in items:
    if i in wa or 'floor' in i[0] or 'door' in i[0]: continue
    for w in wa:
        a=min(i[1]+i[4],w[1]+w[4])-max(i[1],w[1]); b_=min(i[3]+i[6],w[3]+w[6])-max(i[3],w[3]); c=min(i[2]+i[5],w[2]+w[5])-max(i[2],w[2])
        if a>.08 and b_>.08 and c>.08: print(' IN WALL',i[0],[round(v,2) for v in i[1:7]],w[0],round(a,2),round(b_,2)); break
x0,y0,x1,y1=box
im=Image.new('RGB',(int((x1-x0)*P),int((y1-y0)*P)),'#222'); D=ImageDraw.Draw(im)
col=lambda k:'#36c' if 'water' in k else '#7a5' if 'grass' in k else '#a96' if 'path' in k else '#caa06a' if k.startswith('tavern_floor') else '#998' if k.startswith('dungeon_floor') else '#ddd' if 'floor' in k else '#e22' if 'door' in k else '#444' if re.search('_wall|block|filler',k) else '#a33' if k in('carpet','rug') else '#86a' if k=='dais' else '#fd3' if re.search('candle|wall_|brazier|hearth',k) else '#85c' if 'banner' in k else '#75491f' if re.search('table|chair|bench|stool|bar$|bed|desk',k) else '#4aa'
for i in sorted(items,key=lambda i:i[2]):
    k,x,y,z,w,h,d,r=i
    if not lo<=y<hi: continue
    X=lambda v:(v-x0)*P
    Y=lambda v:(H-v-y0)*P
    D.rectangle([X(x),Y(z+d),X(x+w)-1,Y(z)-1],fill=col(k),outline='#000' if 'floor' not in k else '#0003')
    if not re.search('floor|_wall|filler|block|carpet|rug|dais',k) and w*d>.15:
        cx,cz=x+w/2,z+d/2; fx,fz={0:(0,1),6:(1,0),12:(0,-1),18:(-1,0)}[r]
        D.line([X(cx),Y(cz),X(cx+fx*w/2),Y(cz+fz*d/2)],fill='#fff',width=2)
im.save(out)
