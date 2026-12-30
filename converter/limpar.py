#!/usr/bin/env python3
# PX21 V81t: PASSO ZERO DO CONVERSOR. Le o que o PS2Recomp gera (qualquer jogo) e deixa no formato que passar.py e ligar.py entendem:
#  1. nome unico por endereco (sub_XXXXXXXX_0x...), guardando o nome do disco, quando existe, em nomes.txt e no comentario;
#  2. chamada direta (jal) pelo ponto de chamada (px21_chamada.h), em vez da busca na tabela;
#  3. salto por tabela (jr) que cai dentro da propria funcao = salto local;
#  4. ponto de volta de chamada deixa de ser entrada da funcao (com as fibras ninguem retoma por ali).
# As regras sao as que a V80vl, V80vr e V80vt provaram no Protector. Nao conhece o jogo. uso: limpar.py ENTRADA_DIR SAIDA_DIR   (PARTE/DE = em paralelo)
import re,os,sys,glob,collections as C
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)));import esperas # V81u
INS=re.compile(r'// (0x[0-9a-f]+): (0x[0-9a-f]+)  ')
GIRA='29491u' # V81u: marca da volta de uma espera (0,1 ms de ciclos); ligar.py troca por px21girando::volta
ASS=re.compile(r'^void (\w+?)_0x([0-9a-f]+)\(uint8_t\* ?rdram, R5900Context\* ?ctx, PS2Runtime ?\*runtime\) \{\n',re.M)
JAL=re.compile(r'(?P<i>[ \t]*)ctx->pc = (?P<a>0x[0-9A-Fa-f]+)u;\n(?P=i)if \(!runtime->dispatchGuestBranch\(rdram, ctx, (?P=a)u, (?P<s>0x[0-9A-Fa-f]+)u, (?P<f>0x[0-9A-Fa-f]+)u, PS2Runtime::GuestBranchKind::DirectCall, "JAL"\)\) \{\n(?P=i)    return;\n(?P=i)\}\n')
JR=re.compile(r'(?P<i>[ \t]*)if \(!runtime->dispatchGuestBranch\(rdram, ctx, (?P<v>[A-Za-z_]\w*), (?P<s>0x[0-9A-Fa-f]+)u, 0x0u, PS2Runtime::GuestBranchKind::IndirectJump, "JR"\)\) \{\n(?P=i)    return;\n(?P=i)\}\n')
SW=re.compile(r'(    switch \(ctx->pc\) \{\n)((?:        case 0x[0-9a-fA-F]+u: goto label_[0-9a-f]+;\n)*)(        default: break;\n    \})')
CASO=re.compile(r'        case (0x[0-9a-fA-F]+)u: goto label_([0-9a-f]+);\n')
RET=[re.compile(r'px21chamada::chamar\(rdram, ctx, runtime, px21f, 0x[0-9A-Fa-f]+u, 0x[0-9A-Fa-f]+u, (0x[0-9A-Fa-f]+)u\)'),
     re.compile(r'dispatchGuestBranch\(rdram, ctx, [^,]+, [^,]+, (0x[0-9A-Fa-f]+)u, PS2Runtime::GuestBranchKind::(?:Direct|Indirect)Call'),
     re.compile(r'handleSyscall\(rdram, ctx, [^;]*\);\nlabel_([0-9a-f]+):')]
RECUR=re.compile(r'(?P<i>[ \t]*)#else\n(?P=i)ctx->pc = (?P<v>[A-Za-z_]\w*);\n(?P=i)return;\n(?P=i)#endif\n')
def limpar(t):
    m=ASS.search(t)
    if not m:return None
    nome,a=m[1],int(m[2],16);novo='sub_%08X_0x%x'%(a,a);k=C.Counter()
    t=t[:m.start()]+re.sub(r'\b%s_0x%s\b'%(re.escape(nome),m[2]),novo,t[m.start():],count=1)+'' ;t=t.replace('PS_LOG_ENTRY("%s_0x%s");'%(nome,m[2]),'PS_LOG_ENTRY("%s");'%novo)
    t=re.sub(r'^#ifdef PS2_FUNCTION_LOG_TRACKER\n(?:.*\n){1,3}?#endif\n','',t,flags=re.M) # diagnostico
    t,k['rastro']=re.subn(r'do \{ uint(\d+)_t _value = static_cast<uint\1_t>\((.*)\); ps2TraceGuestWrite\([^;]*\); FAST_WRITE\1\((0x[0-9A-Fa-f]+u), _value\); \} while \(0\);',r'FAST_WRITE\1(\3, (uint\1_t)(\2));',t) # diagnostico de gravacao
    t=re.sub(r'do \{ __m128i _value = \((.*)\); const uint64_t _lo[^;]*;[^;]*; ps2TraceGuestWrite\([^;]*\); FAST_WRITE128\((0x[0-9A-Fa-f]+u), _value\); \} while \(0\);',r'FAST_WRITE128(\2, \1);',t)
    # V81u: contas do PS2 que o PS2Recomp faz diferente do aparelho (achadas e provadas no Ben 10; la estao em todas as funcoes)
    t,k['arredonda']=re.subn(r'FPU_CVT_W_S\(ctx->f\[(\d+)\]\)(.*?&ctx->f\[(\d+)\])',r'PX21_EE_CVT_V5(ctx, 0u, \1, \3)\2',t) # numero grande demais vira o limite
    t=re.sub(r'(PX21_EE_(?:CVT|RSQRT)_V5\(ctx, )ctx->pc,',r'\g<1>0u,',t) # V81x: o tradutor novo ja escreve estas contas, com o lugar no diagnostico
    t,k['raiz']=re.subn(r'FPU_SQRT_S\((ctx->f\[\d+\])\)',r'px21CpuFpuV21::sqrtSource(\1, ctx->fcr31)',t) # negativo e infinito
    def rs(q):
        w=int(q[1],16);k['inverso da raiz']+=1;return q[0][:q.start(2)-q.start()]+'PX21_EE_RSQRT_V5(ctx, 0u, %d, %d, %d);'%(w>>11&31,w>>16&31,w>>6&31)
    t=re.sub(r'// 0x[0-9a-f]+: 0x([0-9a-f]+) +rsqrt\.s[^\n]*\n(?:[ \t]*ctx->pc = [^\n]*\n)?[ \t]*ctx->f\[\d+\] = (1\.0f / sqrtf\([^;]*\);)',rs,t) # o original divide fs pela raiz, nao 1
    t,k['vf0 fixo']=re.subn(r'ctx->vu0_vf\[0\] = [^;]*;','ctx->vu0_vf[0] = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f);',t) # registrador que nunca muda
    t,k['desvio 64 bits']=re.subn(r'(branch_taken_0x[0-9a-f]+ = \(GPR_S)32(\(ctx, \d+\) (?:>|<|>=|<=) 0\))',r'\g<1>64\2',t)
    if 'PX21_EE_' in t or 'px21CpuFpuV21' in t:t=t.replace('#include "ps2_runtime.h"\n','#include "ps2_runtime.h"\n#include "PX21_ee_fpu_v5.h"\n#include "PX21_cpu_sqrt_v21.h"\n',1)
    W={int(x,16):int(y,16) for x,y in INS.findall(t)} # V81u: esperas girando (esperas.py), pelas instrucoes que estao nos comentarios
    if W:
        b,e=min(W),max(W)
        for ini,dv,_ in esperas.achar(b,[W.get(x,0xFFFFFFFF) for x in range(b,e+4,4)]):
            i=t.find('// 0x%x: '%dv);j=t.find('runtime->eeCheckpointDue()',i);f=t.find('goto label_%x;'%ini,i)
            if 0<=i<j<f and f-i<2500:t=t[:j]+'runtime->eeCheckpointDue(%s)'%GIRA+t[j+len('runtime->eeCheckpointDue()'):];k['esperas']+=1
            else:k['espera sem lugar']+=1
    fora=set()
    def cauda(j):
        x=int(j[2],16);n='sub_%08X_0x%x'%(x,x);fora.add(n);return j[1]+n+'(rdram, ctx, runtime);'
    p0=ASS.search(t).end();t=t[:p0]+re.sub(r'(^[ \t]*)\w+?_0x([0-9a-f]+)\(rdram, ctx, runtime\);',cauda,t[p0:],flags=re.M);fora.discard(novo) # salto final para outra funcao, pelo nome
    if fora:p0=ASS.search(t).start();t=t[:p0]+''.join('void %s(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime);\n'%n for n in sorted(fora))+t[p0:]
    t,k['jal']=JAL.subn(lambda j:'%s{ static PS2Runtime::RecompiledFunction px21f = nullptr; if (!px21chamada::chamar(rdram, ctx, runtime, px21f, %su, %su, %su)) return; } // V80vl\n'%(j['i'],j['a'],j['s'],j['f']),t)
    s=SW.search(t);casos=CASO.findall(s[2]) if s else []
    if casos:
        volta={int(x,16) for r in RET for x in r.findall(t)}
        # V81w: funcao que chama a si mesma (o recompilador faz goto para a propria entrada): se o $ra e rotulo daqui, a volta tambem e salto local
        recur='GuestBranchKind::Return' in t and re.search(r'SET_GPR_U32\(ctx, 31, 0x[0-9A-Fa-f]+u\);\n(?:[^\n]*\n){0,8}?[ \t]*goto label_%x;'%a,t)
        if recur or 'GuestBranchKind::IndirectJump' in t:
            tab=sorted(int(x,16) for x,_ in casos)
            t,k['jr']=JR.subn(lambda j:'{0}if (px21CasoLocalV80vr({1})) {{ // destino dentro desta funcao: salto local\n{0}    if (runtime->eeCheckpointDue()) {{\n{0}        return;\n{0}    }}\n{0}    goto px21_salto_local_V80vr;\n{0}}}\n'.format(j['i'],j['v'])+j[0],t)
            if recur:t,k['recursao']=RECUR.subn(lambda j:"{0}#else\n{0}if (px21CasoLocalV80vr({1})) {{ // volta da recursao local\n{0}    ctx->pc = {1};\n{0}    goto px21_salto_local_V80vr;\n{0}}}\n{0}ctx->pc = {1};\n{0}return;\n{0}#endif\n".format(j['i'],j['v']),t)
            if k['jr'] or k.get('recursao'):
                t=t.replace(s[0],'px21_salto_local_V80vr: // entrada dos saltos locais (ctx->pc = destino)\n'+s[0],1);p=ASS.search(t).start()
                t=t[:p]+'static const uint32_t px21CasosV80vr[%d] = {%s};\nstatic inline bool px21CasoLocalV80vr(uint32_t a) { uint32_t lo = 0, hi = %du; while (lo < hi) { const uint32_t md = (lo + hi) >> 1; if (px21CasosV80vr[md] < a) lo = md + 1; else hi = md; } return lo < %du && px21CasosV80vr[lo] == a; }\n'%(len(tab),', '.join('0x%Xu'%x for x in tab),len(tab),len(tab))+t[p:]
        s=SW.search(t);fica=[c for c in CASO.finditer(s[2]) if int(c[1],16) not in volta];sai=[c[1] for c in CASO.finditer(s[2]) if int(c[1],16) in volta];k['volta']=len(sai)
        if sai:t=t[:s.start()]+s[1]+''.join(c[0] for c in fica)+''.join('        case %su:\n'%x for x in sai)+'            px21RetomadaPerdidaV80vp(ctx->pc, 0x%08Xu); // retorno de chamada nao e retomavel\n'%a+s[3]+t[s.end():]
    if 'px21chamada' in t:t=t.replace('#include "ps2_runtime.h"\n','#include "ps2_runtime.h"\n#include "runtime/reescrita/px21_chamada.h"\n',1)
    return a,nome,novo,t,k
if __name__=='__main__':
    E,S=sys.argv[1:3];os.makedirs(S,exist_ok=True);parte,de=int(os.environ.get('PARTE','0')),int(os.environ.get('DE','1'));k=C.Counter();N=[]
    for p in sorted(glob.glob(E+'/*_0x*.cpp'))[parte::de]:
        tx=open(p).read();e=re.match(r'entry_([0-9a-f]+)_0x([0-9a-f]+)\.cpp$',os.path.basename(p))
        if e and glob.glob(E+'/*_0x%s.cpp'%e[2])!=[p]: # V81w: pedaco solto com o endereco de OUTRA funcao: usa o do proprio comeco e nunca cobre uma funcao de verdade
            if glob.glob(E+'/*_0x%s.cpp'%e[1]):k['pedaco repetido (fora)']+=1;continue
            tx=re.sub(r'\bentry_%s_0x%s\b'%(e[1],e[2]),'func_%08X_0x%s'%(int(e[1],16),e[1]),tx);k['pedaco com o proprio nome']+=1
        r=limpar(tx)
        if not r:k['outra forma']+=1;continue
        a,nome,novo,t,q=r
        if 'ps2_stubs::' in t and 'switch (ctx->pc)' not in t and '// 0x' not in t:k['pecas trocadas (stubs)']+=1
        open('%s/%s.cpp'%(S,novo),'w').write(t);k.update(q);k['funcoes']+=1
        if nome!='sub_%08X'%a and nome.upper()!='FUNC_%08X'%a:N.append('%08x %s\n'%(a,nome))
    open('%s/nomes_%d.txt'%(S,parte),'w').writelines(N);print(dict(k),'com nome',len(N))
