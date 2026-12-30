#!/usr/bin/env python3
# icone_janela.py ICONE.png SAIDA/px21_icone_janela.h : icone 128x128 da janela do jogo
import sys
from PIL import Image
b=Image.open(sys.argv[1]).convert('RGBA').resize((128,128)).tobytes();W=[int.from_bytes(b[i:i+4],'little') for i in range(0,len(b),4)];r=[];i=0
while i<len(W):
    j=i
    while j<len(W) and W[j]==W[i]:j+=1
    r+=[j-i,W[i]];i=j
open(sys.argv[2],'w').write('#pragma once\n#include <cstdint>\nnamespace px21icone {\ninline constexpr int kLado = 128;\ninline constexpr uint32_t kPares[] = {\n'+'\n'.join('    '+' '.join('0x%x,'%x for x in r[k:k+16]) for k in range(0,len(r),16))+'\n};\n} // namespace px21icone\n')
