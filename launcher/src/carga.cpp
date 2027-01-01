// carga-cpu: ocupa todos os núcleos com contas de resultado conhecido. Se um núcleo errar uma conta, o programa
// termina com código 3: é o primeiro sinal de clock alto ou tensão baixa demais, antes de o PC travar.
// Fica rodando até ser encerrado. Usado por dados/cpu/cpu.py, sem Qt.
#include <cmath>
#include <cstdint>
#include <cstdlib>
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
    unsigned n = std::thread::hardware_concurrency();
    if (n == 0) n = 16;
    std::vector<std::thread> l;
    for (unsigned i = 0; i < n; ++i)
        l.emplace_back([certo] { for (;;) if (rodada() != certo) _exit(3); });
    for (auto &t : l) t.join();
}
