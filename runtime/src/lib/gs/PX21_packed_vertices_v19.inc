    const auto px21PackedVerticesV19=[&](uint32_t &offset,uint32_t nloop,uint32_t nreg,const uint8_t *regs,uint64_t expectedPayload)->bool { // Reutiliza somente o formato PACKED frequente, sem alterar a montagem de primitivas.
        static const bool enabled=[] {const char *p=std::getenv("PX21_NATIVE_GIF_V19");return !p || std::strcmp(p,"0")!=0;}(); // Permite comparar com o parser anterior.
        if(!enabled || ps2_log::diagnostics_enabled() || nreg!=3u || regs[1]!=1u || (regs[0]!=2u && regs[0]!=3u) || (regs[2]!=4u && regs[2]!=5u) || expectedPayload>sizeBytes-offset)return false; // Um pacote incompleto segue o comportamento anterior.
        const bool stq=regs[0]==2u,xyzf=regs[2]==4u; // Resolve descritores uma vez por tag, preservando suas variantes.
        for(uint32_t loop=0;loop<nloop;++loop) { // Conserva exatamente a ordem ST/UV, RGBA e XYZ do convidado.
            const uint8_t *p=data+offset; // O teste anterior garante que os tres qwords existem.
            const uint64_t texLo=loadLE64(p),texHi=loadLE64(p+8u); // Conserva bits sem conversao numerica de floats.
            if(stq) {const uint32_t s=uint32_t(texLo),t=uint32_t(texLo>>32u),q=uint32_t(texHi);std::memcpy(&m_curS,&s,4u);std::memcpy(&m_curT,&t,4u);std::memcpy(&m_curQ,&q,4u);if(m_curQ==0.0f)m_curQ=1.0f;} // Mantem inclusive o tratamento original de Q zero.
            else {m_curU=uint16_t(texLo&0x3fffu);m_curV=uint16_t((texLo>>32u)&0x3fffu);} // Mantem o desempacotamento UV original.
            const uint64_t rgbaLo=loadLE64(p+16u),rgbaHi=loadLE64(p+24u); // Consulta os mesmos quatro bytes de cor.
            m_curR=uint8_t(rgbaLo);m_curG=uint8_t(rgbaLo>>32u);m_curB=uint8_t(rgbaHi);m_curA=uint8_t(rgbaHi>>32u); // Atualiza o latch antes do vertex kick original.
            const uint64_t xyzLo=loadLE64(p+32u),xyzHi=loadLE64(p+40u); // Conserva XYZ e ADC do terceiro qword.
            GSVertex &v=m_vtxQueue[m_vtxCount%kMaxVerts]; // Usa o mesmo slot do frontend original.
            v.x=float(uint16_t(xyzLo))/16.0f;v.y=float(uint16_t(xyzLo>>32u))/16.0f; // Mantem coordenadas fixas de dezesseis bits.
            v.z=double(xyzf?uint32_t((xyzHi>>4u)&0xffffffu):uint32_t(xyzHi)); // Mantem a largura original de XYZF e XYZ.
            v.r=m_curR;v.g=m_curG;v.b=m_curB;v.a=m_curA;v.q=m_curQ;v.s=m_curS;v.t=m_curT;v.u=m_curU;v.v=m_curV;v.fog=xyzf?uint8_t(xyzHi>>36u):m_curFog; // Preserva todos os atributos e latches do vertice.
            offset+=48u;vertexKick(((xyzHi>>47u)&1u)==0u); // Mantem ADC, strips, fans, historico e o Submit original.
        } // Encerra a mesma sequencia de vertices sem tres dispatches por vertice.
        return true; // Informa que este payload inteiro ja foi consumido.
    }; // Nenhum estado do GS ou comando de desenho e omitido.
