#!/usr/bin/env python3
# PX21 V81u: COMANDO UNICO do conversor. converter.py JOGO.iso (ou EXECUTAVEL_DO_PS2) PASTA  -> PASTA/final (codigo de PC) + PASTA/RELATORIO.md (o que fez e o que falta)
# Etapas: 1 analisar, 2 recompilar (PS2Recomp), 3 limpar.py, 4 passar.py, 5 ligar.py, 6 relatorio. Cada etapa pronta e pulada (REFAZER=1 refaz tudo).
import os,sys,subprocess as P,re,glob,time,json,collections as C
A=os.path.dirname(os.path.abspath(__file__));elf,D=os.path.abspath(sys.argv[1]),os.path.abspath(sys.argv[2]);os.makedirs(D,exist_ok=True)
B=os.environ.get('PASTA_BUILD') or A+'/../ferramentas';N=int(os.environ.get('PARTES','3'))
TRAD=A+'/ferramentas/ps2_recomp' if os.path.exists(A+'/ferramentas/ps2_recomp') else B+'/ps2xRecomp/ps2_recomp' # V81x: tradutor proprio, com a lista completa (compilar_tradutor.sh)
def roda(cmds,log):
    f=[open('%s/%s_%d.log'%(D,log,i),'w') for i in range(len(cmds))];q=[P.Popen(['nice']+c,stdout=x,stderr=P.STDOUT,env=dict(os.environ,PARTE=str(i),DE=str(len(cmds)))) for i,(c,x) in enumerate(zip(cmds,f))]
    r=[x.wait() for x in q]
    if any(r):sys.exit('parou em %s: veja %s/%s_*.log'%(log,D,log))
py=[sys.executable,'-I']
def etapa(n,nome,f):
    m='%s/.feito_%d'%(D,n);t=time.time()
    if os.path.exists(m) and not os.environ.get('REFAZER'):print('[%d] %s: ja feito'%(n,nome));return
    f();open(m,'w').write('ok');print('[%d] %s: %.0f s'%(n,nome,time.time()-t),flush=True)
def esvaziar(n): # V81w: a etapa refeita nao pode misturar com a saida velha
    for q in glob.glob(D+'/'+n+'/*.cpp'):os.remove(q)
def recompilar():
    os.makedirs(D+'/1_bruto',exist_ok=True);esvaziar('1_bruto');esvaziar('2_limpo');t=open(D+'/jogo.toml').read();t=re.sub(r'^output = .*',lambda m:'output = "%s/1_bruto/"'%D,t,flags=re.M);t=re.sub(r'^single_file_output = .*','single_file_output = false',t,flags=re.M)
    open(D+'/jogo.toml','w').write(t);roda([[TRAD,D+'/jogo.toml']],'recompilar')
iso=elf if not open(elf,'rb').read(4)==b'\x7fELF' else None # V81u: ISO: tira o executavel e os nomes esquecidos no disco (disco.py); a ISO so e lida
if iso:etapa(10,'ler o disco',lambda:roda([py+[A+'/disco.py',iso,D]],'disco'));elf=D+'/jogo.elf'
def nomear():roda([py+[A+'/nomes.py',elf,D+'/jogo_nomes.elf']+sorted(glob.glob(D+'/simbolos_*.elf'))],'nomes') # V81u: nomes (disco + base) e funcoes so chamadas por ponteiro
etapa(11,'nomes e ponteiros',nomear)
etapa(0,'reconhecer',lambda:roda([py+[A+'/reconhecer.py','ver',elf,D]],'reconhecer') if os.path.exists(A+'/conhecidas.json') else None)
etapa(1,'analisar',lambda:roda([[B+'/ps2xAnalyzer/ps2_analyzer',D+'/jogo_nomes.elf',D+'/jogo.toml']],'analisar'))
if os.path.exists(A+'/pecas.json'):etapa(13,'pecas do sistema',lambda:roda([py+[A+'/pecas.py','toml',D+'/jogo.toml']],'pecas')) # V81w
etapa(2,'recompilar',recompilar)
etapa(3,'limpar',lambda:roda([py+[A+'/limpar.py',D+'/1_bruto',D+'/2_limpo']]*N,'limpar'))
if os.path.exists(A+'/pecas.json'):etapa(14,'respostas do PC',lambda:roda([py+[A+'/pecas.py','corpos',D+'/2_limpo']+(['motor'] if os.path.exists(D+'/RECONHECIMENTO.md') and 'O MESMO MOTOR' in open(D+'/RECONHECIMENTO.md').read() else [])],'respostas')) # V81w
def enxerto(): # V81u: motor igual ao de um jogo pronto: as nossas pecas de PC entram sozinhas nas funcoes iguais (enxertar.py)
    v=open(D+'/RECONHECIMENTO.md').read() if os.path.exists(D+'/RECONHECIMENTO.md') else ''
    en=next((x for x in (A+'/../mesmo_motor/',A+'/../conversor_generico/mesmo_motor/') if os.path.isdir(x)),None)
    if 'O MESMO MOTOR' in v and en and os.path.exists(A+'/enxertos.json') and os.environ.get('ENXERTAR')!='0':roda([py+[A+'/enxertar.py','aplicar',D+'/2_limpo',elf,en+'modelo/px21_enderecos.h']],'enxertar')
    else:open(D+'/enxertar_0.log','w').write('motor diferente ou desligado: nada a enxertar\n')
etapa(12,'enxertar',enxerto)
def converter_():esvaziar('3_passada');roda([py+[A+'/passar.py',D+'/2_limpo',D+'/3_passada']]*N,'passar') # 29/12: funcao recusada agora nao pode ficar com o resultado velho
etapa(4,'converter',converter_)
etapa(5,'ligar',lambda:roda([py+[A+'/ligar.py',D+'/3_passada',D+'/final']],'ligar'))
def tabelas(): # declaracoes de todas as funcoes e tabela endereco -> funcao (comeco de cada uma + pontos do meio chamados direto por outra)
    # V81w: as que o passar.py recusou vao para final/ como estao (registradores no contexto, a interface de quem chama e a mesma)
    import shutil;rec_=[os.path.basename(p) for p in sorted(glob.glob(D+'/2_limpo/sub_*.cpp')) if not os.path.exists(D+'/3_passada/'+os.path.basename(p))]
    for f in rec_:
        if not os.path.exists(D+'/final/'+f) or open(D+'/final/'+f).read()!=open(D+'/2_limpo/'+f).read():shutil.copyfile(D+'/2_limpo/'+f,D+'/final/'+f)
    for p in glob.glob(D+'/final/sub_*.cpp'): # 29/12: sobra de conversao anterior
        if not os.path.exists(D+'/2_limpo/'+os.path.basename(p)):os.remove(p)
    F={int(re.search(r'sub_([0-9A-F]{8})_',p)[1],16):os.path.basename(p)[:-4] for p in glob.glob(D+'/final/sub_*.cpp')};A_=sorted(F)
    h='#pragma once\n#include <cstdint>\nstruct R5900Context;\nclass PS2Runtime;\n'+''.join('void %s(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime);\n'%F[a] for a in A_)
    import bisect
    alvos=set()
    for p in glob.glob(D+'/2_limpo/sub_*.cpp'):alvos|={int(x,16) for x in re.findall(r'px21f, (0x[0-9A-Fa-f]+)u,',open(p).read())}
    meio=[];sem=[]
    for x in sorted(alvos-set(A_)):
        i=bisect.bisect(A_,x)-1;f=F[A_[i]] if i>=0 else None
        (meio if f and 'case 0x%xu:'%x in open(D+'/2_limpo/'+f+'.cpp').read().lower() else sem).append((x,f))
    # V81w: e todo ponto do meio que a propria funcao aceita como entrada (case 0x...: goto label_): pulos entre funcoes, retomadas e ponteiros
    ja=set(A_)|{x for x,_ in meio}
    for a_ in A_:
        for x in re.findall(r'case 0x([0-9a-fA-F]+)u:\s*goto label_',open(D+'/final/'+F[a_]+'.cpp').read()):
            x=int(x,16)
            if x not in ja and A_[0]<=x<=A_[-1]:ja.add(x);meio.append((x,F[a_]))
    base=A_[0]&~3;n=(A_[-1]-base>>2)+1
    c='#include "ps2_runtime.h"\n#include "ps2_recompiled_functions.h"\n// gerado por converter.py: base 0x%x\nstruct Px21Func { uint32_t endereco; PS2Runtime::RecompiledFunction f; };\nextern const Px21Func g_px21Funcoes[] = {\n'%base+''.join('    {0x%Xu, %s},\n'%(a,F[a]) for a in A_)+''.join('    {0x%Xu, %s}, // ponto do meio\n'%x for x in meio)+'};\nextern const uint32_t g_px21NFuncoes = %du;\n'%(len(A_)+len(meio))
    # V81w: a tabela por endereco que o PS2Runtime consulta (ps2_runtime.h)
    c+='''extern const uint32_t g_ps2RecompiledFunctionTableBase = 0x%xu;
extern const uint32_t g_ps2RecompiledFunctionTableEnd = 0x%xu;
extern const uint32_t g_ps2RecompiledFunctionTableSlotCount = %du;
PS2Runtime::RecompiledFunction g_ps2RecompiledFunctionTable[%du] = {};
namespace { struct Px21Tabela { Px21Tabela() { for (const Px21Func &x : g_px21Funcoes) g_ps2RecompiledFunctionTable[(x.endereco - 0x%xu) >> 2] = x.f; } }; const Px21Tabela g_px21Tabela; }
'''%(base,A_[-1]+4,n,n,base)
    open(D+'/final/ps2_recompiled_functions.h','w').write(h);open(D+'/final/ps2_recompiled_stubs.h','w').write('#pragma once\n#include "ps2_stubs.h"\n#include "ps2_syscalls.h"\n');open(D+'/final/funcoes_do_jogo.cpp','w').write(c);open(D+'/tabelas_0.log','w').write('funcoes %d (recusadas, como estavam: %d) | pontos do meio %d | chamadas para endereco sem funcao %d %s\n'%(len(A_),len(rec_),len(meio),len(sem),['%x'%x for x,_ in sem[:20]]))
etapa(6,'tabelas',tabelas)
if os.path.exists(D+'/px21_enderecos.h'):import shutil;os.makedirs(D+'/final/enderecos/runtime/reescrita',exist_ok=True);shutil.copyfile(D+'/px21_enderecos.h',D+'/final/enderecos/runtime/reescrita/px21_enderecos.h')
def identidade(): # V81w: nome, executavel do disco, pasta de configuracao e marca dos saves (px21_jogo.h). Pode ser corrigido a mao: se ja existe, fica como esta
    q=D+'/final/enderecos/runtime/reescrita/px21_jogo.h'
    if os.path.exists(q):return
    j=json.load(open(D+'/disco.json')) if os.path.exists(D+'/disco.json') else {};e=os.environ.get('EXECUTAVEL') or j.get('executavel') or 'SLUS_000.00';cod=re.sub(r'[^A-Z0-9]','',e.upper());cod=cod[:4]+'-'+cod[4:]
    nome=os.environ.get('NOME') or (os.path.splitext(os.path.basename(iso))[0] if iso else cod);nome=re.sub(r'\s*\([^)]*\)','',nome).strip();m=re.match(r'(.+), The( - .*)?$',nome);nome='The '+m[1]+(m[2] or '') if m else nome;nome=re.sub(r'["\\]','',nome)
    import unicodedata;pas=re.sub(r'[^a-z0-9]+','-',unicodedata.normalize('NFKD',nome).encode('ascii','ignore').decode().lower()).strip('-') or cod.lower()
    marca=os.environ.get('MARCA_SAVE') or cod.replace('-','')[-8:];reg='A' if cod[2:3]=='U' else 'E' if cod[2:3]=='E' else 'I'
    os.makedirs(os.path.dirname(q),exist_ok=True);open(q,'w').write('#pragma once\n// Identidade do jogo, preenchida pelo converter.py a partir do disco. Pode corrigir a mao: ele nao escreve por cima.\nnamespace px21jogo {\ninline constexpr const char *kNome = "%s"; // janela e mensagens\ninline constexpr const char *kPrograma = "%s"; // executavel dentro do disco (minusculas)\ninline constexpr const char *kPastaAntiga = "%s"; // pasta de configuracao no sistema\ninline constexpr char kMarcaSave[9] = "%s"; // ate 8 letras no comeco de cada save\ninline constexpr const char *kSavePs2 = "B%s%s"; // pasta do save no cartao do PS2\ninline bool (*enterValeStart)() = [] { return false; }; // em que telas o Enter tambem aperta START\n}\n'%(nome,e.lower(),os.environ.get('PASTA_CONFIG') or pas,marca[:8],reg,cod))
identidade()
def ler(g):return ''.join(open(p,errors='replace').read() for p in sorted(glob.glob(D+'/'+g)))
R=ler('recompilar_*.log');conv=sum(map(int,re.findall(r'convertidas (\d+)',ler('passar_*.log'))));rec=C.Counter()
for n,k in re.findall(r'^ +(\d+) (.*) \(ex\.',ler('passar_*.log'),re.M):rec[k]+=int(n)
pc=C.Counter();inc=os.environ.get('PASTA_STUBS') or next((x for x in (A+'/../sistema/include',A+'/../conversor_generico/sistema/include') if os.path.isdir(x)),os.path.join(B,'../ps2xRuntime/include'));tem=set()
for p in glob.glob(inc+'/../src/**/*.h',recursive=True):tem|=set(re.findall(r'\bvoid (\w+)\s*\(uint8_t',open(p,errors='replace').read()))
for p in glob.glob(inc+'/**/*.h',recursive=True)+glob.glob(inc+'/**/*.inl',recursive=True):tem|=set(re.findall(r'\b(\w+)\b',open(p,errors='replace').read())) if re.search('stub|syscall|call_list|runtime_calls',os.path.basename(p).lower()) else set()
for p in glob.glob(D+'/2_limpo/sub_*.cpp'):pc.update(re.findall(r'ps2_(?:stubs|syscalls)::(\w+)\(',open(p).read()))
falta={k:n for k,n in pc.items() if k not in tem};fora=json.load(open(D+'/final/fora.json')) if os.path.exists(D+'/final/fora.json') else {}
ru=C.Counter(re.findall(r'unhandled-instruction function=(\w+)',R));ch=set()
for p in glob.glob(D+'/2_limpo/sub_*.cpp'):
    if ru:ch|={int(x,16) for g in re.findall(r'px21f, 0x([0-9A-Fa-f]+)u|\bsub_([0-9A-F]{8})_0x\w+\(rdram, ctx, runtime\);',open(p,errors='replace').read()) for x in g if x}
dado={f:n for f,n in ru.items() if re.match(r'sub_[0-9A-Fa-f]{8}',f) and int(f[4:12],16) not in ch} # V81u: ninguem chama = sao dados no meio do codigo, nao falta nada
des='%d (mais %d em %d trechos de dados que ninguem chama: %s)'%(sum(ru.values())-sum(dado.values()),sum(dado.values()),len(dado),', '.join(sorted(dado)) or '-');nome=sum(len(l.split())==2 for l in ler('jogo_nomes.elf.nomes.txt').split('\n'))
open(D+'/RELATORIO.md','w').write('# Conversao de %s\n\n| Item | Total |\n|---|---|\n| Funcoes do jogo | %d |\n| Convertidas para codigo de PC | %d |\n| Recusadas (ficam no formato do PS2) | %d |\n| Fora da regra de chamada (interface completa na entrada e na saida) | %d |\n| Instrucoes desconhecidas | %s |\n| Funcoes com nome (disco ou base) | %d |\n| Pecas do sistema que o jogo usa | %d |\n| Pecas do sistema que FALTAM | %d |\n\n## Recusadas, por motivo\n%s\n\n## Pecas do sistema que faltam\n%s\n\n## Ligacao\n```\n%s```\n\n## Nomes, ponteiros e esperas\n```\n%s```\n'%(os.path.basename(elf),len(glob.glob(D+'/2_limpo/sub_*.cpp')),conv,sum(rec.values()),len(fora),des,nome,len(pc),len(falta),'\n'.join('- %s: %d'%x for x in rec.most_common()) or '- nenhuma','\n'.join('- `%s`'%k for k in sorted(falta)) or '- nenhuma',ler('ligar_*.log')[:1800]+ler('tabelas_*.log'),ler('disco_*.log')+ler('nomes_*.log')+'\n## Pecas de PC do mesmo motor\n'+ler('enxertar_*.log')+'\nesperas que dormem: %d\n'%sum(map(int,re.findall(r"'esperas': (\d+)",ler('limpar_*.log'))))))
print(open(D+'/RELATORIO.md').read()[:900])
