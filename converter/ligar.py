# PX21 V81q: SEGUNDA PASSADA (ligar as funcoes). Le o que passar.py gerou e, olhando o jogo inteiro, deixa em cada chamada so o que precisa:
#   antes da chamada devolve so o que o alvo le; depois rele so o resultado (v0, v1, f0) que ainda sera usado; na entrada carrega so o que a funcao le;
#   na saida devolve so o resultado e a pilha. s0-s7, fp e f20-f31 ficam so nas variaveis da funcao.
# Vale pela regra de chamada do compilador do PS2, conferida funcao por funcao (regra()). Quem nao cumpre fica como a 1a passada deixou, e
# toda chamada para ela continua completa. Generico: nao conhece o jogo. uso: ligar.py ENTRADA SAIDA [lista_de_fora]
import re,os,sys,time,collections as C,json
def grava_arq(p,t): # so regrava o que mudou: quem compila depois refaz so isso
    if os.path.exists(p):
        with open(p) as f:
            if f.read()==t:return
    with open(p,'w') as f:f.write(t)
G=re.compile(r'\b(g\d+|pf\d+|pv\d+)\b');ESC=re.compile(r'\bPC_SET_\w+\((g\d+),|\b(pf\d+|pv\d+)\s*=(?!=)|memcpy\(&(pf\d+|pv\d+)')
CH=re.compile(r'px21chamada::chamar\([^;]*?px21f, 0x([0-9A-Fa-f]+)u')
SG=['g%d'%x for x in(16,17,18,19,20,21,22,23,30)];SF=['pf%d'%x for x in range(20,32)];GUARDA=set(SG)|set(SF)
RES={'g2','g3','pf0'};ARG={'g%d'%x for x in range(4,12)}|{'pf%d'%x for x in range(12,20)}|{'g29','g31'}
cod=lambda l:re.sub(r'//.*','',l)
class F:pass
_J={};_I={};_V=frozenset()
def junto(c): # V81u: um conjunto so para todos os iguais (a maioria e vazia): memoria do jogo inteiro
    if not c:return _V
    c=frozenset(c);return _J.setdefault(c,c)
def pv(S):return {x for x in S if x.startswith('pv')}
def ler(p):
    s=open(p).read();o=F();o.s=s;m1=re.search(r'#define PC_ENTRA\(\)(.*)\n',s);m2=re.search(r'#define PC_SAI\(\)(.*)\n',s);o.ent=set(G.findall(m1[1]));o.sai=set(G.findall(m2[1]));o.vec=set(re.findall(r'PC_LV\((g\d+)',m1[1]))
    i=s.index('PC_ENTRA();',m2.end())+11;j=s.rindex('\n}\n#undef PC_ENTRA');o.cab=s[:i-11];o.fim=s[j:];o.B=s[i:j].split('\n');L=[cod(l).strip() for l in o.B];o.L=L;n=len(L);o.T=o.ent|o.sai
    rot={L[k][:-1]:k for k in range(n) if re.match(r'label_\w+:$',L[k])};pil=[];par={};o.suc=[None]*n
    for k,l in enumerate(L):
        d=l.count('{')-l.count('}')
        if re.match(r'\}\s*else\b',l):par[pil.pop()]=k;pil.append(k)
        elif d==1:pil.append(k)
        elif d==-1:par[pil.pop()]=k
        elif d:raise ValueError('chaves '+l[:60])
    if pil:raise ValueError('chaves abertas')
    o.U=[];o.D=[];o.M=[];o.W=set()
    for k,l in enumerate(L):
        D=set(x for t in ESC.findall(l) for x in t if x);r=re.sub(r'\b(pf\d+|pv\d+)\s*=(?!=)','',re.sub(r'memcpy\(&(pf\d+|pv\d+), &','memcpy(',re.sub(r'PC_SET_\w+\(g\d+,','(',l)));U=set(G.findall(r))
        meia=re.search(r'PC_SET_\w+V\(g',l) and not D&U # so a metade de baixo muda
        if meia:U|=D
        o.M.append(D if meia else set())
        dv=re.match(r'if \(.*\) \{.*\b(pf\d+) = [^;]*; \} else \1 = [^;]*;$',l) # divisao: grava nos dois lados
        cond=(re.match(r'(if|for|while)\b',l) or re.search(r'\b(if|for|while) \(',l)) and not dv and 'EXCEPTION_INTEGER_OVERFLOW' not in l # (soma com aviso de estouro: grava sempre) V81r: tambem o 'if' no meio da linha
        if cond:o.M[-1]=o.M[-1]|(D-U);U|=D # gravacao que pode nao acontecer: nao prova leitura
        if 'aligned_addr' in l and len(D)==1 and next(iter(D))[0]=='g':o.M[-1]=o.M[-1]|D # lwl/lwr/ldl/ldr: junta com o que ja tinha
        o.W|=D;o.U.append(U);o.D.append(set() if cond else D)
        S=[] if re.search(r'^(PC_SAI\(\); )?return\s*;|^goto\b',l) else [k+1] # V81r: 'return valor' so existe dentro de funcao embutida
        for g in re.findall(r'goto (label_\w+)',l):S.append(rot[g])
        if re.match(r'if \((\w+)\) \{$',l) and re.search(r'const bool %s = \(uint64_t\(0\) == uint64_t\(0\)\);'%re.match(r'if \((\w+)',l)[1],'\n'.join(L[max(0,k-6):k])):pass # desvio que sempre acontece
        elif re.match(r'(\}\s*else )?if\b.*\{$',l):S.append(par[k]+(0 if re.match(r'\}\s*else',L[par[k]]) else 1))
        if re.match(r'\}\s*else\b',l):
            q=par[k]
            while re.match(r'\}\s*else\b',L[q]):q=par[q]
            S=S+[q+1] # quem termina o corpo de cima pula o resto
        if re.match(r'(for|while|do|switch)\b.*\{$',l):S.append(par[k]+1)
        o.suc[k]=S
    for a,b in par.items():
        if re.match(r'(for|while|do)\b',L[a]):o.suc[b]=o.suc[b]+[a]
        if L[a].startswith('switch'):o.suc[a]=o.suc[a]+[k for k in range(a,b) if re.match(r'(case|default)\b',L[k])]
    # pontos: dir (chamada direta), ind (por ponteiro), ret (jr $ra), tudo (o resto)
    o.P={};T0='\n'.join(L)
    for k,l in enumerate(L):
        if 'PC_SAI();' not in l:continue
        if l=='PC_SAI();':
            q=next((x for x in range(k+1,n) if L[x]),None)
            if q is None:o.P[k]=('tudo',None,None);continue
            c=CH.search(L[q]);z=next((x for x in range(q+1,n) if L[x]),None);re_=z if z is not None and L[z]=='PC_ENTRA();' else None
            if c and re_ is not None:o.P[k]=('dir',int(c[1],16),re_)
            elif 'dispatchGuestBranch' in L[q] and 'IndirectCall' in o.B[q] and re_ is not None:o.P[k]=('ind',None,re_)
            else:o.P[k]=('tudo',None,re_)
        elif l=='PC_SAI(); return;':
            a=[x for x in range(k-1,-1,-1) if L[x]][:1];r=a and L[a[0]]=='ctx->pc = jumpTarget;' and any('const uint32_t jumpTarget = PC_U32' in L[x] and '(g31)' in L[x] for x in range(max(0,k-9),k))
            nx=[x for x in range(k+1,n) if L[x]][:2];lab=len(nx)==2 and L[nx[0]]=='}' and re.match(r'goto (label_\w+);$',L[nx[1]]);pc=a and re.match(r'(if \(runtime->eeCheckpointDue\(.*\)\) \{)$',L[a[0]])
            alvo=pc and lab and re.fullmatch(r'label_([0-9a-f]+)',lab[1]);casa=alvo and any(re.fullmatch(r'ctx->pc = 0x0*%su;'%alvo[1],L[x],re.I) for x in range(max(0,k-5),k)) and re.search(r'case 0x0*%su: goto'%alvo[1],T0,re.I)
            o.P[k]=('ret',None,None) if r else ('par',rot[lab[1]],None) if casa else ('tudo',None,None)
        else:o.P[k]=('tudo',None,None)
    o.reto=[] # rotulos de retomada: a entrada pelo comeco (chamada) nao passa por eles
    for k in range(n):
        g=re.match(r'case 0x\w+: goto (label_\w+);$',L[k])
        if g:o.reto.append(rot[g[1]]);o.suc[k]=[]
    vis=set();pi=[0]+o.reto
    while pi:
        x=pi.pop()
        if x in vis or x>=n:continue
        vis.add(x);pi+=o.suc[x]
    o.U=[junto(x) for x in o.U];o.D=[junto(x) for x in o.D];o.M=[junto(x) for x in o.M];o.L=[sys.intern(x) for x in L];o.B=[y if x is None or x!=y else x for x,y in zip(o.L,o.B)];_s={};o.suc=[_s.setdefault(tuple(x),tuple(x)) for x in o.suc]
    o.vis=vis;o.slot={k for k in range(n) if re.match(r'if \(ctx->pc == 0x\w+\) \{$',L[k])} # entrada no meio (vaga de atraso): so por retomada
    return o
AP=re.compile(r'^PC_SET_S32\(g29, \(int32_t\)ADD32\(PC_U32\(g29\), (\d+)\)\);$')
def equilibra(o): # V81s: segue os caminhos a partir da entrada; a pilha tem que ter a mesma altura em toda juncao e voltar a zero em toda saida
    alt={};q=[(0,0)];n=len(o.L)
    while q:
        k,h=q.pop()
        if k>=n:return 'fim'
        if k in alt:
            if alt[k]!=h:return 'juncao'
            continue
        alt[k]=h;l=o.L[k]
        if 'PC_SET' in l and '(g29,' in l:
            m=AP.match(l)
            if not m:return 'calculada'
            v=int(m[1]);h+=v-(1<<32) if v>>31 else v
        if k in o.P and o.P[k][0] in('ret','tudo') and h:return 'saida %s %d'%(o.P[k][0],h)
        for x in o.suc[k]:
            if k in o.slot and x==k+1:continue
            q.append((x,h))
    for r in o.reto: # retomada so em lugar que o caminho normal tambem passa
        if r not in alt:return 'retomada solta'
    return ''
def regra(o):
    T='\n'.join(o.L);w=o.W;r=[]
    for x in GUARDA&o.T:
        if x not in w:r.append('le '+x);continue
        if x[0]=='g':a=re.search(r'WRITE(64|128)\(ADD32\(PC_U32\(g29\), (\d+)\), PC_(?:U64|VEC|U64V)\(%s\)\)'%x,T);b=re.findall(r'PC_SET_(?:U64V?|VEC)\(%s, (?:\(\w+\))?READ(?:64|128)\(ADD32\(PC_U32\(g29\), (\d+)\)'%x,T);ok=a and a[2] in b
        else:
            L=[l for l in o.L if re.search(r'\b%s\b'%x,l)];a={m for l in L for m in re.findall(r'WRITE32\(ADD32\(PC_U32\(g29\), (\d+)\)',l)};b={m for l in L for m in re.findall(r'READ32\(ADD32\(PC_U32\(g29\), (\d+)\)',l)};ok=a&b
        if not ok:r.append('muda '+x)
    if 'g28' in w:r.append('gp')
    t=re.findall(r'PC_SET_\w+\(g29,[^\n]*',T);d=[int(x) for l in t for x in re.findall(r'^PC_SET_S32\(g29, \(int32_t\)ADD32\(PC_U32\(g29\), (\d+)\)\);$',l)]
    if len(d)!=len(t):r.append('pilha calculada')
    elif d and(len([x for x in d if x>>31])!=1 or any((1<<32)-max(d)!=x for x in d if not x>>31) or not[x for x in d if not x>>31]):r.append('pilha pedaco')
    if [x for x in r if 'pilha' in x]:
        o.eq=equilibra(o)
        if not o.eq:r=[x for x in r if 'pilha' not in x]
        else:r=[x+' ('+o.eq+')' if 'pilha' in x else x for x in r]
    return r
WS=re.compile(r'WRITE(64|32)\(ADD32\(PC_U32\(g29\), (\d+)\), (.*)\);$')
def pilha(o,fora):
    # passo 3: lugares da pilha do PS2 usados SO para guardar registrador (s0-s7, fp, ra, f20-f31) viram variaveis. {deslocamento: (reg, tipo)}
    if any(k in o.vis and t=='tudo' and r is None for k,(t,c,r) in o.P.items()):return {} # sai para um pedaco que le a pilha
    if any('px21CasoLocalV80vr' in l for l in o.L):return {} # recursao local: cada volta precisa do seu lugar na pilha
    if any('PC_U32(g29)' in re.sub(r'(READ|WRITE)\d+\(ADD32\(PC_U32\(g29\), \d+\)|PC_SET_\w+\(g\d+, \(int32_t\)ADD32\(PC_U32\(g29\), \d+\)\)','',o.L[k]) for k in o.vis):return {} # V81r: codigo nosso le a pilha direto
    ab=[k for k in o.vis if re.match(r'PC_SET_S32\(g29, .*ADD32\(PC_U32\(g29\), 4\d{9}\)\)\);$',o.L[k])]
    for k in ab: # a abertura da pilha pode acontecer de novo (volta ao comeco)? entao nao mexe
        v=set();q=list(o.suc[k])
        while q:
            x=q.pop()
            if x in v or x>=len(o.L):continue
            v.add(x);q+=o.suc[x]
        if k in v:return {}
    M={};ruim=set();TX=[l for l in o.L]
    for k,l in enumerate(TX):
        if k not in o.vis:continue
        for m in re.finditer(r'(WRITE|READ)(\d+)\(ADD32\(PC_U32\(g29\), (\d+)\)',l):
            off,n=int(m[3]),int(m[2])//8;r=None
            a=re.match(r'WRITE64\(ADD32\(PC_U32\(g29\), \d+\), PC_(?:U64|U64V)\((g(?:1[6-9]|2[0-3]|30|31))\)\);$',l) or re.match(r'PC_SET_U64V?\((g(?:1[6-9]|2[0-3]|30|31)), READ64\(ADD32\(PC_U32\(g29\), \d+\)\)\);$',l)
            if not a:a=re.match(r'\{ float \w+ = (pf(?:2\d|3[01])); uint32_t \w+; std::memcpy\(&\w+, &\w+, sizeof\(\w+\)\); WRITE32\(ADD32\(PC_U32\(g29\), \d+\), \w+\); \}$',l) or re.match(r'\{ uint32_t \w+ = READ32\(ADD32\(PC_U32\(g29\), \d+\)\); float \w+; std::memcpy\(&\w+, &\w+, sizeof\(\w+\)\); (pf(?:2\d|3[01])) = \w+; \}$',l)
            if a:r=a[1]
            if r is None or a and M.get(off,(r,))[0]!=r:ruim|=set(range(off,off+n))
            else:M[off]=(r,n);
    # o mesmo lugar tocado de outro jeito, ou sobreposto: fica na pilha
    X={}
    for off,(r,n) in M.items():
        if set(range(off,off+n))&ruim or any(o2!=off and off<o2+M[o2][1] and o2<off+n for o2 in M):continue
        W=[l for k,l in enumerate(TX) if k in o.vis and re.search(r'WRITE(64|32)\(ADD32\(PC_U32\(g29\), %d\)'%off,l)];Rr=[l for k,l in enumerate(TX) if k in o.vis and re.search(r'READ(64|32)\(ADD32\(PC_U32\(g29\), %d\)'%off,l)]
        if len(W)==1 and Rr:X[off]=(r,n)
    # ponteiro para dentro da area guardada (sp + deslocamento usado como valor)
    for k,l in enumerate(TX):
        if k in o.vis:
            for m in re.finditer(r'PC_SET_\w+\(g(?!29,)\d+, \(int32_t\)ADD32\(PC_U32\(g29\), (\d+)\)\)',l):X.pop(int(m[1]),None)
    return X
NOMES={}
def main(extra=()):
    E,S=sys.argv[1:3];t0=time.time();K={};err=C.Counter();arq={}
    for f in sorted(os.listdir(E)):
        m=re.match(r'sub_([0-9A-F]{8})_\w+\.cpp$',f)
        if not m:continue
        try:o=ler(E+'/'+f);a=int(m[1],16);K[a]=o;arq[a]=f
        except Exception as e:err[str(e)[:50]]+=1
    fora={a:r for a,o in K.items() if(r:=regra(o))}
    for a in extra:fora.setdefault(a,['suspeito'])
    if len(sys.argv)>3:
        for l in open(sys.argv[3]):
            m=re.search(r'sub_([0-9A-F]{8})',l)
            if m:fora.setdefault(int(m[1],16),['lista'])
    ENT={a:set() for a in K};pais=C.defaultdict(set)
    for a,o in K.items():
        for t,c,_ in o.P.values():
            if t=='dir':pais[c].add(a)
    TUDO=GUARDA|RES|ARG|{'g%d'%x for x in range(1,32)}|{'pf%d'%x for x in range(32)}
    # conjuntos como bits (rapido). real=True: so leituras provadas (sem os 'talvez' de ponteiro, sistema e parada), para achar quem foge da regra
    NB={};
    def bits(X):
        r=0
        for x in X:
            if x not in NB:NB[x]=1<<len(NB)
            r|=NB[x]
        return r
    def nomes(r):return {x for x,b in NB.items() if r&b}
    bG,bR,bA,bT,bSP,bGP=bits(GUARDA),bits(RES),bits(ARG),bits(TUDO),bits({'g29'}),bits({'g28'})
    for o in K.values():
        o.bU=[bits(x) for x in o.U];o.bR=[u if not re.match(r'(WRITE(64|128)\(ADD32\(PC_U32\(g29\), \d+\), PC_\w+\(g([4-9]|1[01])\)\);|\{ float \w+ = pf1[2-9]; .*WRITE32\(ADD32\(PC_U32\(g29\)|WRITE32\(ADD32\(PC_U32\(g29\), \d+\), .*pf1[2-9])',l) else bits({'g29'}) for u,l in zip(o.bU,o.L)];o.bD=[~bits(x) for x in o.D];o.bT=bits(o.T);o.bV=bits(pv(o.T));o.rec={r for _,_,r in o.P.values() if r is not None};o.dep={x for k,(_,_,r) in o.P.items() if r is not None for x in range(k+1,r)}
        o.bR=[u&~bits(m) for u,m in zip(o.bR,o.M)];o.bU=[_I.setdefault(x,x) for x in o.bU];o.bR=[_I.setdefault(x,x) for x in o.bR];o.bD=[_I.setdefault(x,x) for x in o.bD];del o.M
        o.ord=[k for k in range(len(o.L)-1,-1,-1) if k in o.vis]
    bE={False:{a:0 for a in K},True:{a:0 for a in K}};DM={a:0 for a in K};PT={False:{a:0 for a in K},True:{a:0 for a in K}} # V81r: DM = o que a funcao devolve alem do resultado, porque alguem le depois
    FO=set(fora)
    def vida(o,a,real=False,dm=False):
        n=len(o.L);v=[0]*(n+1);v[n]=o.bT&(bG|bR|bSP|(DM[a] if dm else 0))|o.bV|(o.bT if a in FO else 0);jun={};E=bE[real];mu=1
        if real:v[n]&=bR|o.bV|(DM[a] if dm else 0)
        while mu:
            mu=0
            for k in o.ord:
                s=0
                for x in (o.suc[k] if not real or k not in o.slot else o.suc[k][1:]):s|=v[x if x<n else n]
                if k in o.dep:w=s
                elif k in o.rec:jun[k]=s;w=s
                elif k in o.P:
                    t,c,r=o.P[k]
                    if t=='tudo':w=0 if real else bT|o.bT
                    elif t=='par':w=v[c]|(0 if real else o.bV)
                    elif t=='ret':w=v[n]|bR&~(bR if real else 0)
                    else:
                        if t=='dir' and c in E and c not in fora:base=E[c]
                        elif real:base=0
                        else:base=bA|bits({'g2','g3'}) if t=='ind' else bT
                        w=base|s&(bG|bGP|bSP|(PT[real][c] if t=='dir' and c in DM else 0))|s&o.bV|(0 if real else o.bV)
                else:w=s&o.bD[k]|(o.bR if real else o.bU)[k]
                if w!=v[k]:v[k]=w;mu=1
        return v,jun
    volta=0;solta={};sobe=C.defaultdict(set)
    for c,ps in pais.items():
        for p in ps:
            if p in K:sobe[c].add(p)
    def fecha(real,fila): # ponto fixo unico: o que cada uma le (bE), o que so passa por ela (PT) e o que devolve a mais (DM)
        nonlocal volta
        while fila:
            volta+=1;p=set()
            for a in fila:
                o=K[a];v,jr=vida(o,a,real);e=v[0]&bT&~bG&~bGP
                if e&~bE[real][a]:bE[real][a]|=e;p|=sobe[a]
                if DM[a]:
                    v,jr=vida(o,a,real,True);e=(v[0]|~o.bT)&DM[a]
                    if e&~PT[real][a]:PT[real][a]|=e;p|=sobe[a]
                if not real:continue
                for k,(t,c,r) in o.P.items(): # quem le, depois de uma chamada, algo que so o alvo sabe: o alvo passa a devolver
                    if k not in o.vis or r is None or t=='tudo':continue
                    x=jr.get(r,0)&o.bT&~(bG|bR|bGP|bSP|o.bV)|DM[a]&~o.bT
                    if t=='dir' and c in DM:
                        if x&~DM[c]:DM[c]|=x;p.add(c);p|=sobe[c]
                    elif t=='ind' and x:solta.setdefault(a,{})[r]=x
            fila=p
    fecha(True,set(K));fecha(False,set(K))
    ENT={a:nomes(e) for a,e in bE[False].items()};REAL={'%08X'%a:sorted(nomes(e)) for a,e in bE[True].items()}
    def direto(x): # chamada pelo nome (o compilador pode juntar a funcao aqui) e ponto seguro no lugar
        def f(m):
            c=int(m[2],16);return 'px21chamada::chamar<%s>(%s0x%su'%(arq[c][:-4],m[1],m[2]) if c in arq else m[0]
        x=re.sub(r'runtime->eeCheckpointDue\((\w*)\)',lambda m:'px21chamada::ponto(runtime%s)'%(', '+m[1] if m[1] else ''),re.sub(r'px21chamada::chamar\((rdram, ctx, runtime, px21f, )0x([0-9A-Fa-f]+)u',f,x))
        x=x.replace('px21chamada::ponto(runtime, 29491u)','px21girando::volta(runtime)') # V81u: espera girando
        x=re.sub(r'if \(!runtime->dispatchGuestBranch\(rdram, ctx, (\w+), (\w+), (\w+), PS2Runtime::GuestBranchKind::IndirectCall, "JALR"\)\)',r'static px21girando::Lembra px21p; if (!px21girando::porPonteiro(rdram, ctx, runtime, px21p, \1, \2, \3))',x) # V81u: por ponteiro
        if 'px21girando::' in x:x=x.replace('#include "px21_codigo_pc.h"','#include "runtime/reescrita/px21_girando.h" // PX21 V81u\n#include "px21_codigo_pc.h"',1)
        if 'px21chamada::' in x and 'reescrita/px21_chamada.h"' not in x:x=x.replace('#include "px21_codigo_pc.h"','#include "runtime/reescrita/px21_chamada.h" // PX21 V80vl\n#include "px21_codigo_pc.h"',1)
        return x
    os.makedirs(S,exist_ok=True);N=C.Counter();viola=C.Counter();vio={}
    def carga(o,X):return ' '.join([('PC_LV(%s,%s);' if x in o.vec else 'PC_L(%s,%s);')%(x,x[1:]) if x[0]=='g' else '%s=ctx->f[%s];'%(x,x[2:]) if x[:2]=='pf' else '%s=ctx->vu0_vf[%s];'%(x,x[2:]) for x in sorted(X)])
    def grava(o,X):return ' '.join([('PC_GV(%s,%s);' if x in o.vec else 'PC_G(%s,%s);')%(x,x[1:]) if x[0]=='g' else 'ctx->f[%s]=%s;'%(x[2:],x) if x[:2]=='pf' else 'ctx->vu0_vf[%s]=%s;'%(x[2:],x) for x in sorted(X)])
    for a,o in K.items():
        v,jun=vida(o,a,False,True);_,jr=vida(o,a,True,True);e0=v[0]
        for x in o.reto:e0|=v[x]
        v={k:nomes(v[k]) for k in {c for t,c,_ in o.P.values() if t=='par'}};jun={k:nomes(x) for k,x in jun.items()}
        for k,(t,c,r) in o.P.items(): # depois de chamada, alguem le registrador que a chamada pode ter estragado?
            if r is not None and t!='tudo' and k in o.vis:
                x=nomes(jr.get(r,0)&o.bT&~(bG|bR|bGP|bSP|o.bV|(DM[c] if t=='dir' and c in DM else o.bT if t=='dir' else 0)))
                if x:viola.update(x);vio.setdefault(a,set()).update(x)
        N['ent antes']+=len(o.ent)*(1+sum(r is not None and k in o.vis for k,(_,_,r) in o.P.items()));N['sai antes']+=len(o.sai)*sum(k in o.vis for k in o.P)
        if False:
            grava_arq(S+'/'+arq[a],direto(o.s));N['ent agora']+=len(o.ent)*(1+sum(r is not None and k in o.vis for k,(_,_,r) in o.P.items()));N['sai agora']+=len(o.sai)*sum(k in o.vis for k in o.P);N['fora']+=1;continue
        B=list(o.B);PIL={} if a in fora else pilha(o,fora);N['fora']+=a in fora;N['guardados']+=len(PIL);N['com pilha']+=bool(PIL)
        for off,(rg,n) in PIL.items():
            for k,l in enumerate(o.L):
                if k in o.vis and re.search(r'(WRITE|READ)(64|32)\(ADD32\(PC_U32\(g29\), %d\)'%off,l):
                    i=B[k].find('//');cm=B[k][i:] if i>=0 else '';vb=rg in o.vec;W='WRITE' in l
                    B[k]='    '+('sp%d = %s;'%(off,('PC_U64V(%s)'%rg if vb else rg)) if W else ('PC_SET_U64V(%s, sp%d);'%(rg,off) if vb else '%s = sp%d;'%(rg,off)))+' '+cm
        guarda=' '.join(('WRITE64(ADD32(PC_U32(g29), %d), sp%d);'%(f_,f_) if x[0]=='g' else 'WRITE32(ADD32(PC_U32(g29), %d), std::bit_cast<uint32_t>(sp%d));'%(f_,f_)) for f_,(x,_) in sorted(PIL.items()))
        cheio=any(k in o.vis and(t=='par' or t=='tudo' and(r_ is not None or o.reto) or t=='dir' and(c not in K or c in fora)) for k,(t,c,r_) in o.P.items());ch=any(k in o.vis and t in('dir','ind') for k,(t,_,_) in o.P.items())
        for k,(t,c,r) in o.P.items():
            if k not in o.vis: # nunca alcancado: fica completo
                B[k]=B[k].replace('PC_SAI();',grava(o,o.sai))
                if r is not None:B[r]=B[r].replace('PC_ENTRA();',carga(o,o.ent))
                continue
            seg=t=='ind' or t=='dir' and c in K and c not in fora
            if t in('ret','par') and a in fora:X=o.sai
            elif t=='ret':X=o.sai&(nomes(DM[a])|RES|(GUARDA if cheio else set())|({'g29'} if ch or cheio else set()))|pv(o.sai)
            elif t=='par':X=o.sai&(v[c]|{'g29'})|pv(o.sai)
            elif not seg:X=o.sai
            else:X=o.sai&((ENT[c]|nomes(PT[False][c]) if t=='dir' else ARG|{'g2','g3'}|nomes(solta.get(a,{}).get(r,0)))|{'g29','g28'})|pv(o.sai)
            N['sai agora']+=len(X);B[k]=B[k].replace('PC_SAI();',(guarda+' ' if t=='par' and guarda else '')+grava(o,X))
            if r is not None:
                Y=o.ent&jun.get(r,set())&(RES|nomes(DM[c] if t=='dir' else solta.get(a,{}).get(r,0)))|pv(o.ent) if seg else o.ent
                N['ent agora']+=len(Y);Z=sorted(x for x in o.ent-Y-GUARDA-{'g28','g29'} if seg and x[:2]!='pv');B[r]=B[r].replace('PC_ENTRA();',(carga(o,Y)+(' PC_LIXO('+' '.join(('LV(%s,%s)' if x in o.vec else 'LG(%s,%s)' if x[0]=='g' else 'LF(%s,%s)')%(x,re.sub(r'\D','',x)) for x in Z)+')' if Z else '')).strip())
        E0=(nomes(e0)|({'g29'} if PIL and o.reto else set()))&o.ent;N['ent agora']+=len(E0)
        cab=re.sub(r'#define PC_(ENTRA|SAI)\(\).*\n','',o.cab).replace('passada do conversor','passada do conversor + V81q: ligada')
        cab=re.sub(r'\b(uint64_t g\d+|float pf\d+);',r'\1 = 0;',cab);cab=re.sub(r'\b(__m128i g\d+);',r'\1 = _mm_setzero_si128();',cab);cab=re.sub(r'\b(__m128 pv\d+);',r'\1 = _mm_setzero_ps();',cab)
        dp=''
        if PIL:
            dp=' '+' '.join('uint64_t sp%d = 0;'%f_ if x[0]=='g' else 'float sp%d = 0;'%f_ for f_,(x,_) in sorted(PIL.items()))
            if o.reto:dp+=' if (ctx->pc != 0x%xu) { '%a+' '.join('sp%d = READ64(ADD32(PC_U32(g29), %d));'%(f_,f_) if x[0]=='g' else 'sp%d = std::bit_cast<float>(READ32(ADD32(PC_U32(g29), %d)));'%(f_,f_) for f_,(x,_) in sorted(PIL.items()))+' }'
        J='\n'.join(B)
        grava_arq(S+'/'+arq[a],direto(cab+carga(o,E0)+dp+J+'\n}\n'))
    json.dump({'%08X'%a:sorted(x) for a,x in ENT.items()},open(S+'/entradas.json','w'));json.dump(REAL,open(S+'/reais.json','w'));json.dump({'%08X'%a:r for a,r in fora.items()},open(S+'/fora.json','w'))
    print('lidas',len(K),'erros',err.most_common(4),'| fora da regra',len(fora),C.Counter(re.sub(r'\w*\d+$','',x[0]) for x in fora.values()).most_common(6),'| voltas',volta,'%.0fs'%(time.time()-t0))
    print('registradores guardados na pilha que viraram variavel:',N['guardados'],'em',N['com pilha'],'funcoes')
    print('cargas %d -> %d (-%.0f%%) | devolucoes %d -> %d (-%.0f%%)'%(N['ent antes'],N['ent agora'],100-100*N['ent agora']/N['ent antes'],N['sai antes'],N['sai agora'],100-100*N['sai agora']/N['sai antes']))
    json.dump({'%08X'%a:sorted(x) for a,x in vio.items()},open(S+'/violam.json','w'))
    json.dump({'%08X'%a:sorted(nomes(x)) for a,x in DM.items() if x},open(S+'/devolve.json','w'));print('devolvem algo a mais:',sum(1 for x in DM.values() if x),'| por ponteiro:',len(solta))
    novos=set()
    if novos and not extra:
        q=list(novos)
        while q:
            for t,c,_ in K[q.pop()].P.values():
                if t=='dir' and c in K and c not in novos:novos.add(c);q.append(c)
        print('suspeitos',len(vio),'-> completos com tudo que chamam:',len(novos));return novos # V81u: volta para quem chamou, que solta tudo antes de recomecar (antes o jogo ficava 2 vezes na memoria)
    print('leem depois da chamada algo que ela pode estragar:',len(vio),viola.most_common(6),['%08X %s'%(a,sorted(x)) for a,x in list(vio.items())[:10]])
if __name__=='__main__':
    n=main()
    while n:
        import gc;_J.clear();_I.clear();gc.collect();n=main(n)
