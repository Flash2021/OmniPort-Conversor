#!/usr/bin/env python3
# PX21 V81u: ENXERTAR. Leva as pecas de PC de um jogo pronto para as funcoes IGUAIS de outro jogo do mesmo motor, sozinho.
#  aprender PRONTO_DIR LIMPO_DIR ELF : compara a funcao do jogo pronto (com as nossas pecas) com a recem-convertida (etapa 3) e guarda so as nossas linhas (enxertos.json).
#  aplicar LIMPO_DIR ELF [px21_enderecos.h do jogo pronto] : nas funcoes de codigo igual, poe as nossas linhas no mesmo lugar, com os enderecos do jogo novo.
# Mapa de enderecos: codigo igual monta endereco na mesma instrucao dos dois lados -> cada par da um voto. Endereco sem voto ou com voto dividido = nao aplica.
import sys,os,re,json,glob,struct,hashlib,difflib,collections as C,bisect,importlib.util as U
A=os.path.dirname(os.path.abspath(__file__));BASE=os.environ.get('ENXERTOS') or A+'/enxertos.json'
def mod(n):
    a=sys.argv;sys.argv=['x','so'];s=U.spec_from_file_location(n,A+'/'+n+'.py');M=U.module_from_spec(s);s.loader.exec_module(M);sys.argv=a;return M
R=mod('reconhecer');PT=mod('ponteiros')
f=lambda d:{int(re.search(r'sub_([0-9A-F]{8})_',p)[1],16):p for p in glob.glob(d+'/sub_*.cpp')}
PULA=re.compile(r'(ctx->pc = 0x[0-9A-Fa-f]+u;|label_[0-9a-f]+:|case 0x[0-9a-f]+u:.*|px21RetomadaPerdida.*|default: break;|switch \(ctx->pc\) \{|#ifdef _DEBUG|#endif|[{}]|)$')
PECA=re.compile(r'px21(?!chamada|Casos|CasoLocal|_salto|Retomada|f\b|CpuFpuV21|girando)\w*(::|\()|PX21_(?!EE_|CTX)\w+\(|\bz\.\w|getenv\("PX21_(?:FOLGA_TELA|SOM_COPIAS_EXTRAS)"|\bif ?\(!z\b|\bpx21_copiado_\w+(;|:)|= 1\.0f; *// PX21|syncMovieClockV59')
DIAG=re.compile(r'px21DiagSomV80bc|px21PrintfV80db|px21EndCaptureV80bc|px21ScriptTraceV80au|px21DiagRetornoV80rx|px21DiagNativaV80rx|\bb10_\w+|px21caixa::|px21censotempo::|g_px21FotoGs\w*|px21atrasada::pesoDeTeste') # so diagnostico: nao vai
def ajudas(t): # funcoes proprias escritas antes da funcao do jogo: nome -> texto
    r={}
    for g in re.finditer(r'^(?:static |inline )+[\w:<>]+[ *&]+(\w+)\([^;{]*\)[^;{]*\{',t,re.M):
        d=0;j=g.end()-1
        while True:
            d+=(t[j]=='{')-(t[j]=='}');j+=1
            if d==0 or j>=len(t):break
        r[g[1]]=t[g.start():j]
    return r
def corpo(p): # linhas de verdade: (texto igualado, numero da linha no arquivo)
    L=open(p,errors='replace').read().split('\n');i=next((k for k,l in enumerate(L) if re.match(r'^(static )?(inline )?void \w+\(uint8_t ?\* ?rdram',l) and l.rstrip().endswith('{') and re.search(r'void sub_[0-9A-F]{8}_|void \w+_0x',l)),None);r=[]
    if i is None:return L,0,r
    cm=False
    for k in range(i+1,len(L)):
        s=L[k]
        if cm:
            if '*/' in s:cm=False
            continue
        if '/*' in s and '*/' not in s:cm=True;s=s[:s.index('/*')]
        s=re.sub(r'\s//(?! 0x).*$','',re.sub(r'/\*.*?\*/','',s)).strip()
        if s.startswith('//') or PULA.match(s) or 'PS_LOG_ENTRY' in s:continue
        s=re.sub(r'do \{ uint(\d+)_t _value = static_cast<uint\1_t>\((.*)\); FAST_WRITE\1\((0x[0-9A-Fa-f]+u), _value\); \} while \(0\);',r'FAST_WRITE\1(\3, (uint\1_t)(\2));',s);s=re.sub(r'do \{ __m128i _value = \((.*)\); FAST_WRITE128\((0x[0-9A-Fa-f]+u), _value\); \} while \(0\);',r'FAST_WRITE128(\2, \1);',s)
        s=re.sub(r'(PX21_EE_\w+_V5\(ctx, )\w+',r'\g<1>0u',s).replace('eeCheckpointDue(29491u)','eeCheckpointDue()');s=re.sub(r'(branch_taken_0x[0-9a-f]+ = \(GPR_S)32',r'\g<1>64',s)
        if re.match(r'ctx->vu0_vf\[0\] ?= ?_mm_set_ps\(',s):continue # V81x: vf0 nunca muda; o tradutor novo nem escreve
        r.append((re.sub(r'\s+','',s),k))
    return L,i,r
def enderecos(q): # enderecos que a funcao usa, na ordem das instrucoes: chamados (jal) e montados (lui + parte baixa)
    s={};o=[]
    for x in q:
        p=x>>26;rs=x>>21&31;rt=x>>16&31;im=((x&65535)^32768)-32768
        if p==3:o.append((x&0x3FFFFFF)<<2)
        elif p==15:s[rt]=(x&65535)<<16
        elif (p in(9,) or p>=32) and rs in s:
            o.append((s[rs]+im)&0xFFFFFFFF)
            if p==9 and rs!=rt:s.pop(rt,None)
            elif p==9 or p<40:s.pop(rt,None)
        elif p in(9,10,11,12,13,14) or 32<=p<40:s.pop(rt,None)
        elif p==0:s.pop(x>>11&31,None)
    return o
def pares(Fa,Ha,Fb): # funcao de la -> funcao daqui: codigo unico dos dois lados e, a partir dai, pelas chamadas na mesma ordem. Ha = {funcao: (codigo, enderecos)}
    ia=C.defaultdict(list);ib=C.defaultdict(list);hb={x:R.marca(R.norma(q)) for x,q in Fb.items()}
    for x,(h,_) in Ha.items():ia[h].append(x)
    for x,h in hb.items():ib[h].append(x)
    P={v[0]:ib[h][0] for h,v in ia.items() if len(v)==1 and len(ib.get(h,()))==1};X=sorted(P);ult=[];idx=[];ant={};M=C.defaultdict(C.Counter)
    for e in X: # ancoras na mesma ordem dos dois lados; entre duas vizinhas, codigo repetido casa pela ordem quando a quantidade e igual
        i=bisect.bisect_left(ult,P[e])
        if i==len(ult):ult.append(P[e]);idx.append(e)
        else:ult[i]=P[e];idx[i]=e
        ant[e]=idx[i-1] if i else None
    ok=[];e=idx[-1] if idx else None
    while e is not None:ok.append(e);e=ant[e]
    ok=ok[::-1];EA=sorted(Ha);EB=sorted(hb)
    for x,y in zip([None]+ok,ok+[None]):
        ga=C.defaultdict(list);gb=C.defaultdict(list)
        for z in EA[bisect.bisect_right(EA,x) if x else 0:bisect.bisect_left(EA,y) if y else None]:ga[Ha[z][0]].append(z)
        for z in EB[bisect.bisect_right(EB,P[x]) if x else 0:bisect.bisect_left(EB,P[y]) if y else None]:gb[hb[z]].append(z)
        for h,v in ga.items():
            if len(v)==len(gb.get(h,())):
                for u,w in zip(v,gb[h]):P.setdefault(u,w)
    fila=list(P)
    eb={}
    while fila:
        x=fila.pop();y=P[x];eb[y]=eb.get(y) or enderecos(Fb[y])
        for u,w in zip(Ha[x][1],eb[y]):
            M[u][w]+=1
            if u in Ha and w in hb and u not in P and Ha[u][0]==hb[w]:P[u]=w;fila.append(u)
    return P,M
mask=lambda s:re.sub(r'\b\d+(\.\d+f)?\b','#',re.sub(r'0x[0-9A-Fa-f]+u?|(?<=label_)[0-9a-f]+','X',s))
marca=lambda r:hashlib.sha1('\n'.join(mask(s) for s,_ in r).encode()).hexdigest()[:16]
def sinal(L):s=re.sub(r'"(\\.|[^"\\])*"|\'(\\.|[^\'\\])\'|//.*','','\n'.join(L));return s.count('{')-s.count('}'),s.count('(')-s.count(')')
if sys.argv[1]=='aprender':
    V,N=f(sys.argv[2]),f(sys.argv[3]);a,t,F,_,_=PT.partes(R,sys.argv[4]);S={};q=C.Counter();ex={}
    for x in sorted(set(V)&set(N)):
        tv=open(V[x],errors='replace').read()
        if not PECA.search(tv):continue
        q['com peca']+=1;LV,iv,v=corpo(V[x]);LN,_,n=corpo(N[x])
        if 'PX21_baseline_sub_' in tv:q['otimizacao antiga: hoje e regra geral (passar.py)']+=1;continue
        if len(v)>9000 or x not in F:q['grande demais ou outro corte']+=1;continue
        H=[];ruim=None
        for op,i,j,k,l in difflib.SequenceMatcher(None,[s for s,_ in n],[s for s,_ in v],autojunk=False).get_opcodes():
            if op=='equal':continue
            novas=v[k:l]
            # espera do PS2 que tiramos de proposito: a chamada some, a marca de volta continua
            g=[re.search(r'0x([0-9A-Fa-f]{6})u,\s*0x([0-9A-Fa-f]{6})u\)\)\s*return;\s*\}',s) for s,_ in n[i:j]]
            if any(g) and all(z is None or ('0x%su, 0x%su'%z.groups() not in tv and re.search('label_%s:'%z[2],tv,re.I)) for z in g) and not any(PECA.search(LV[y]) for _,y in novas):
                for z in range(i,j):
                    if g[z-i]:H.append([z,z+1,[''],0]);q['esperas tiradas']+=1
                continue
            if not any(PECA.search(LV[y]) and not DIAG.search(LV[y]) for _,y in novas):
                q['diferencas sem peca (fica a nova)']+=1;continue
            y0,y1=novas[0][1],novas[-1][1]
            for d in range(40): # fecha as chaves
                b=sinal(LV[y0:y1+1])
                if b[0]<=0:break
                y1+=1
            tira=sinal([LN[z] for _,z in n[i:j]]) if j>i else (0,0)
            if sinal(LV[y0:y1+1])!=((sinal(LN[n[i][1]:n[j-1][1]+1])) if j>i else (0,0)):ruim='chaves nao fecham';break
            li=[];k0=y0
            while k0<=y1: # tira o diagnostico de dentro da peca: linha (ou bloco) inteira
                if DIAG.search(LV[k0]):
                    k1=k0
                    while k1<y1 and (sinal(LV[k0:k1+1])!=(0,0) or not re.search(r'[;{}]$|^\s*#',re.sub(r'\s*//.*$','',LV[k1]).rstrip())):k1+=1
                    if sinal(LV[k0:k1+1])==(0,0) and not any(re.search(r'\breturn;|goto ',z) for z in LV[k0:k1+1]):k0=k1+1;continue
                li.append(LV[k0]);k0+=1
            if not any(PECA.search(z) for z in li):q['so diagnostico']+=1;continue
            H.append([i,j,li,int(i==j==0 and not any('switch (ctx->pc)' in z for z in LV[iv:y0]))]) # 1 = logo na abertura da funcao, antes das entradas
        if ruim:q[ruim]+=1;ex.setdefault('chaves',[]).append('%x'%x);continue
        tx='\n'.join('\n'.join(h[2]) for h in H)
        if DIAG.search(tx):q['peca misturada com diagnostico']+=1;ex.setdefault('mistura',[]).append('%x'%x);continue
        AJ=ajudas(tv);usa=[];pend=[tx]
        while pend:
            y=pend.pop()
            for a_,c_ in AJ.items():
                if a_ not in usa and a_ not in('px21CasoLocalV80vr',) and re.search(r'\b%s\b'%a_,y):usa.append(a_);pend.append(c_)
        if not H:q['so em comentario ou inicio']+=1;continue
        inc=[l.split('//')[0].strip() for l in tv.split('\n') if l.startswith('#include')]+[l.split('//')[0].strip() for l in tv.split('\n') if re.match(r'(struct|class|namespace|extern) [^\n]*[;}]\s*(//.*)?$',l) and 'px21' in l and not DIAG.search(l)] # e as declaracoes de uma linha
        S['%X'%x]={'m':marca(n),'c':R.marca(R.norma(F[x])),'h':H,'inc':inc,'aj':'\n'.join(AJ[a_] for a_ in AJ if a_ in usa)};q['guardadas']+=1
    json.dump({'jogo':os.path.basename(sys.argv[4]),'f':S,'cod':{'%X'%x:[R.marca(R.norma(c)),len(c),enderecos(c)] for x,c in F.items()}},open(BASE,'w'));print(dict(q),'| base %.0f KB'%(os.path.getsize(BASE)/1e3));print({k:v[:12] for k,v in ex.items()})
else: # aplicar LIMPO_DIR ELF [enderecos.h]
    B=json.load(open(BASE));N=f(sys.argv[2]);a,t,F,_,_=PT.partes(R,sys.argv[3]);Ha={int(x,16):(v[0],v[2]) for x,v in B['cod'].items()};tam={int(x,16):v[1]*4 for x,v in B['cod'].items()};P,M=pares(None,Ha,F);LP=sorted(Ha);q=C.Counter();falta=C.defaultdict(list);feitas=[]
    if os.environ.get('PROVA'):print('PROVA (mesmo jogo): funcoes erradas',sum(x!=y for x,y in P.items()),'enderecos errados',sum(u!=v.most_common(1)[0][0] for u,v in M.items()))
    def leva(u): # endereco de la -> daqui (None = nao sabemos)
        k=bisect.bisect_right(LP,u)-1
        if k>=0 and u<LP[k]+tam[LP[k]]:return P[LP[k]]+u-LP[k] if LP[k] in P else None
        v=M.get(u)
        if v:
            c=v.most_common(2);return c[0][0] if len(c)==1 or c[0][1]>=4*c[1][1] else None
        viz=[w for w in (u-8,u-4,u+4,u+8,u-16,u+16) if len(M.get(w,()))==1];d={next(iter(M[w]))-w for w in viz};return u+d.pop() if len(d)==1 and len(viz)>=2 else None # vizinhos concordam
    for x,e in B['f'].items():
        x=int(x,16);y=P.get(x)
        if y is None or y not in N:q['sem funcao igual']+=1;falta['sem funcao igual'].append('%X'%x);continue
        L,i0,n=corpo(N[y])
        if marca(n)!=e['m']:q['texto diferente']+=1;falta['texto diferente'].append('%X'%x);continue
        sem=[];O=list(L)
        def troca(g):
            v=int(g[1],16)
            if not 0x100000<=v<0x2A0000 or v&0xFFFF==0:return g[0] # redondo = limite, nao endereco
            w=leva(v)
            if w is None:sem.append('%X'%v);return g[0]
            return '0x%Xu'%w if g[2] else '0x%X'%w
        for i,j,li,topo in sorted(e['h'],key=lambda z:(-z[0],z[3])):
            velho={mask(n[k][0]):L[n[k][1]] for k in range(i,j)};nv=[]
            for l in li:
                s=re.sub(r'\s+','',re.sub(r'\s//(?! 0x).*$','',l))
                if mask(s) in velho and s and not PECA.search(l):nv.append(velho[mask(s)]);continue
                if not PECA.search(l) and re.search(r'ADD32\(GPR_U32\(ctx, (?!29\b)\d+\), \d{4,}\)',l):sem.append('parte baixa')
                nv.append(re.sub(r'(?:sub_|label_)[0-9A-Fa-f]+(?:_0x[0-9a-f]+)?',lambda g:g[0],re.sub(r'\b0x([0-9A-Fa-f]+)(u?)\b',troca,l)))
                for g in re.findall(r'label_([0-9a-f]+)',nv[-1]):
                    w=leva(int(g,16));nv[-1]=nv[-1].replace('label_'+g,'label_%x'%w) if w else nv[-1]
            p0=n[i][1] if i<len(n) else n[-1][1]+1
            if len(e['h'])==1 and i==j and not any(re.search(r'^\s*\w+:$|\bz\(',l) for l in nv):nv=['    { // enxerto']+nv+['    }'] # variaveis dela ficam dentro do bloco
            if topo:O[i0+1:i0+1]=nv
            elif j>i:O[p0:n[j-1][1]+1]=nv
            else:
                p1=p0
                while p0>i0+1 and re.match(r'\s*(// 0x|ctx->pc = 0x[0-9A-Fa-f]+u;)',O[p0-1]):p0-=1 # antes do comentario da instrucao
                while p0<p1 and not re.match(r'\s*// 0x',O[p0]):p0+=1 # [AF28] ctx->pc sem comentario de instrucao = destino do desvio: a peca fica DEPOIS dele (a espera do quadro confere o endereco; antes, girava sem dormir)
                O[p0:p0]=nv
        for g in sorted(set(re.findall(r'goto label_([0-9a-f]+);','\n'.join(O)))-set(re.findall(r'^\s*label_([0-9a-f]+):','\n'.join(O),re.M))): # a peca pula para um ponto que ninguem marcava
            z=next((k for k,l in enumerate(O) if re.match(r'\s*// 0x0*%s:'%g,l)),None)
            if z is None:sem.append('ponto '+g)
            else:O.insert(z,'label_%s:'%g)
        if e.get('aj'):
            aj=re.sub(r'\b0x([0-9A-Fa-f]+)(u?)\b',troca,e['aj']);O.insert(i0,aj) # funcoes proprias que a peca usa
        if sem:q['endereco desconhecido']+=1;falta['endereco desconhecido'].append('%X (%s)'%(x,' '.join(sorted(set(sem)))[:60]));continue
        for k_ in ('idioma','ponteiro'): # estas pecas tem uma parte por motor
            if 'px21%s::'%k_ in '\n'.join(O):e['inc']=e['inc']+['#include "runtime/reescrita/px21_%s_motor.h"'%k_]
        vi=set();O2=[] # a peca ja trouxe a marca de volta de uma chamada: a que estava antes sobra (fica a primeira)
        for l_ in '\n'.join(O).split('\n'):
            g=re.match(r'\s*(label_[0-9a-f]+):(.*)',l_)
            if g and g[1] in vi:
                O2.append(g[2]);continue
            if g:vi.add(g[1])
            O2.append(l_)
        O=O2
        t='\n'.join(O);tem=set(re.findall(r'^#include.*',t,re.M));mais=[c for c in e['inc'] if c not in tem and 'ps2_log' not in c]
        t=t.replace('#include "ps2_runtime.h"\n','#include "ps2_runtime.h"\n'+''.join(c+' // enxerto\n' for c in mais),1)
        if not os.environ.get('SO_VER'):open(N[y],'w').write(t)
        q['aplicadas']+=1;feitas.append('%X -> %X'%(x,y))
    print(dict(q),'| funcoes pareadas',len(P),'de',len(Ha),'| enderecos conhecidos',len(M))
    for k,v in falta.items():print(' ',k+':',', '.join(v[:14]))
    if len(sys.argv)>4: # px21_enderecos.h do jogo pronto -> daqui
        o=[];ok=0
        for l in open(sys.argv[4]):
            g=re.match(r'(inline constexpr uint32_t (\w+) = )0x([0-9A-Fa-f]+)u;(.*)',l)
            if g:
                w=leva(int(g[3],16));ok+=w is not None;l='%s0x%Xu;%s%s\n'%(g[1],w or 0xF0000000+len(o)*4,g[4],'' if w else ' FALTA: conferir a mao')
            g=re.match(r'#define PX21_FN_([0-9A-F]+) ',l)
            if g: # funcao do jogo chamada pelo nome
                w=leva(int(g[1],16));w=w if w in F else None;ok+=w is not None
                l='#define PX21_FN_%s sub_%08X_0x%x\n'%(g[1],w,w) if w else 'inline void px21_falta_%s(uint8_t *, R5900Context *, PS2Runtime *) { std::fputs("FALTA a funcao %s\\n", stderr); std::abort(); } // FALTA: conferir a mao\n#define PX21_FN_%s px21_falta_%s\n'%((g[1],)*4)
            if l.startswith('#include <cstdint>'):l+='#include <cstdio>\n#include <cstdlib>\n'
            o.append(l)
        open(os.path.dirname(os.path.abspath(sys.argv[2]))+'/px21_enderecos.h','w').writelines(o);print('px21_enderecos.h:',ok,'preenchidos,',sum('FALTA' in l for l in o),'faltando')
    open(os.path.dirname(os.path.abspath(sys.argv[2]))+'/ENXERTOS.txt','w').write('\n'.join(feitas)+'\n\n'+'\n'.join(k+': '+', '.join(v) for k,v in falta.items())+'\n')
