#pragma once // Mantem a fila do host privada ao backend grafico.
#include <algorithm> // Limita a contabilizacao de bytes sem depender de includes externos.
#include <atomic> // V80qy: tempo do jogo parado na fila
#include <cstdint> // V80qy
#include <chrono> // V80qy
#include <cstddef> // Define size_t para a fila privada.
#include <condition_variable> // Desbloqueia produtores somente quando ha espaco ou trabalho concluido.
#include <deque> // Conserva a ordem FIFO de todos os comandos.
#include <exception> // Propaga falhas assincronas na proxima fronteira sincronizada.
#include <functional> // Armazena operacoes com dados de vida propria.
#include <future> // Mantem as esperas explicitas de leitura, reset e apresentacao.
#include <memory> // Conserva a vida de comandos ate sua execucao.
#include <mutex> // Protege somente a fila, sem bloquear o callback de audio.
#include <stdexcept> // Recusa enqueues depois do encerramento.
#include <thread> // Usa o mesmo unico worker grafico do backend anterior.
class Px21OrderedJobsV19 { // Nao cria threads por textura nem altera a ordem dos acessos GL.
    struct Job {std::function<void()> function;size_t bytes;}; // Contabiliza somente dados retidos na fila.
    std::mutex mutex;std::condition_variable changed;std::deque<Job> jobs; // Centraliza a sincronizacao do host.
    size_t queuedBytes=0;std::atomic<uint64_t> paradoNs{0};bool stopping=false;std::exception_ptr failure;std::thread worker; // A falha e lida e escrita apenas no worker.
    // V80qy: o tempo que o jogo fica parado esperando vaga sai na linha da travada ("jogo parado na fila"). Testado e DESFEITO na mesma
    // versao: folga larga (8192 pedidos / 64 MB) com limite de 3 imagens deixou a fila 2-3 imagens atras da tela (atraso 30-80 ms) e
    // dobrou as travadas (10 -> 29). Com 64 pedidos / 16 MB o jogo ainda parava 13-30 ms em 5 de 15 travadas (fila cheia enquanto a
    // gravacao espera a tela): V80qy3 = 256 pedidos, mesmos 16 MB, sem limite de imagens.
    static constexpr size_t maxPedidos=256u, maxBytes=size_t(16u)*1024u*1024u;
    void enqueue(std::function<void()> job,size_t bytes) { // Conserva FIFO e limita memoria acumulada.
        std::unique_lock lock(mutex); // As cargas seguem a exclusao mutua original do backend.
        const auto vaga=[&]{return stopping || (jobs.size()<maxPedidos && (jobs.empty() || bytes<=maxBytes-std::min(queuedBytes,maxBytes)));};
        if(!vaga()) { const auto t0=std::chrono::steady_clock::now(); changed.wait(lock,vaga); // contrapressao: so quando lota de verdade
            paradoNs.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-t0).count()),std::memory_order_relaxed); }
        if(stopping)throw std::runtime_error("PX21 GPU worker encerrado"); // Nunca conserva um comando sem executor.
        jobs.push_back({std::move(job),bytes});queuedBytes+=bytes; // Publica dados inteiramente inicializados.
        lock.unlock();changed.notify_all(); // Permite que o worker consuma o primeiro comando.
    } // Encerra a publicacao sem esperar a GPU.
public:
    uint64_t tirarParadoNs() { return paradoNs.exchange(0,std::memory_order_relaxed); } // V80qy: tempo do jogo parado esperando vaga
    Px21OrderedJobsV19():worker([this]{ // Um unico worker permanece dono do contexto GL.
        for(;;) { // Processa tambem os comandos pendentes durante o encerramento.
            Job job; // Mantem os dados vivos enquanto o comando roda.
            {std::unique_lock lock(mutex);changed.wait(lock,[&]{return stopping || !jobs.empty();}); // Espera sem polling.
             if(stopping && jobs.empty())break; // Encerra somente depois de consumir a fila.
             job=std::move(jobs.front());jobs.pop_front();queuedBytes-=job.bytes;} // Libera capacidade antes de executar.
            changed.notify_all();job.function(); // Executa na mesma ordem em que o jogo publicou.
        } // Encerra o consumo FIFO.
    }) {} // O contexto e criado explicitamente pelo backend no mesmo worker.
    ~Px21OrderedJobsV19(){ {std::lock_guard lock(mutex);stopping=true;}changed.notify_all();worker.join();} // Completa comandos antes de liberar o armazenamento.
    Px21OrderedJobsV19(const Px21OrderedJobsV19&)=delete; // Evita duplicar a propriedade do worker.
    void call(std::function<void()> function,bool checkFailure=true) { // Mantem uma fronteira explicita quando o chamador precisa do resultado.
        auto task=std::make_shared<std::packaged_task<void()>>([this,function=std::move(function),checkFailure]{if(checkFailure && failure)std::rethrow_exception(failure);function();}); // Propaga erros pelo mesmo future da chamada anterior.
        auto result=task->get_future();enqueue([task]{(*task)();},0u);result.get(); // Aguarda tambem todos os comandos anteriores da fila.
    } // Encerra a fronteira sincronizada.
    void post(std::function<void()> function,size_t bytes) { // Usa dados copiados antes de devolver o controle ao jogo.
        enqueue([this,function=std::move(function)]{if(failure)return;try{function();}catch(...){failure=std::current_exception();}},bytes); // Conserva a primeira falha e a informa na proxima call.
    } // Encerra sem uma ida e volta de thread por carga independente.
}; // Encerra a fila privada; nenhuma estrutura do convidado muda.
