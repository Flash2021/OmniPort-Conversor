#!/usr/bin/env python3
# PX21 V81t: RECONHECER. Compara o executavel de um jogo novo com as funcoes que ja conhecemos (conhecidas.json: codigo sem enderecos -> nome, jogo, peca de PC)
# e responde: motor igual, parecido ou diferente; quais funcoes ja tem versao de PC; onde elas ficam no jogo novo (tabela px21_enderecos.h preenchida).
# uso: reconhecer.py aprender ELF JOGO [NOMES.txt] [px21_enderecos.h]   |   reconhecer.py ver ELF PASTA
import sys,os,re,json,struct,hashlib,collections as C
A=os.path.dirname(os.path.abspath(__file__));BASE=os.environ.get('CONHECIDAS') or A+'/conhecidas.json'
def codigo(p):
    d=open(p,'rb').read();sh,=struct.unpack_from('<I',d,32);ne,nn,sx=struct.unpack_from('<HHH',d,46);s=[struct.unpack_from('<10I',d,sh+i*ne) for i in range(nn)]
    nm=lambda x:d[s[sx][4]+x[0]:].split(b'\0',1)[0].decode('latin1') if sx<nn else ''
    t=next((x for x in s if nm(x)=='.text' and x[1]==1),None)
    if t is None: # sem tabela de secoes: maior trecho executavel do programa
        ph,=struct.unpack_from('<I',d,28);pn,=struct.unpack_from('<H',d,44);g=max((struct.unpack_from('<8I',d,ph+32*i) for i in range(pn)),key=lambda x:x[4]);return g[2],d[g[1]:g[1]+g[4]]
    return t[3],d[t[4]:t[4]+t[5]]
def funcoes(a,t):
    n=len(t)//4;w=struct.unpack('<%dI'%n,t[:n*4]);ini={(x&0x3FFFFFF)<<2 for x in w if x>>26==3};ini={x for x in ini if a<=x<a+n*4}
    for i in range(n-1):
        if w[i]==0x03E00008:
            j=i+2
            while j<n and w[j]==0:j+=1
            if j<n and w[j]>>16==0x27BD:ini.add(a+j*4)
    L=sorted(ini);r={}
    for k,x in enumerate(L):
        q=list(w[(x-a)//4:((L[k+1] if k+1<len(L) else a+n*4)-a)//4])
        while q and q[-1]==0:q.pop()
        r[x]=q
    return r
def norma(q): # o que muda de um jogo para outro (enderecos, posicoes) sai; o resto fica
    o=[]
    for x in q:
        p=x>>26;o.append(p<<26 if p in(2,3) else x&0xFFFF0000 if p==15 or p in(9,13,30,31) or p>=32 else x)
    return o
def marca(q):return hashlib.sha1(struct.pack('<%dI'%len(q),*q)).hexdigest()[:16]
def pedacos(q):return {int(marca(q[i:i+6])[:12],16) for i in range(0,max(1,len(q)-5))}
def exata(q): # para dar NOME: so saem os enderecos (o que nasce de lui); numeros e posicoes ficam. Duas funcoes que so mudam o numero do pedido sao diferentes
    s=set();o=[]
    for x in q:
        p=x>>26;rs=x>>21&31;rt=x>>16&31
        if p in(2,3):o.append(p<<26)
        elif p==15:s.add(rt);o.append(x&0xFFFF0000)
        elif (p in(9,13) or p>=32) and rs in s:
            o.append(x&0xFFFF0000)
            if p in(9,13):s.add(rt)
            elif p<40:s.discard(rt)
        else:
            o.append(x)
            if p in(9,10,11,12,13,14) or 32<=p<40:s.discard(rt)
            elif p==0 and x>>11&31:(s.add if rs in s or rt in s else s.discard)(x>>11&31)
    return o
def ler():return json.load(open(BASE)) if os.path.exists(BASE) else {'jogos':{}, 'f':{}}
def tabela(p): # px21_enderecos.h -> endereco: nome da constante (so funcoes)
    r={}
    for l in open(p):
        m=re.search(r'\b(\w+)\s*=\s*0x([0-9A-Fa-f]+)u?\s*;\s*//\s*(funcao|dentro da funcao ([0-9A-Fa-f]+))\s*;\s*(\S+)',l)
        if m:e=int(m[2],16);f=int(m[4],16) if m[4] else e;r.setdefault(f,[]).append((m[1],e-f,m[5])) # funcao -> constantes (posicao dentro dela)
    return r
def vizinhas(H): # as 4 funcoes antes e depois: desempata codigo repetido (funcoes pequenas iguais)
    L=sorted(H);return {e:[H[x] for x in L[max(0,i-4):i]+L[i+1:i+5]] for i,e in enumerate(L)}
if sys.argv[1]=='nomes': # reconhecer.py nomes ELF NOMES.txt: guarda so os nomes (codigo exato -> nome); codigo com mais de um nome fica marcado como ambiguo
    import importlib.util as U;s=U.spec_from_file_location('pon',A+'/ponteiros.py');PT=U.module_from_spec(s);s.loader.exec_module(PT);F=PT.partes(sys.modules[__name__],sys.argv[2])[2];B=ler();T=B.setdefault('n',{});n=0
    for l in open(sys.argv[3]):
        e,k=l.split(' ',1);e=int(e,16);k=k.strip();q=F.get(e)
        if not q or len(q)<6 or k.startswith(('_GLOBAL_','func_','.')) or re.search(r'__\d+\w|__F|__Q\d|^_\$_',k) and len(q)<24:continue
        h=marca(exata(q));v=T.get(h);T[h]=k if v in(None,k) else '';n+=1
    json.dump(B,open(BASE,'w'));print('nomes lidos',n,'na base',sum(bool(x) for x in T.values()),'ambiguos',sum(not x for x in T.values()),'| base %.1f MB'%(os.path.getsize(BASE)/1e6))
elif sys.argv[1]=='aprender':
    a,t=codigo(sys.argv[2]);jogo=sys.argv[3];F=funcoes(a,t);N={};T={}
    for x in sys.argv[4:]:
        if x.endswith('.h'):T=tabela(x)
        else:N={int(l.split()[0],16):l.split()[1] for l in open(x) if len(l.split())>1 and re.match(r'[0-9a-f]{8} ',l)}
    B=ler();n=0;viz=vizinhas({e:marca(norma(q)) for e,q in F.items()})
    for e,q in F.items():
        if len(q)<8:continue
        k=norma(q);h=marca(k);v=B['f'].setdefault(h,{'n':len(k),'em':{}});v['em'][jogo]='%x'%e
        if e in N and not N[e].startswith('~'):v['nome']=N[e]
        if e in T:v['peca']='%X'%e;v['c']=T[e];v['viz']=viz[e]
        if (e in T or len(k)>=40) and not os.environ.get('SO_NOMES'):v['p']=sorted(pedacos(k))[:400]
        n+=1
    B['jogos'][jogo]={'funcoes':n,'pecas':sum(e in T for e in F),'procuradas':sorted('%X'%e for e in T if e not in F or len(F[e])<8)};json.dump(B,open(BASE,'w'));print(jogo,'funcoes',n,'com nome',sum(e in N for e in F),'pecas de PC',B['jogos'][jogo]['pecas'],'| base %.1f MB'%(os.path.getsize(BASE)/1e6))
elif sys.argv[1]=='ver':
    a,t=codigo(sys.argv[2]);D=sys.argv[3];os.makedirs(D,exist_ok=True);F={e:norma(q) for e,q in funcoes(a,t).items()};B=ler();ig={};tot=ci=0;por=C.Counter();nomes=[];pe={}
    for e,k in F.items():
        if len(k)<8:continue
        tot+=len(k);v=B['f'].get(marca(k))
        if v:
            ig[e]=v;ci+=len(k)
            for j in v['em']:por[j]+=len(k)
            if 'nome' in v:nomes.append('%08x %s\n'%(e,v['nome']))
            if 'peca' in v:pe.setdefault(v['peca'],[]).append(('igual',e,1.0))
    I=C.defaultdict(set);G={h:v for h,v in B['f'].items() if 'p' in v}
    for h,v in G.items():
        for x in v['p']:I[x].add(h)
    simi=0
    for e,k in F.items():
        if e in ig or len(k)<30:continue
        p=pedacos(k);c=C.Counter()
        for x in p:
            s=I.get(x,())
            if len(s)<30:c.update(s)
        if not c:continue
        h,m=c.most_common(1)[0];f=m/max(len(G[h]['p']),min(400,len(p)))
        if f>=.6:
            simi+=len(k)
            if 'peca' in G[h]:pe.setdefault(G[h]['peca'],[]).append(('parecida',e,f))
    r=100*ci/max(1,tot);r2=100*simi/max(1,tot);motor='O MESMO MOTOR' if r+r2>=40 else 'motor PARENTE (bibliotecas e partes em comum)' if r+r2>=15 else 'OUTRO motor (so as pecas genericas servem)'
    todas=sorted({v['peca'] for v in B['f'].values() if 'peca' in v});o=['# Reconhecimento de %s'%os.path.basename(sys.argv[2]),'','Veredito: **%s** (codigo igual %.0f%%, parecido %.0f%%).'%(motor,r,r2),'','Igual ao que ja vimos em: '+', '.join('%s %.0f%%'%(j,100*n/tot) for j,n in por.most_common()),'Funcoes com nome conhecido: %d'%len(nomes),'','| Peca de PC | Endereco neste jogo | Como |','|---|---|---|']
    cons={v['peca']:v['c'] for v in B['f'].values() if 'peca' in v};rot=lambda n:n+' ('+', '.join(sorted({c[2] for c in cons[n]}))[:60]+')';end=[]
    q=C.Counter();vz=vizinhas({e:marca(k) for e,k in F.items()});ref={v['peca']:set(v.get('viz',())) for v in B['f'].values() if 'peca' in v}
    for n in todas:
        x=sorted(pe.get(n,[]),key=lambda y:-y[2]);pr=[y for y in x if y[0]=='igual']
        if len(pr)>1:
            g=sorted(((len(ref[n]&set(vz[y[1]])),y) for y in pr),key=lambda z:-z[0])
            if g[0][0]>=2 and g[0][0]>g[1][0]:x=[g[0][1]] # a vizinhanca decide
        if not x:o.append('| %s | - | nao achada: conferir a mao |'%rot(n));q['nao']+=1
        elif x[0][0]=='igual' and sum(y[0]=='igual' for y in x)==1:o.append('| %s | 0x%X | igual: pode usar |'%(rot(n),x[0][1]));q['igual']+=1;end+=[(c,x[0][1]+d_) for c,d_,_ in cons[n]]
        elif x[0][0]=='igual':o.append('| %s | %s | igual em mais de um lugar: escolher |'%(rot(n),' '.join('0x%X'%y[1] for y in x if y[0]=='igual')[:80]));q['varias']+=1
        else:o.append('| %s | 0x%X | parecida (%.0f%%): conferir a diferenca |'%(rot(n),x[0][1],100*x[0][2]));q['parecida']+=1
    open(D+'/px21_enderecos.h','w').write('#pragma once\n// preenchido por reconhecer.py: so funcoes de codigo identico; o resto esta em RECONHECIMENTO.md\n#include <cstdint>\nnamespace px21end {\n'+''.join('inline constexpr uint32_t %s = 0x%Xu;\n'%x for x in sorted(end))+'}\n')
    open(D+'/RECONHECIMENTO.md','w').write('\n'.join(o)+'\n');open(D+'/nomes_conhecidos.txt','w').writelines(sorted(nomes));print('\n'.join(o[:6]));print('pecas de PC:',dict(q),'de',len(todas))
