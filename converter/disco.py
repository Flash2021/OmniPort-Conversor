#!/usr/bin/env python3
# PX21 V81u: DISCO. disco.py JOGO.iso PASTA -> PASTA/jogo.elf (o executavel que o PS2 abre) + PASTA/disco.json (arquivos) + PASTA/simbolos_N.elf / mapa_N.txt
# (executaveis com nomes e mapas do ligador esquecidos no disco, mesmo dentro de pacotes sem compressao). A ISO so e lida.
import sys,os,re,struct,json,mmap
iso,D=sys.argv[1],sys.argv[2];os.makedirs(D,exist_ok=True);f=open(iso,'rb');m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ);S=2048
if m[16*S+1:16*S+6]!=b'CD001':sys.exit('nao e uma imagem ISO9660 (setores de 2048): converta a imagem antes')
A={}
def pasta(l,z,c,n=0):
    q=m[l*S:l*S+z];i=0
    while i<len(q):
        t=q[i]
        if t==0:i=(i//S+1)*S;continue # registro nao atravessa setor
        a,=struct.unpack_from('<I',q,i+2);b,=struct.unpack_from('<I',q,i+10);nm=q[i+33:i+33+q[i+32]];i+=t
        if nm in(b'\0',b'\1'):continue
        nm=c+nm.decode('latin1').split(';')[0]
        if q[i-t+25]&2:
            if n<16:pasta(a,b,nm+'/',n+1)
        else:A[nm]=(a*S,b)
r=m[16*S+156:16*S+190];pasta(*struct.unpack_from('<I4xI',r,2),'')
cn=next((k for k in A if k.upper()=='SYSTEM.CNF'),None)
if not cn:sys.exit('disco sem SYSTEM.CNF: nao parece jogo de PS2')
o,z=A[cn];cnf=m[o:o+z].decode('latin1');g=re.search(r'BOOT2\s*=\s*cdrom0?:\\*([^;\s]+)',cnf,re.I)
if not g:sys.exit('SYSTEM.CNF sem BOOT2 (jogo de PS1?)')
alvo=g[1].replace('\\','/').upper();k=next((x for x in A if x.upper()==alvo),None)
if not k:sys.exit('executavel %s nao esta no disco'%alvo)
o,z=A[k];e=m[o:o+z]
if e[:4]!=b'\x7fELF':sys.exit('%s nao e um ELF (protegido ou comprimido)'%alvo)
open(D+'/jogo.elf','wb').write(e);dono=lambda p:next((x for x,(a,b) in A.items() if a<=p<a+b),'?');achados=[]
def simb(p): # ELF de MIPS com tabela de simbolos de verdade? devolve o tamanho
    h=m[p:p+52]
    if len(h)<52 or h[4:6]!=b'\1\1' or struct.unpack_from('<H',h,18)[0]!=8:return 0
    sh,=struct.unpack_from('<I',h,32);ne,nn,sx=struct.unpack_from('<HHH',h,46)
    if ne!=40 or not nn or p+sh+nn*40>len(m):return 0
    s=[struct.unpack_from('<10I',m,p+sh+i*40) for i in range(nn)]
    if not any(x[1]==2 and x[5]>16*300 for x in s):return 0
    return max([sh+nn*40]+[x[4]+x[5] for x in s if x[1]!=8])
p=m.find(b'\x7fELF')
while p>=0:
    n=0 if p==o else simb(p)
    if n and p+n<=len(m):
        a='simbolos_%d.elf'%len(achados);open(D+'/'+a,'wb').write(m[p:p+n]);achados.append((a,dono(p),n))
    p=m.find(b'\x7fELF',p+4)
p=m.find(b'Address  Size     Align Out');i=0
while p>=0 and i<8:
    n=0
    while p+n<len(m) and n<(64<<20): # texto ate o primeiro bloco com zero
        b=m[p+n:p+n+65536];q=b.find(b'\0');n+=len(b) if q<0 else q
        if q>=0:break
    open(D+'/mapa_%d.txt'%i,'wb').write(m[p:p+n]);achados.append(('mapa_%d.txt'%i,dono(p),n));i+=1;p=m.find(b'Address  Size     Align Out',p+n+1)
vid=[x for x in A if x.lower().endswith(('.pss','.bik','.sfd','.mpg','.ipu'))]
json.dump({'executavel':k,'arquivos':{x:list(v) for x,v in A.items()},'nomes':achados,'videos':vid},open(D+'/disco.json','w'),indent=0)
print('executavel %s (%d KB) | arquivos %d | videos soltos %d | com nomes: %s'%(k,z>>10,len(A),len(vid),', '.join('%s (dentro de %s, %d KB)'%(a,b,c>>10) for a,b,c in achados) or 'nenhum'))
