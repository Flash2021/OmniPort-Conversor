#!/usr/bin/env python3
# PX21 V81p: conferencia da passada FORA DO JOGO. Junta N funcoes velhas e novas em um arquivo, troca o runtime por um de mentira (chamadas e
# memoria especial respondem por sorteio repetivel) e roda as duas com os mesmos registradores e memoria. Compara, em cada chamada e no fim: registradores,
# sequencia de gravacoes na memoria, e o pc nas saidas. uso: conferir.py VELHAS NOVAS SAIDA inicio quantas [rodadas]
import sys,os,re,glob,subprocess,shlex
V,N,S,a,q=sys.argv[1:6];a=int(a);q=int(q);rod=sys.argv[6] if len(sys.argv)>6 else '300'
B=os.environ['PASTA_BUILD'];os.makedirs(S,exist_ok=True)
import json
def bit(x):return 1<<(int(x[1:]) if x[0]=='g' else 32+int(x[2:]))
EN=json.load(open(N+'/entradas.json'));FO=json.load(open(N+'/fora.json'));DE=json.load(open(N+'/devolve.json'))
MASC='const teste::Masc teste::M[]={'+','.join('{0x%s,%dull,%dull}'%(a,sum(bit(x) for x in r if x[:2]!='pv') if a not in FO else 2**64-1,sum(bit(x) for x in DE.get(a,[]) if x[:2]!='pv')) for a,r in sorted(EN.items()))+'};const size_t teste::NM=%d;'%len(EN)
arqs=sorted(glob.glob(N+'/sub_*.cpp'))[a:a+q] if not os.environ.get('SO') else [p for p in glob.glob(N+'/sub_*.cpp') if os.path.basename(p)[4:12] in os.environ['SO'].split(',')]
def ganchos(s): # V81r: chamada para codigo nosso (px21xxx::fn(...)) -> resposta sorteada, igual nas duas versoes; os argumentos entram na conferencia
    o=[];i=0
    for m in re.finditer(r'(?<![\w:])(px21\w+)::(?:\w+::)*(\w+)\(',s):
        if m.start()<i or m[1]=='px21chamada':continue
        d=1;j=m.end()
        while d and j<len(s):d+=(s[j]=='(')-(s[j]==')');j+=1
        if s[j:j+1]=='.' or s[j:j+2]=='->':continue
        a=s[m.end():j-1]
        if ';' in a or '[' in re.sub(r'\w\[','',a):continue
        a=re.sub(r'\bPC_(U64|S64)V?\(g\d+\)',lambda k:'(+'+k[0]+')',ganchos(a)).replace('{','teste::L(').replace('}',')')
        o.append(s[i:m.start()]);o.append('teste::gancho("%s"%s'%(m[2],', '+a if a.strip() else '')+')');i=j
    return ''.join(o)+s[i:]
def limpa(p,ns):
    s=open(p).read();inc=re.findall(r'^\s*#include[^\n]*',s,re.M);s=re.sub(r'^\s*#include[^\n]*','',s,flags=re.M)
    s=re.sub(r'px21chamada::chamar<\w+>\(','px21chamada::chamar(',s)
    s=s.replace('static px21girando::Lembra px21p;','').replace('px21girando::volta(','teste::ponto(');s=re.sub(r'px21girando::porPonteiro\(rdram, ctx, runtime, px21p, (\w+), (\w+), (\w+)\)',r'runtime->dispatchGuestBranch(rdram, ctx, \1, \2, \3, 1, "JALR")',s) # V81u
    s=s.replace('PS2Runtime *runtime','teste::RT *runtime').replace('px21chamada::chamar(','teste::chamar(').replace('px21chamada::ponto(','teste::ponto(').replace('static PS2Runtime::RecompiledFunction px21f = nullptr;','')
    s=re.sub(r'PS2Runtime::GuestBranchKind::(\w+)',lambda k:'1' if k[1]=='IndirectCall' else '0',s)
    s=s.replace('PS2Runtime::GuestBranchKind::','(int)PS2Runtime::GuestBranchKind::').replace('rdram, ctx, runtime, px21f,','rdram, ctx, runtime,')
    if ns=='velha':s=re.sub(r'R5900Context\* ?ctx, teste','R5900Context* PX21_CTX_RESTRICT ctx, teste',s)
    s=re.sub(r'\bsub_([0-9A-F]{8})_\w+\(rdram, ctx, runtime\);',lambda k:'runtime->chama(ctx, 0x%su, 0u);'%k[1],s);s=re.sub(r'\bpx21ModelPaletteStore<(\d+)>\(ctx, runtime\);',r'teste::gancho("palet\1", ctx);',s)
    s=re.sub(r'^struct R5900Context;[^\n]*','',s,flags=re.M);s=re.sub(r'px21Vu0RecordsV3::(\w+)<(\d+)>\(([^;]*)\);',lambda k:'teste::vf<%s>("%s", %s);'%(k[2],k[1],k[3]),s)
    if os.environ.get('GANCHOS'):s=ganchos(re.sub(r'(?:const )?px21bloco::Zona \w+\([^;]*\);|\bz\w*\.fechar\(\);','',s))
    n=os.path.basename(p)[4:12];return inc,'namespace %s { namespace n%s {\n%s\n} }\n'%(ns,n,s)
def monta(arqs,cpp):
    inc=[];corpo=[];tab=[]
    for p in arqs:
        b=os.path.basename(p);f=b[:-4]
        for d,ns in((V,'velha'),(N,'nova')):
            i,c=limpa(d+'/'+b,ns);inc+=i;corpo.append(c)
        tab.append('{"%s",velha::n%s::%s,nova::n%s::%s,0x%s}'%(f,b[4:12],f,b[4:12],f,b[4:12]))
    inc=['#include "ps2_runtime.h"','#include "ps2_runtime_macros.h"']+inc;inc=list(dict.fromkeys(x.strip() for x in inc))
    open(cpp,'w').write('\n'.join(inc)+'\n#include "'+os.environ['PASTA_CONVERSOR']+'/teste3.h"\n'+'\n'.join(corpo)+'\n'+MASC+'\nstatic const teste::Par T[]={'+',\n'.join(tab)+'};\nint main(){return teste::tudo(T,sizeof(T)/sizeof(T[0]),%s);}\n'%rod)
L=subprocess.run(['ninja','-C',B,'-t','commands','ps2EntryRunner'],capture_output=True,text=True).stdout.splitlines()
c=shlex.split([l for l in L if 'sub_0019E298' in l and ' -c ' in l][0])
for o in('-o','-MF','-MT','-c','-include'):
    while o in c:
        i=c.index(o)
        if o=='-include' and 'sse2_compat' in c[i+1]:c[i]='-INC';continue
        del c[i:i+2]
c=[('-include' if x=='-INC' else x) for x in c if x not in(':','&&','-MD','-Winvalid-pch') and not x.startswith(('-flto','-fno-fat'))];c=['-O1' if x=='-O3' else x for x in c]
fora=[]
nome='%s/t_%05d'%(S,a)
for tent in range(14):
    if not arqs:break
    monta(arqs,nome+'.cpp');r=subprocess.run(['nice']+c+(['-DPILHA='+os.environ['PILHA']] if os.environ.get('PILHA') else [])+['-w','-fpermissive','-fmax-errors=0','-Wl,--unresolved-symbols=ignore-all','-no-pie','-I'+os.environ['PASTA_CONVERSOR']+'','-I'+V,'-I'+os.environ['PASTA_VELHAS']+'','-I'+os.environ['PASTA_FUNCOES']+'','-o',nome,nome+'.cpp'],capture_output=True,text=True,cwd=B)
    if r.returncode==0:break
    ruins=set(re.findall(r"In function ‘void \w+::n\w+::(sub_\w+)\(",r.stderr));open(nome+'.err','w').write(r.stderr[:20000])
    if not ruins:print('PAREI',a,r.stderr[-600:]);sys.exit(1)
    ruins|=set(x for x in re.findall(r'(sub_\w+?)_px21',r.stderr))&set(os.path.basename(p)[:-4] for p in arqs)
    fora+=sorted(ruins);arqs=[p for p in arqs if os.path.basename(p)[:-4] not in ruins]
r=subprocess.run(['nice',nome],capture_output=True,text=True,timeout=400) if arqs else None
print('%05d testadas=%d nao compilam no teste=%d | %s'%(a,len(arqs),len(fora),(r.stdout.strip()[-700:]+(' SINAL %d'%r.returncode if r.returncode<0 else '')) if r else ''))
open(nome+'.fora','w').write('\n'.join(fora))
