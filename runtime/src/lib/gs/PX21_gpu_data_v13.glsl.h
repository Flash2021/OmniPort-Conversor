#pragma once // Mantem uma unica definicao dos shaders privados.
static constexpr const char *px21GpuDataComputeV13=R"PX21GLSL( // Operacoes de dados executadas diretamente na GPU.
#version 430 core // Usa o mesmo requisito OpenGL 4.3 do rasterizador existente.
layout(local_size_x=256) in; // Distribui conversao de pixels e paletas entre invocacoes independentes.
layout(std430,binding=0) coherent buffer Vram { uint memoryWords[]; }; // Conserva a VRAM residente e suas escritas mascaradas.
layout(std430,binding=1) readonly buffer Tables { uint lookup[]; }; // Reutiliza exatamente as tabelas de enderecos validadas.
layout(std430,binding=4) coherent buffer Palettes { uint paletteWords[]; }; // Armazena versoes imutaveis da paleta para desenhos pendentes.
layout(std430,binding=5) readonly buffer Input { uint inputWords[]; }; // Recebe os bytes originais da imagem sem conversao na CPU.
layout(std430,binding=6) readonly buffer Parameters { uint p[]; }; // Recebe apenas o estado necessario para esta operacao.
uint bitsAt(uint psm,uint base,uint bw,uvec2 xy) { // Reproduz o enderecamento fisico usado pelo rasterizador.
    uint meta=psm*6u,w=lookup[meta+1u],h=lookup[meta+2u]; // Obtem a largura e a altura da pagina do formato.
    uint page=(xy.y/h)*((bw*64u)/w)+(xy.x/w); // Conserva o passo de paginas, inclusive os formatos indexados.
    return (base*2048u+page*65536u+lookup[lookup[meta]+(xy.y%h)*w+xy.x%w])&33554431u; // Mantem o retorno circular dos quatro MiB.
} // Encerra o calculo do endereco sem acesso ao host.
uint readPixel(uint psm,uint base,uint bw,uvec2 xy) { // Le somente o pixel necessario para a paleta.
    uint bits=bitsAt(psm,base,bw,xy),n=lookup[psm*6u+4u]; // Seleciona o tamanho e o deslocamento efetivos do pixel.
    uint mask=n==32u?0xffffffffu:(1u<<n)-1u; // Preserva a leitura de CT24 sem incluir seu byte alto.
    return (memoryWords[bits>>5u]>>(bits&31u))&mask; // Extrai os bits da mesma memoria usada pelos desenhos.
} // Encerra a leitura da paleta.
void writePixel(uint psm,uint base,uint bw,uvec2 xy,uint value) { // Escreve apenas os bits do pixel transferido.
    uint bits=bitsAt(psm,base,bw,xy),n=lookup[psm*6u+4u]; // Mantem CT16, CT24 e os formatos de quatro e oito bits.
    uint mask=n==32u?0xffffffffu:((1u<<n)-1u)<<(bits&31u); // Conserva os vizinhos e os canais nao escritos.
    uint shifted=value<<(bits&31u),at=bits>>5u; // Posiciona o novo valor na palavra fisica correta.
    uint old=atomicAdd(memoryWords[at],0u); // Le a palavra sem disputar pixels vizinhos na mesma palavra.
    for(;;) { // Repete somente quando outra invocacao atualiza os bits vizinhos.
        uint actual=atomicCompSwap(memoryWords[at],old,(old&~mask)|(shifted&mask)); // Faz a escrita mascarada sem perder atualizacoes concorrentes.
        if(actual==old)break; // Encerra apos confirmar a atualizacao completa.
        old=actual; // Reaplica a mascara sobre o valor atualizado pelo vizinho.
    } // Encerra a operacao atomica do pixel.
} // Encerra a escrita conservando a semantica original.
void main() { // Executa uma transferencia ou uma carga de paleta por comando.
    uint id=gl_GlobalInvocationID.x; // Identifica o pixel ou indice de paleta desta invocacao.
    if(p[0]==0u) { // Uma carga de paleta usa exatamente um grupo de 256 invocacoes.
        uint previous=p[1]*512u,current=p[2]*512u; // Seleciona a versao anterior e a nova versao da paleta.
        paletteWords[current+id]=paletteWords[previous+id]; // Conserva a metade baixa das entradas nao recarregadas.
        paletteWords[current+id+256u]=paletteWords[previous+id+256u]; // Conserva tambem a metade alta ou as entradas CT16 restantes.
        memoryBarrierBuffer();barrier(); // Completa a copia dentro do grupo antes das atualizacoes parciais.
        bool four=p[3]==20u || p[3]==36u || p[3]==44u; // Distingue as texturas de quatro bits.
        bool sixteen=p[4]==2u || p[4]==10u; // Distingue as paletas CT16 e CT16S.
        uint count=four?16u:256u,base=(p[7]&(sixteen?31u:15u))*16u; // Reproduz a quantidade de entradas e a mascara de CSA.
        bool suffix=p[6]==0u && !sixteen && !four; // Preserva a carga parcial CSM1 de paleta de 32 bits.
        uint first=suffix?base:0u; // Mantem as entradas anteriores ao inicio da carga parcial.
        if(id>=first && id<count) { // Cada invocacao atualiza uma entrada independente.
            uint source=(id&231u)|((id&8u)<<1u)|((id&16u)>>1u); // Reproduz a troca dos bits 3 e 4 do indice CSM1.
            uvec2 xy=p[6]==0u?uvec2(source&15u,source>>4u):uvec2(p[9]*16u+id,p[10]); // Conserva CSM1 e os deslocamentos CSM2.
            uint bw=p[6]==0u?1u:max(p[8],1u); // Preserva o passo original da paleta.
            uint raw=readPixel(p[4],p[5],bw,xy); // Busca diretamente a paleta na VRAM residente.
            uint dest=(suffix?id:base+id)&(sixteen?511u:255u); // Mantem o retorno circular da memoria da paleta.
            paletteWords[current+dest]=raw&65535u; // Armazena a metade baixa ou a entrada CT16.
            if(!sixteen)paletteWords[current+dest+256u]=raw>>16u; // Armazena a metade alta das paletas de 32 bits.
        } // Encerra a atualizacao da entrada da paleta.
        return; // Encerra sem baixar a paleta ou a VRAM para a CPU.
    } // Encerra o caminho de carga de paleta.
    if(id>=p[1])return; // Ignora as invocacoes extras do ultimo grupo da imagem.
    uint sourceBits=id*p[8],word=sourceBits>>5u,shift=sourceBits&31u; // Localiza o pixel nos bytes originais da transferencia.
    uint value=inputWords[word]>>shift; // Extrai a primeira parte do pixel empacotado.
    if(shift+p[8]>32u)value|=inputWords[word+1u]<<(32u-shift); // Reconstroi CT24 quando o pixel cruza uma palavra.
    uint pixel=p[2]+id; // Continua do numero de pixels ja transferidos anteriormente.
    uvec2 xy=uvec2(p[6]+pixel%p[5],p[7]+pixel/p[5]); // Mantem a posicao da transferencia entre varios pacotes IMAGE.
    writePixel(p[3],p[4],p[9],xy,value); // Converte o arranjo da textura diretamente para a memoria usada pela GPU.
} // Encerra a operacao sem uma copia intermediaria da imagem na CPU.
)PX21GLSL"; // Encerra o shader de dados nativos.
