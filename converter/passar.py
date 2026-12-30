#!/usr/bin/env python3
# PX21 V81p: PASSADA DO CONVERSOR. Le uma funcao gerada (C++ que imita o R5900 instrucao por instrucao) e escreve a mesma funcao como codigo de PC:
#  1. registradores do PS2 (r, f, vf) viram variaveis locais; so voltam ao contexto antes de quem o le (chamadas, retorno) e sao relidos depois;
#  2. ctx->pc so e escrito onde alguem le (analise de vida, com os desvios); in_delay_slot/branch_pc somem (so serviam ao tratador de excecao);
#  3. blocos de diagnostico PS2X_STRICT_RETURN_DIAGNOSTICS somem. A logica, a ordem das leituras e gravacoes e as contas nao mudam.
# Funcao com forma desconhecida NAO e tocada. Generico: nao conhece o jogo. uso: passar.py ENTRADA_DIR SAIDA_DIR [nomes]
import re,sys,os,glob,collections as C
class Fora(Exception):pass
def strict(L):
    o=[];pula=None
    for l in L:
        t=l.strip()
        if pula is None and (t.startswith('#if') and 'PS2X_STRICT_RETURN_DIAGNOSTICS' in t or t=='#ifdef _DEBUG'):pula='sim';continue
        if pula=='sim':
            if t.startswith('#else'):pula='nao'
            elif t.startswith('#endif'):pula=None
            continue
        if pula=='nao' and t.startswith('#endif'):pula=None;continue
        o.append(l)
    return o
LAMB=re.compile(r'\[[&=\w, ]*\]\s*(?:\([^(){}]*\))?\s*(?:->\s*\w+\s*)?\{[^{}]*\}(?:\(\))?')
def semlamb(t): # apaga funcoes de uma linha ([]{...}): o return de dentro nao e o da funcao
    while 1:
        n=LAMB.sub('LAMB',t)
        if n==t:return t
        t=n
def prepara(l): # V81r: formas que so mudam a escrita, nao o sentido
    l=re.sub(r'runtime->Load(\d+)\(rdram, ctx,',r'runtime->Load\1(rdram, PC_CTX,',l) # leitura de registrador do chip: o ctx so serve ao diagnostico
    l=re.sub(r'runtime->SignalException\(ctx, EXCEPTION_INTEGER_OVERFLOW\)','runtime->SignalException(PC_CTX, EXCEPTION_INTEGER_OVERFLOW)',l)
    l=re.sub(r'\bgetRegU32\(ctx, (\d+)\)',r'GPR_U32(ctx, \1)',l)
    l=re.sub(r'ctx->f\[(\d+)\] ([-+*])= ([^;]+);',r'ctx->f[\1] = ctx->f[\1] \2 (\3);',l)
    l=re.sub(r'\w+::restaurar\(rdram, ctx, \{((?:\{\d+, 0x[0-9A-Fa-f]+u\}(?:, )?)+)\}\);',lambda m:' '.join('SET_GPR_U64(ctx, %s, READ64(ADD32(GPR_U32(ctx, 29), %d)));'%(r,int(o,16)) for r,o in re.findall(r'\{(\d+), (0x[0-9A-Fa-f]+)u\}',m[1])),l)
    return l
def separa(t): # 'if (COND) CORPO' numa linha -> (COND, CORPO)
    if not t.startswith('if ('):return None
    d=0
    for i in range(3,len(t)):
        d+=(t[i]=='(')-(t[i]==')')
        if d==0:return t[4:i],t[i+1:].strip()
def codigo(l):return re.sub(r'"(?:\\.|[^"\\])*"','""',re.sub(r'//.*','',l))
def ilhas(txt):
    # V81s: bloco nosso com coisa que a passada nao traduz (static, funcao anonima com o contexto do PS2) vira uma funcao a parte; o resto da funcao do jogo
    # e convertido normalmente. Vale o maior bloco sem rotulo nem chamada direta do jogo dentro e com um so tipo de saida (nenhuma, return, ou goto de um rotulo).
    m=re.search(r'^void (\w+)\(uint8_t\* ?rdram, R5900Context\* ?(?:PX21_CTX_RESTRICT )?ctx, PS2Runtime ?\*runtime\) \{\n',txt,re.M)
    if not m:return txt
    L=txt[m.end():].split('\n');fora=[];o=[];i=0;N=[re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])\'','""',codigo(l)) for l in L]
    while i<len(L):
        if re.match(r'\s*(\{|if \(|for \()',N[i]) and N[i].count('{')>N[i].count('}'):
            d=0;j=i
            while j<len(L):
                d+=N[j].count('{')-N[j].count('}')
                if d<=0:break
                j+=1
            t='\n'.join(N[i:j+1])
            sai=set(re.findall(r'\bgoto (\w+);',t))|({'return'} if re.search(r'\breturn;',t) else set())
            if d==0 and j>i and len(sai)<2 and not re.match(r'\s*else\b',N[j+1] if j+1<len(L) else '') and re.search(r'\bstatic\b(?! PS2Runtime)|R5900Context|\bauto \w+ = \[|(?m:^[^{}\n]*;[ \t]*\}[ \t]*$)',t) and not re.search(r'^\s*label_|px21chamada::chamar|dispatchGuestBranch|^\s*#',t,re.M):
                n='px21ilha_%d'%len(fora);b=L[i:j+1];x=next(iter(sai),'')
                if x:b=[re.sub(r'\breturn;' if x=='return' else r'\bgoto %s;'%x,'return true;',l) for l in b]
                fora.append('static %s %s(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime) { // V81s: trecho nosso separado pelo conversor\n    (void)rdram; (void)ctx; (void)runtime;\n%s\n%s}\n'%('bool' if x else 'void',n,'\n'.join(b),'    return false;\n' if x else ''))
                o.append(re.match(r'\s*',L[i])[0]+('if (%s(rdram, ctx, runtime)) %s;'%(n,'return' if x=='return' else 'goto '+x) if x else '%s(rdram, ctx, runtime);'%n));i=j+1;continue
        o.append(L[i]);i+=1
    if not fora:return txt
    return txt[:m.start()]+''.join(fora)+txt[m.start():m.end()]+'\n'.join(o)
def converter(txt):
    try:return converter1(txt)
    except Fora:
        t=ilhas(txt)
        if t==txt:raise
        return converter1(t)
def converter1(txt):
    txt=re.sub(r'^([ \t]*)if \(([^\n;{}]*)\) ([^{};\n]*;)[^\n]*\n\s*else \{',r'\1if (\2) {\n\1    \3\n\1} else {',txt,flags=re.M) # V81r: 'if' de uma linha seguido de else
    m=re.search(r'^void (\w+)\(uint8_t\* ?rdram, R5900Context\* ?(?:PX21_CTX_RESTRICT )?ctx, PS2Runtime ?\*runtime\) \{\n',txt,re.M)
    if not m:raise Fora('assinatura')
    fim=txt.rfind('\n}');cab=txt[:m.start()];ass=m.group(0).replace('R5900Context* ctx','R5900Context* PX21_CTX_RESTRICT ctx');L=strict(re.sub(r'(if \(!(?:runtime->dispatchGuestBranch|px21chamada::chamar)\([^\n]*\)\)) \{\n\s*return;\n\s*\}',r'\1 { return; }',txt[m.end():fim]).split('\n'));L=[prepara(l) for l in L];rab=txt[fim:]
    if re.search(r'\S',rab[2:]):raise Fora('codigo depois')
    corpo='\n'.join(codigo(l) for l in L)
    corpo=re.sub(r'&ctx->(?:f|vu0_vf)\[\d+\]','',corpo)
    for r in('handleTrap','SignalException(ctx','->cpu()','&ctx','*ctx','R5900Context','#if','#define','/*'):
        if r in(corpo if r!='/*' else re.sub(r'/\*.*?\*/','','\n'.join(L))):raise Fora(r)
    vec=set(int(x) for x in re.findall(r'\b(?:SET_)?GPR_VEC\(ctx, (\d+)\b',corpo));lidos=set();escr=set();fl=set();fe=set();vl=set();ve=set()
    if re.search(r'GPR_\w+\(ctx, (?!\d+\b)',corpo) or re.search(r'ctx->(?:r|f|vu0_vf)\[(?!\d+\])',corpo) or 'ctx->r[' in corpo:raise Fora('indice')
    o=[];usa=[0]
    def tr(l):
        def s(k):
            t,n=k[1],int(k[2]);escr.add(n) if n else None # V81q: ZE32 = lbu/lhu/lwu (antes caia como chamada desconhecida: devolvia e relia tudo)
            return 'PC_SET_%s%s(g%d,'%(t,'V' if n in vec and t!='VEC' else '',n) if n else 'PC_NADA('
        def g(k):
            t,n=k[1],int(k[2])
            if n:lidos.add(n);return 'PC_%s%s(g%d)'%(t,'V' if n in vec and t!='VEC' else '',n)
            return {'VEC':'_mm_setzero_si128()','U32':'0u','S32':'0','U64':'uint64_t(0)','S64':'int64_t(0)'}[t]
        l=re.sub(r'\b((?:SET_)?GPR_\w+)\(ctx,(\d)',r'\1(ctx, \2',l) # V81q: as divisoes escrevem sem espaco
        l=re.sub(r'\bSET_GPR_(U32|S32|U64|S64|VEC|ZE32)\(ctx, (\d+),',s,l);l=re.sub(r'\bGPR_(U32|S32|U64|S64|VEC)\(ctx, (\d+)\)',g,l)
        def le1(*n):
            fl.update(int(x) for x in n);return ''
        l=re.sub(r'\bPX21_EE_CVT_V5\(ctx, \w+, (\d+), \d+\)',lambda k:le1(k[1])+'PX21_EE_CVT_W_S(pf%s)'%k[1],l)
        l=re.sub(r'\bPX21_EE_RSQRT_V5\(ctx, \w+, (\d+), (\d+), \d+\)',lambda k:le1(k[1],k[2])+'PX21FpuV5::rsqrt(pf%s, pf%s, ctx->fcr31)'%(k[1],k[2]),l)
        for a,nome,le,es in(('f','f',fl,fe),('vu0_vf','v',vl,ve)):
            for n in re.findall(r'ctx->%s\[(\d+)\]\s*=(?!=)'%a,l)+re.findall(r'memcpy\(&ctx->%s\[(\d+)\]'%a,l):es.add(int(n))
            for n in re.findall(r'ctx->%s\[(\d+)\]'%a,l):le.add(int(n))
            l=re.sub(r'ctx->%s\[(\d+)\]'%a,lambda k:'%s%s'%('pf' if nome=='f' else 'pv',k[1]),l)
        return l
    for l in L:
        c=codigo(l)
        if re.match(r'\s*ctx->(in_delay_slot|branch_pc)\s*=[^;]*;\s*$',c):continue
        if 'in_delay_slot' in c or 'branch_pc' in c:raise Fora('atraso')
        i=l.find('//');com='' if i<0 else l[i:];n=tr(l if i<0 else l[:i]);cn=codigo(n)
        nu=re.sub(r'ctx->',' ',cn);z=separa(cn.strip()) if re.search(r'\bctx\b',nu) else None
        if z and re.search(r'\bctx\b',re.sub(r'ctx->',' ',z[0])) and not re.search(r'\bctx\b',re.sub(r'ctx->',' ',z[1])) and not re.search(r'PC_SET|\bp[fv]\d+\s*=(?!=)',z[0]) and not re.match(r'if \(!(px21chamada|runtime->dispatch)',cn.strip()) and re.search(r'PC_SET|\bp[fv]\d+\s*=(?!=)|goto|return',z[1]) and z[1]!='return;':
            usa[0]=1;o+=['    PC_SAI();','    px21c = %s;'%z[0],'    PC_ENTRA();'];n='    if (px21c) '+z[1]+' ';cn=codigo(n);nu=re.sub(r'ctx->',' ',cn) # V81r: pergunta com o contexto, corpo com as variaveis
        if re.search(r'\bctx\b',nu):
            if re.search(r'PC_SET|\bp[fv]\d+\s*=(?!=)',cn):raise Fora('mistura '+cn.strip()[:60])
            t=cn.strip()
            if not(t.endswith(';') or t.endswith('}')) or t.count('(')!=t.count(')') or t.count('{')!=t.count('}'):raise Fora('forma '+t[:60])
            if re.match(r'(if|for|while)\b',t) and not re.match(r'if \([^;{}]*\) (return;|\{[^{}]*\}|[^;{}]*;)$',t):raise Fora('forma '+t[:60])
            o+=['    PC_SAI();',n+com]
            if not re.search(r'\breturn;\s*$',cn) or re.match(r'\{?\s*(static|if)\b',t):o.append('    PC_ENTRA();')
        elif re.search(r'\breturn\s*;',semlamb(cn)):
            t=cn.strip()
            if t=='return;':o+=['    PC_SAI(); return;'+(' '+com if com else '')]
            elif re.match(r'if \(.*\) return;$',t) and t.count('(')==t.count(')'):o.append(re.sub(r'return;','{ PC_SAI(); return; }',n)+com)
            elif semlamb(cn)==cn:o.append(re.sub(r'\breturn\s*;','PC_SAI(); return;',n)+com) # V81r: saida dentro de um bloco
            else:raise Fora('retorno '+t[:60])
        else:o.append(n+com)
    # vida do pc: de tras para a frente, ate estabilizar os rotulos
    need=C.defaultdict(bool);fica=None
    for _ in range(6):
        antes=dict(need);n=True;pil=[];fica=[True]*len(o)
        for i in range(len(o)-1,-1,-1):
            c=codigo(o[i]);t=c.strip()
            if not t:continue
            k=re.match(r'(label_\w+):$',t)
            if k:need[k[1]]=need[k[1]] or n;n=need[k[1]];continue
            if re.match(r'\}\s*else\b',t):pil[-1][1]=True;pil[-1][2]=n;n=pil[-1][0];continue
            if t in('}','};','} while (0);'):pil.append([n,False,False]);continue
            if t.endswith('{') and t.count('{')-t.count('}')==1:
                if not pil:raise Fora('chaves')
                d,se,ne=pil.pop();n=n if t=='{' else True if re.match(r'(for|while|do|switch)\b',t) else (n or (ne if se else d)) or 'ctx' in t;continue
            k=re.match(r'goto (label_\w+);$',t)
            if k:n=need[k[1]];continue
            if re.match(r'ctx->pc = [^;]*;$',t):
                fica[i]=n;n='ctx->pc' in t[9:] ;continue
            if 'goto' in t:n=True;continue
            if re.search(r'px21chamada::chamar\(',t):n=False;continue # o alvo escreve o pc
            if re.search(r'ctx->pc|\breturn\b|\bctx\b(?!->)|eeCheckpointDue',t):n=True
        if dict(need)==antes:break
    else:raise Fora('pc nao estabiliza')
    corpo='\n'.join(l for l,f in zip(o,fica) if f)
    R=sorted(lidos|escr);F=sorted(fl|fe);V=sorted(vl|ve);dec=[]
    for x in R:dec.append(('__m128i g%d' if x in vec else 'uint64_t g%d')%x)
    dec+=['float pf%d'%x for x in F]+['__m128 pv%d'%x for x in V]
    ent=' '.join(['PC_LV(g%d,%d);'%(x,x) if x in vec else 'PC_L(g%d,%d);'%(x,x) for x in R]+['pf%d=ctx->f[%d];'%(x,x) for x in F]+['pv%d=ctx->vu0_vf[%d];'%(x,x) for x in V])
    sai=' '.join(['PC_GV(g%d,%d);'%(x,x) if x in vec else 'PC_G(g%d,%d);'%(x,x) for x in sorted(escr)]+['ctx->f[%d]=pf%d;'%(x,x) for x in sorted(fe)]+['ctx->vu0_vf[%d]=pv%d;'%(x,x) for x in sorted(ve)])
    topo='#include "px21_codigo_pc.h" // PX21 V81p: passada do conversor\n';k=cab.rfind('#include');e=cab.find('\n',k)+1;j=cab.rfind('#ifdef',0,k);
    if j>=0 and '#endif' not in cab[j:k]:e=cab.find('#endif',k);e=cab.find('\n',e)+1
    cab=cab[:e]+topo+cab[e:]
    return cab+'#define PC_ENTRA() do { %s } while (0)\n#define PC_SAI() do { %s } while (0)\n'%(ent,sai)+ass+'    '+' '.join(d+';' for d in dec)+(' bool px21c = false;' if usa[0] else '')+'\n    PC_ENTRA();\n'+corpo+'\n    PC_SAI();\n}\n#undef PC_ENTRA\n#undef PC_SAI\n'
if __name__=='__main__':
    E,S=sys.argv[1:3];nomes=sys.argv[3:];os.makedirs(S,exist_ok=True);mot=C.Counter();ok=0;ex={}
    parte,de=(int(os.environ.get('PARTE','0')),int(os.environ.get('DE','1')))
    for p in sorted(glob.glob(E+'/sub_*.cpp'))[parte::de]:
        b=os.path.basename(p)
        if nomes and b[4:12] not in nomes:continue
        try:
            r=converter(open(p).read());open(S+'/'+b,'w').write(r);ok+=1
        except Fora as x:mot[str(x)[:44]]+=1;ex.setdefault(str(x)[:44],b[4:12])
    print('convertidas',ok,'fora',sum(mot.values()))
    for k,v in mot.most_common(40):print('  %5d %s (ex.: %s)'%(v,k,ex[k]))
