// carga-cpu: ocupa todos os núcleos com contas de resultado conhecido. Se um núcleo errar uma conta, o programa
// termina com código 3: é o primeiro sinal de clock alto ou tensão baixa demais, antes de o PC travar.
// Fica rodando até ser encerrado. Usado por dados/cpu/cpu.py, sem Qt.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <pthread.h>
#include <sched.h>
#include <thread>
#include <vector>
#include <unistd.h>

// Mistura inteiros, multiplicação, divisão e raiz: parecido com o "stress --cpu", mas conferível.
__attribute__((noinline)) static uint64_t rodada()
{
    volatile double semente = 1.000000119;   // volatile: o compilador não pode calcular isto antes
    double x = semente, y = 0;
    uint64_t h = 1469598103934665603ULL;
    for (uint32_t i = 1; i <= 400000; ++i) {
        x = std::sqrt(x * 1.7 + double(i));
        y += x / (double(i) + 0.5);
        uint64_t b;
        static_assert(sizeof b == sizeof y);
        __builtin_memcpy(&b, &y, sizeof b);
        h = (h ^ b) * 1099511628211ULL;
        h ^= h >> 29;
    }
    return h;
}

int main()
{
    const uint64_t certo = rodada();
    // Uma conta presa em cada processador: nenhum núcleo descansa, e o sistema não passa o trabalho de um para outro.
    std::vector<int> onde;
    cpu_set_t pode;
    if (sched_getaffinity(0, sizeof pode, &pode) == 0)
        for (int i = 0; i < CPU_SETSIZE; ++i) if (CPU_ISSET(i, &pode)) onde.push_back(i);
    if (onde.empty()) onde.assign(std::max(1u, std::thread::hardware_concurrency()), -1);
    std::vector<std::thread> l;
    for (const int cpu : onde)
        l.emplace_back([certo, cpu] {
            if (cpu >= 0) { cpu_set_t c; CPU_ZERO(&c); CPU_SET(cpu, &c); pthread_setaffinity_np(pthread_self(), sizeof c, &c); }
            for (;;) if (rodada() != certo) _exit(3);
        });
    for (auto &t : l) t.join();
}
