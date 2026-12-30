#!/usr/bin/env python3
# PX21 V81u: PONTEIROS. Acha as funcoes que so sao chamadas por endereco guardado (metodos virtuais, avisos, tabelas) e que nenhum "jal" mostra.
# Olha os dados do executavel e os enderecos montados no codigo (lui + addiu). ponteiros.py conferir ELF_COM_NOMES = mede contra a lista verdadeira.
import struct,sys,os,collections as C,bisect
def secoes(d):
    sh,=struct.unpack_from('<I',d,32);n,sx=struct.unpack_from('<HH',d,48);S=[struct.unpack_from('<10I',d,sh+i*40) for i in range(n)];st=S[sx][4]
    return [(d[st+x[0]:st+x[0]+60].split(b'\0',1)[0].decode('latin1'),x) for x in S]
def achar(d,a,t,ini): # -> {endereco: de onde}, tabelas de desvio (switch)
    n=len(t)//4;w=struct.unpack('<%dI'%n,t[:n*4]);fim=a+n*4;P=C.defaultdict(set);L=sorted(ini)
    def acaba(v): # antes de v tem de acabar outra funcao: volta (jr $ra) ou pulo para outra funcao, com a instrucao seguinte; ou enchimento de zeros
        i=(v-a)//4;j=i-1
        while j>0 and (w[j]==0 or w[j]>>15==0x27BD<<1 and w[j-1]!=0x03E00008):j-=1 # V81w: pula tambem a sobra do fim da anterior ('addiu sp, +N' solto)
        if w[i]>>16==0x27BD and w[i]&0x8000 and not v&7:return True # comeca reservando pilha: e comeco de funcao mesmo depois de codigo que nao volta (Exit, eret)
        if i and (w[i-1]==0x03E00008 or w[i-1]>>26==2):return False # V81x: e a instrucao que acompanha a volta/pulo da anterior, nao um comeco (190dac: cortava a gravacao fora)
        return w[i]!=0 and (j<=0 or any(w[k]==0x03E00008 or w[k]>>26==2 for k in (j,j-1) if k>=0))
    for i,x in enumerate(w): # pulo direto para fora da funcao (a chamada e a ultima coisa que ela faz)
        if x>>26==2:
            v=(x&0x3FFFFFF)<<2
            if a<=v<fim and bisect.bisect_right(L,v)!=bisect.bisect_right(L,a+i*4):P[v].add('pulo')
    # enderecos montados no codigo
    base={}
    for i,x in enumerate(w):
        op=x>>26
        if a+i*4 in ini:base={}
        if op==15:base[x>>16&31]=(x&65535)<<16
        elif op==9 and (x>>21&31) in base:
            v=base[x>>21&31]+((x&65535)^32768)-32768;r=x>>16&31
            if r==(x>>21&31):base.pop(r,None)
            if a<=v<fim and not v&3:P[v].add('codigo')
        elif op==0 and x&63==8:base={} if (x>>21&31)==31 else base
    # tabelas de desvio (switch): "jr $reg" com o endereco da tabela montado logo antes; o tamanho vem do "sltiu" que protege
    Q=[(x[3],d[x[4]:x[4]+x[5]//4*4]) for nome,x in secoes(d) if x[1]==1 and x[3] and x[3]!=a and x[5]];desvios=set()
    def le(e):
        for b,q in Q:
            if b<=e<b+len(q)-3:return struct.unpack_from('<I',q,e-b)[0]
    for i,x in enumerate(w):
        if x>>26==0 and x&0x1FFFFF==8 and x>>21&31!=31:
            alto={};tab=set();lim=0
            for y in w[max(0,i-24):i]:
                o=y>>26;s_=((y&65535)^32768)-32768
                if o==15:alto[y>>16&31]=(y&65535)<<16
                elif o in(9,35) and (y>>21&31) in alto:tab.add(alto[y>>21&31]+s_)
                elif o==11:lim=y&65535
            for e in tab:
                for k in range(lim or 512):
                    z=le(e+k*4)
                    if z is None or not a<=z<fim or z&3:break
                    desvios.add(e+k*4)
    for nome,x in secoes(d):
        if x[1]==1 and x[3] and x[3]!=a and x[5] and not nome.startswith(('.DVP','.vu')):
            q=d[x[4]:x[4]+x[5]//4*4];v=struct.unpack('<%dI'%(len(q)//4),q);i=0
            while i<len(v):
                if a<=v[i]<fim and not v[i]&3:P[v[i]].add('desvio' if x[3]+i*4 in desvios else 'dado')
                i+=1
    r={}
    for v,de in P.items():
        if v in ini or 'desvio' in de:continue
        if acaba(v) or 'dado' in de and not v&7 and w[(v-a)//4-1]==0 and w[(v-a)//4] and 0x03E00008 in w[max(0,(v-a)//4-7):(v-a)//4]:r[v]='+'.join(sorted(de))
    return r
def todas(d,a,t,ini): # repete: funcao nova separa outra
    ini=set(ini);novas={}
    for _ in range(4):
        r=achar(d,a,t,ini)
        if not r:break
        novas.update(r);ini|=set(r)
    return novas
def partes(R,jogo): # corte do executavel em funcoes, igual para todos (nomes.py e a base): (inicio, codigo, {funcao: instrucoes}, {funcao: fim}, so por ponteiro)
    d=open(jogo,'rb').read();a,t=R.codigo(jogo);F=R.funcoes(a,t);ent=struct.unpack_from('<I',d,24)[0];n=len(t)//4;w=struct.unpack('<%dI'%n,t[:n*4]);jal={(x&0x3FFFFFF)<<2 for x in w if x>>26==3}
    solto=lambda x:w[(x-a)//4]>>15==0x27BD<<1 # 'addiu sp, +N' solto = sobra do fim da funcao anterior
    F={x for x in F if x in jal or x==ent or not solto(x)}
    P={x:o for x,o in todas(d,a,t,F|{ent}).items() if not solto(x)};L=sorted(F|set(P)|{ent});F={};FIM={}
    for i,x in enumerate(L):
        q=list(w[(x-a)//4:((L[i+1] if i+1<len(L) else a+n*4)-a)//4]);z=0;longe=0
        for k,y in enumerate(q): # dados no meio do codigo: a funcao acaba num buraco de 8 zeros que nenhum desvio dela atravessa
            z=z+1 if y==0 else 0;o=y>>26
            if o in(1,4,5,6,7,20,21,22,23) or o==17 and y>>21&31==8:longe=max(longe,k+1+(((y&65535)^32768)-32768))
            if z==8 and k-7>longe:q=q[:k-7];break
        corta=z==8
        while len(q)>2 and (q[-1]==0 and q[-2]!=0x03E00008 or q[-1]>>15==0x27BD<<1 and q[-2]!=0x03E00008 and 0x03E00008 in q[-8:-2]):q.pop()
        F[x]=q;FIM[x]=x+len(q)*4 if corta else (L[i+1] if i+1<len(L) else a+n*4)
    return a,t,F,FIM,P
if __name__=='__main__' and sys.argv[1]=='conferir':
    A=os.path.dirname(os.path.abspath(__file__));import importlib.util as U;arg=sys.argv;sys.argv=['x','so'];s=U.spec_from_file_location('rec',A+'/reconhecer.py');R=U.module_from_spec(s);s.loader.exec_module(R)
    p=arg[2];d=open(p,'rb').read();a,t=R.codigo(p);F=set(R.funcoes(a,t));N=todas(d,a,t,F);v=set()
    for nome,x in secoes(d):
        if x[1]==2:
            for i in range(x[5]//16):
                _,y,z,inf,_,_=struct.unpack_from('<IIIBBH',d,x[4]+i*16)
                if inf&15==2 and a<=y<a+len(t):v.add(y)
    print('verdadeiras',len(v),'| pelo codigo',len(F),'(falsas %d)'%len(F-v),'| pelos ponteiros +%d (falsas %d)'%(len(N),len(set(N)-v)),'| ainda faltam',len(v-F-set(N)))
    print('falsas por origem',C.Counter(N[x] for x in set(N)-v).most_common(),[hex(x) for x in list(set(N)-v)[:6]],'faltam',[hex(x) for x in sorted(v-F-set(N))[:12]],'falsas codigo',[hex(x) for x in sorted(F-v)[:6]])
