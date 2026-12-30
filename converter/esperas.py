#!/usr/bin/env python3
# PX21 V81u: ESPERAS. Acha os trechos em que o jogo so gira esperando alguem mudar a memoria ("enquanto o sinal nao cair"): queimam um nucleo inteiro no PC.
# Regra (so entra o que e espera com certeza): laco curto, sem gravar nada, sem chamar ninguem; le a memoria; e cada volta comeca do zero
# (nenhum registrador passa de uma volta para outra, entao nao ha contador). Leitura de relogio (Count) fica de fora: e espera por tempo, ja tem dono.
import struct,sys,json
def regs(x): # (le, escreve, tipo) de uma instrucao; None = nao pode estar numa espera
    p=x>>26;s,t,d,f=x>>21&31,x>>16&31,x>>11&31,x&63
    if x==0:return (),None,''
    if p==0:
        if f in(0,2,3,0x38,0x3A,0x3B,0x3C,0x3E,0x3F):return (t,),d,''
        if f in(4,6,7,0x14,0x16,0x17):return (s,t),d,''
        if f in(0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x2A,0x2B,0x2C,0x2D,0x2E,0x2F,10,11):return (s,t)+((d,) if f in(10,11) else ()),d,''
        if f==15:return (),None,'' # sync
        return None
    if p in(9,10,11,12,13,14,25):return (s,),t,''
    if p==15:return (),t,''
    if p in(32,33,35,36,37,39,55):return (s,),t,'le'
    if p in(4,5,20,21):return (s,t),None,'desvio'
    if p in(6,7,22,23):return (s,),None,'desvio'
    if p==1 and t in(0,1,2,3):return (s,),None,'desvio'
    if p==2:return (),None,'pulo'
    return None
def achar(a,w): # -> [(inicio, desvio de volta, enderecos lidos (registrador, deslocamento))]
    r=[]
    for i,x in enumerate(w):
        k=regs(x)
        if not k or k[2] not in('desvio','pulo') or i+1>=len(w):continue
        alvo=((x&0x3FFFFFF)<<2)-a>>2 if k[2]=='pulo' else i+1+(((x&65535)^32768)-32768)
        if not 0<=alvo<=i or i-alvo>14:continue
        corpo=list(range(alvo,i+2));escreve=set();antes=set();leit=[];ok=True;fora=set()
        for j in corpo:
            q=regs(w[j])
            if q is None or (q[2] in('desvio','pulo') and j!=i and not (q[2]=='desvio' and not alvo<=j+1+(((w[j]&65535)^32768)-32768)<=i+1)):ok=False;break
            antes|={z for z in q[0] if z and z not in escreve}
            if q[2]=='le':leit.append((w[j]>>21&31,((w[j]&65535)^32768)-32768,w[j]>>26))
            if q[1]:escreve.add(q[1])
        if ok and leit and not antes&escreve and (k[0] and any(z for z in k[0]) or k[2]=='pulo'):r.append((a+alvo*4,a+i*4,leit))
    return r
if __name__=='__main__':
    import os,importlib.util as U
    A=os.path.dirname(os.path.abspath(__file__));arg=sys.argv;sys.argv=['x','so'];s=U.spec_from_file_location('rec',A+'/reconhecer.py');R=U.module_from_spec(s);s.loader.exec_module(R)
    a,t=R.codigo(arg[1]);w=struct.unpack('<%dI'%(len(t)//4),t[:len(t)//4*4]);r=achar(a,w)
    if len(arg)>2:json.dump({'%x'%y:'%x'%x for x,y,_ in r},open(arg[2],'w'))
    print('esperas girando',len(r),[('%x'%x,'%x'%y) for x,y,_ in r][:12])
    if os.environ.get('VER'):
        for x,y,l in r:print('%x'%x,[('$%d'%b,hex(o)) for b,o,_ in l],' '.join('%08x'%z for z in w[(x-a)//4:(y-a)//4+2]))
