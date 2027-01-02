// carga-cpu: ocupa todos os núcleos com contas de resultado conhecido. Se um núcleo errar uma conta, o programa
// termina com código 3: é o primeiro sinal de clock alto ou tensão baixa demais, antes de o PC travar.
// Fica rodando até ser encerrado. Usado por dados/cpu/cpu.py, sem Qt.
//
//   carga-cpu normal    a mesma conta do "stress --cpu", que o bc250-detect e o Control Center usam: raiz de números
//                       sorteados, um processo por processador. A diferença é que aqui o resultado é conferido.
//   carga-cpu maxima    contas vetoriais (AVX2 e FMA) que mantêm as unidades de cálculo cheias. Esquenta mais que jogos.
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <immintrin.h>
#include <sched.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

static uint64_t juntar(uint64_t h, uint64_t b)
{
    h = (h ^ b) * 1099511628211ULL;
    return h ^ (h >> 29);
}

__attribute__((noinline)) static uint64_t normal()
{
    srand(250);
    double soma = 0;
    uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < 2000000; ++i) {
        const int r = rand();
        soma += std::sqrt(double(r));
        h ^= uint64_t(r) << (i & 31);
    }
    uint64_t b;
    std::memcpy(&b, &soma, sizeof b);
    return juntar(h, b);
}

// 16 KB por processador: cabe no cache mais próximo mesmo com dois processadores por núcleo, e a conta não espera a memória.
constexpr int TAMANHO = 2048;
alignas(64) static double dados[TAMANHO];

__attribute__((noinline, target("avx2,fma"))) static uint64_t maxima()
{
    for (int i = 0; i < TAMANHO; ++i) dados[i] = 0.5 + double((i * 7919) % 1024) / 4096;
    __m256d a[10];
    for (int k = 0; k < 10; ++k) a[k] = _mm256_set1_pd(1.0 + k / 16.0);
    const __m256d m = _mm256_set1_pd(0.499);
    __m256i s = _mm256_set1_epi32(250), t = _mm256_set1_epi32(1865);
    for (int volta = 0; volta < 60000; ++volta) {
        for (int i = 0; i < TAMANHO; i += 40) {
            const double *d = dados + (i + 40 <= TAMANHO ? i : TAMANHO - 40);
            // a = a * 0,499 + dado: fica sempre entre 0,5 e 2, sem estourar nem virar zero.
#define CONTA(k) a[k] = _mm256_fmadd_pd(a[k], m, _mm256_loadu_pd(d + 4 * k))
            CONTA(0); CONTA(1); CONTA(2); CONTA(3); CONTA(4); CONTA(5); CONTA(6); CONTA(7); CONTA(8); CONTA(9);
#undef CONTA
            s = _mm256_add_epi32(s, _mm256_castpd_si256(a[3]));        // inteiros junto, nas unidades que sobram
            t = _mm256_xor_si256(_mm256_add_epi64(t, t), _mm256_castpd_si256(a[7]));
        }
        _mm256_store_pd(dados + (volta * 4) % TAMANHO, _mm256_mul_pd(a[volta % 10], _mm256_set1_pd(0.5)));
    }
    alignas(32) uint64_t v[4];
    uint64_t h = 1469598103934665603ULL;
    for (const __m256d &x : a) { _mm256_store_pd(reinterpret_cast<double *>(v), x); for (const uint64_t b : v) h = juntar(h, b); }
    _mm256_store_si256(reinterpret_cast<__m256i *>(v), _mm256_add_epi64(s, t));
    for (const uint64_t b : v) h = juntar(h, b);
    return h;
}

int main(int n, char **v)
{
    const bool forte = n > 1 && !std::strcmp(v[1], "maxima") && __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma");
    uint64_t (*const conta)() = forte ? maxima : normal;
    // A referência também é feita por um processador que pode errar: só vale se sair igual três vezes.
    const uint64_t certo = conta();
    if (conta() != certo || conta() != certo) return 3;
    if (n > 2 && !std::strcmp(v[2], "conferir")) { std::printf("%016llx\n", static_cast<unsigned long long>(certo)); return 0; }

    // Uma conta presa em cada processador: nenhum núcleo descansa, e o sistema não passa o trabalho de um para outro.
    std::vector<int> onde;
    cpu_set_t pode;
    if (sched_getaffinity(0, sizeof pode, &pode) == 0)
        for (int i = 0; i < CPU_SETSIZE; ++i) if (CPU_ISSET(i, &pode)) onde.push_back(i);
    if (onde.empty()) onde.assign(size_t(std::max(1L, sysconf(_SC_NPROCESSORS_ONLN))), -1);
    const pid_t pai = getpid();
    std::vector<pid_t> filhos;
    for (const int cpu : onde) {
        const pid_t p = fork();
        if (p < 0) break;
        if (p > 0) { filhos.push_back(p); continue; }
        prctl(PR_SET_PDEATHSIG, SIGKILL);         // encerrar o programa encerra todos
        if (getppid() != pai) _exit(0);
        if (cpu >= 0) { cpu_set_t c; CPU_ZERO(&c); CPU_SET(cpu, &c); sched_setaffinity(0, sizeof c, &c); }
        for (;;) if (conta() != certo) _exit(3);
    }
    // Nenhum deles termina sozinho: se um parou, errou uma conta ou foi derrubado.
    wait(nullptr);
    for (const pid_t p : filhos) kill(p, SIGKILL);
    return 3;
}
