#!/usr/bin/env python3
# PX21 V81u: NOMES. nomes.py JOGO.elf SAIDA.elf [SIMBOLOS.elf ...] -> copia do executavel com tabela de simbolos (o PS2Recomp usa os nomes para reconhecer as pecas da Sony).
# De onde vem o nome: (1) executavel com nomes achado no disco (disco.py), mesmo de outra montagem; (2) conhecidas.json (funcoes identicas ja vistas em outros jogos).
# So da nome quando o codigo e IGUAL (fora enderecos) e, se ha codigo repetido, quando a vizinhanca decide. Na duvida fica sem nome.
import sys,os,struct,json,re,collections as C,bisect
A=os.path.dirname(os.path.abspath(__file__));sys.path.insert(0,A);import importlib.util as U
arg=sys.argv;sys.argv=['reconhecer.py','so_funcoes'];s=U.spec_from_file_location('rec',A+'/reconhecer.py');R=U.module_from_spec(s);s.loader.exec_module(R);sys.argv=arg
jogo,sai=sys.argv[1:3];s=U.spec_from_file_location('pon',A+'/ponteiros.py');PT=U.module_from_spec(s);s.loader.exec_module(PT)
a,t,F,FIM,PONT=PT.partes(R,jogo);n=len(t)//4;L=sorted(F);H={e:R.marca(R.norma(q)) for e,q in F.items()};nome={};como=C.Counter()
def simbolos(p):
    d=open(p,'rb').read();sh,=struct.unpack_from('<I',d,32);n,=struct.unpack_from('<H',d,48);S=[struct.unpack_from('<10I',d,sh+i*40) for i in range(n)];r={}
    for s in S:
        if s[1]!=2:continue
        st=S[s[6]]
        for i in range(s[5]//16):
            n_,v,z,inf,_,x=struct.unpack_from('<IIIBBH',d,s[4]+i*16)
            if inf&15==2 and v and z:r.setdefault(v,(z,d[st[4]+n_:].split(b'\0',1)[0][:200].decode('latin1') if 0 else d[st[4]+n_:st[4]+n_+400].split(b'\0',1)[0].decode('latin1')))
    return r
def codigo_nomes(p):
    b,u=R.codigo(p);r={}
    for v,(z,n) in simbolos(p).items():
        if b<=v<b+len(u) and not n.startswith('.'):
            q=list(struct.unpack('<%dI'%(z//4),u[v-b:v-b+z//4*4]))
            while len(q)>1 and q[-1]==0 and q[-2]!=0x03E00008:q.pop()
            if q:r[v]=(n,q)
    return r
for p in sys.argv[3:]:
    N=codigo_nomes(p);D=C.defaultdict(list)
    for v,(n,q) in N.items():D[R.marca(R.norma(q))].append(v)
    J=C.defaultdict(list)
    for e,h in H.items():J[h].append(e)
    # ancoras: codigo unico dos dois lados; depois, entre ancoras vizinhas, o repetido casa pela ordem se a quantidade for igual
    par={J[h][0]:v[0] for h,v in D.items() if len(v)==1 and len(J.get(h,()))==1 and len(N[v[0]][1])>=4}
    X=sorted(par);ok=[] # so ancoras em ordem crescente dos dois lados (maior subsequencia): as montagens seguem a mesma ordem
    ult=[];ant={};idx=[]
    for e in X:
        v=par[e];i=bisect.bisect_left(ult,v)
        if i==len(ult):ult.append(v);idx.append(e)
        else:ult[i]=v;idx[i]=e
        ant[e]=idx[i-1] if i else None
    e=idx[-1] if idx else None
    while e is not None:ok.append(e);e=ant[e]
    ok=ok[::-1];como['unico']+=len(par);EJ=sorted(H);EN=sorted(N)
    for e,v in par.items():nome.setdefault(e,N[v][0])
    HN={v:R.marca(R.norma(q)) for v,(n,q) in N.items()}
    for x,y in zip([None]+ok,ok+[None]):
        i=bisect.bisect_right(EJ,x) if x else 0;j=bisect.bisect_left(EJ,y) if y else len(EJ);k=bisect.bisect_right(EN,par[x]) if x else 0;l=bisect.bisect_left(EN,par[y]) if y else len(EN)
        g=C.defaultdict(list);w=C.defaultdict(list)
        for z in EJ[i:j]:g[H[z]].append(z)
        for z in EN[k:l]:w[HN[z]].append(z)
        for h,q in g.items():
            if len(q)==len(w.get(h,())):
                for z,v in zip(q,w[h]):
                    if z not in nome:nome[z]=N[v][0];como['pela ordem']+=1
    # quem chama igual, chama os mesmos: a 1a, 2a... chamada de duas funcoes iguais apontam para a mesma funcao. Serve para achar mais nomes e para CONFERIR os dados acima.
    par={}
    inv=C.defaultdict(list)
    for v,(n,q) in N.items():inv[n].append(v)
    for e,n in nome.items():
        if len(inv[n])==1:par[e]=inv[n][0]
    fila=list(par);certo=errado=0;voto=C.defaultdict(C.Counter)
    while fila:
        e=fila.pop();v=par[e];q=F[e];w=N[v][1];q=q[:len(w)] if R.norma(q)[:len(w)]==R.norma(w) else []
        for x,y in zip(q,w):
            if x>>26==3:
                x=(x&0x3FFFFFF)<<2;y=(y&0x3FFFFFF)<<2
                if x in F and y in N:
                    if x in nome:
                        if nome[x]==N[y][0]:certo+=1
                        else:errado+=1;voto[x][N[y][0]]+=1
                    else:nome[x]=N[y][0];par[x]=y;fila.append(x);como['pelas chamadas']+=1
    for x,c in voto.items(): # a chamada manda mais que a ordem
        n,k=c.most_common(1)[0]
        if len(c)==1:nome[x]=n;como['corrigidos pelas chamadas']+=1
        else:nome.pop(x,None);como['em duvida (sem nome)']+=1
    print('conferencia pelas chamadas: certas',certo,'erradas',errado,'em',len(voto),'funcoes')
B=R.ler()
X={e:R.marca(R.exata(q)) for e,q in F.items() if len(q)>=6 and e not in nome};vez=C.Counter(X.values());T=B.get('n',{})
for e,h in X.items():
    if vez[h]==1 and T.get(h):nome[e]=T[h];como['base']+=1
usados=C.Counter();d=bytearray(open(jogo,'rb').read());sh,=struct.unpack_from('<I',d,32);n,=struct.unpack_from('<H',d,48);S=[list(struct.unpack_from('<10I',d,sh+i*40)) for i in range(n)]
nm=lambda x:bytes(d[S[struct.unpack_from('<H',d,50)[0]][4]+x[0]:][:40]).split(b'\0',1)[0].decode('latin1')
tx=next((i for i,x in enumerate(S) if x[1]==1 and x[3]==a),1);st=bytearray(b'\0');sy=bytearray(16);L=sorted(F)
for i,e in enumerate(L):
    if e not in nome: # sem nome: entra com o endereco, para o PS2Recomp saber onde ela comeca e acaba
        sy+=struct.pack('<IIIBBH',len(st),e,FIM[e]-e,0x12,0,tx);st+=b'func_%08X\0'%e;continue
    z=FIM[e]-e;m=nome[e];usados[m]+=1;m=m if usados[m]==1 else '%s__%x'%(m,e);sy+=struct.pack('<IIIBBH',len(st),e,z,0x12,0,tx);st+=m.encode('latin1')+b'\0'
while len(d)%16:d.append(0)
o1=len(d);d+=sy;o2=len(d);d+=st
while len(d)%16:d.append(0)
S+=[[0,2,0,0,o1,len(sy),n+1,1,4,16],[0,3,0,0,o2,len(st),0,0,1,0]];o3=len(d)
for x in S:d+=struct.pack('<10I',*x)
struct.pack_into('<I',d,32,o3);struct.pack_into('<H',d,48,len(S));open(sai,'wb').write(d)
open(sai+'.nomes.txt','w').writelines('%08x %s\n'%x for x in sorted(nome.items()));print('funcoes',len(F),'(so por ponteiro %d)'%len(PONT),'com nome',len(nome),dict(como),'| da Sony (sce*)',sum(bool(re.match(r'_?sce',x)) for x in nome.values()))
