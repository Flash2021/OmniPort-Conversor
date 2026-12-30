#!/usr/bin/env python3
# PX21 V81w: PECAS DO SISTEMA. O que fazer com cada funcao da Sony ou da linguagem C que o analisador reconhece pelo nome (pecas.json, aprendido do Ben 10 pronto):
#   "codigo"  = nao trocar: roda o codigo do proprio jogo (memoria, texto, contas, filas): nao tem como divergir
#   "corpo"   = resposta fixa ou outra peca do PC
#   ausente   = fica a peca que o PS2Recomp escolheu; se for da linguagem C (LIBC), "codigo"
# pecas.py aprender PASTA_PRONTO PASTA_CONVERTIDO(2_limpo) | pecas.py toml jogo.toml | pecas.py corpos PASTA(2_limpo) [motor]
import sys,os,re,json,glob
A=os.path.dirname(os.path.abspath(__file__));J=A+'/pecas.json'
LIBC=set('memcpy memmove memset memcmp memchr memalign bcopy bzero strcat strncat strcmp strncmp strcpy strncpy strlen strchr strrchr strstr strspn strcspn strpbrk strtok strtok_r strtol strtoul strtod atoi atol atof malloc free calloc realloc malloc_r free_r calloc_r realloc_r malloc_extend_top malloc_trim_r __malloc_lock __malloc_unlock _malloc_r _free_r _calloc_r _realloc_r rand srand qsort bsearch abs labs fabs fabsf vfprintf vsprintf vsnprintf sprintf snprintf fprintf fflush fread fwrite fopen fclose fseek ftell fgets fputs puts sscanf vsscanf toupper tolower'.split())
CH=r'\b(ps2_(?:stubs|syscalls)::(\w+))\s*\(rdram, ctx, runtime\);'
sem=lambda t:re.sub(r'//[^\n]*','',t)
def corpo(t): # o que a funcao faz, sem a entrada e a saida postas pelo ligar.py; None = codigo do jogo
    t=sem(t)
    if len(t)>1000:return None
    m=re.search(CH,t)
    if m:return m[1]+'(rdram, ctx, runtime);'
    m=re.search(r'(setReturn\w+\(ctx, [^;()]*\));',t);return m[1]+';' if m else '' if re.search(r'\{\s*uint64_t g31 = 0;\s*PC_L\(g31,31\);\s*ctx->pc = PC_U32\(g31\);\s*(?:\(void\)\w+;\s*)*PC_L\(g31,31\);\s*\}',t) else None
def do_jogo(T,w):b=w if w in T else w.lstrip('_');return T.get(b)=='codigo' or b in LIBC and b not in T # o PS2Recomp ignora o _ do comeco
def tabela():return json.load(open(J)) if os.path.exists(J) else {}
if sys.argv[1]=='aprender':
    r={}
    for p in glob.glob(sys.argv[3]+'/sub_*.cpp'):
        m=re.search(CH,sem(open(p).read()));q=sys.argv[2]+'/'+os.path.basename(p)
        if not m or not os.path.exists(q) or os.path.getsize(p)>3000:continue
        c=corpo(open(q).read());v='codigo' if c is None else None if c==m[1]+'(rdram, ctx, runtime);' else c
        if v is not None:
            if r.get(m[2],v)!=v:print('dois jeitos:',m[2],r[m[2]],v);v='codigo' if 'codigo' in(v,r[m[2]]) else v
            r[m[2]]=v
    json.dump(r,open(J,'w'),indent=0,sort_keys=True);print('aprendidas',len(r),'codigo',sum(v=='codigo' for v in r.values()))
elif sys.argv[1]=='toml':
    T=tabela();t=open(sys.argv[2]).read();m=re.search(r'^stubs = \[\n(.*?)^\]',t,re.M|re.S);fica=[];sai=[]
    for l in m[1].splitlines(True):
        n=re.search(r'"([^"@]+)',l)
        (sai if n and do_jogo(T,n[1]) else fica).append(l)
    open(sys.argv[2],'w').write(t[:m.start(1)]+''.join(fica)+t[m.end(1):])
    # o PS2Recomp tambem troca so pelo NOME: no executavel de trabalho a 1a letra vira J (memcpy -> Jemcpy) e ele deixa o codigo do jogo
    import struct
    e=re.search(r'^input = "(.*)"',t,re.M)[1];d=bytearray(open(e,'rb').read());sh,=struct.unpack_from('<I',d,32);q,=struct.unpack_from('<H',d,48);S=[struct.unpack_from('<10I',d,sh+i*40) for i in range(q)];n=0
    for x in S:
        if x[1]!=2:continue
        o=S[x[6]][4]
        for i in range(x[4],x[4]+x[5],16):
            k=o+struct.unpack_from('<I',d,i)[0];w=bytes(d[k:d.index(0,k)]).decode('latin1')
            if d[i+12]&15==2 and do_jogo(T,w):d[k]=74;n+=1
    open(e,'wb').write(d);print('nomes escondidos do PS2Recomp',n)
    print('pecas trocadas',len(fica),'| ficam com o codigo do jogo',len(sai))
elif sys.argv[1]=='corpos':
    T=tabela();n=0
    for p in glob.glob(sys.argv[2]+'/sub_*.cpp'):
        if os.path.getsize(p)>3000:continue
        t=open(p).read();m=re.search(CH,t);v=T.get(m[2]) if m else None
        if v=='codigo':v=T.get('_'+m[2]) # a funcao de dentro tem o mesmo nome com _
        if v and v!='codigo' and m[2].startswith(('sceMc','mce')) and 'motor' not in sys.argv:v=None # sem o motor conhecido, os saves passam pelas pecas do cartao
        if v is not None and v!='codigo':t=t[:m.start()]+(v or '(void)rdram; (void)runtime;')+' // V81w: pecas.json ('+m[2]+')'+t[m.end():];open(p,'w').write(t);n+=1
    print('respostas do PC postas',n)
