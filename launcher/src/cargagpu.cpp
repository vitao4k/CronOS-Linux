// carga-gpu SEGUNDOS: ocupa a placa de vídeo inteira com contas de resultado conhecido e confere cada uma.
// Uma unidade (CU) com defeito erra a conta, ou trava a placa. Usado pelo teste das unidades da BC-250.
// Saída: 0 = tudo certo; 2 = conta errada; 3 = a placa travou e foi reiniciada; 4 = não deu para testar.
// Não abre janela e só depende do driver que já está no sistema (EGL + OpenGL ES 3.1).
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <map>
#include <string>
#include <vector>

using Relogio = std::chrono::steady_clock;
static double agora() { return std::chrono::duration<double>(Relogio::now().time_since_epoch()).count(); }

#define FUNCOES(F) F(PFNGLCREATESHADERPROC, glCreateShader) F(PFNGLSHADERSOURCEPROC, glShaderSource) F(PFNGLCOMPILESHADERPROC, glCompileShader) \
    F(PFNGLGETSHADERIVPROC, glGetShaderiv) F(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) F(PFNGLCREATEPROGRAMPROC, glCreateProgram) F(PFNGLATTACHSHADERPROC, glAttachShader) \
    F(PFNGLLINKPROGRAMPROC, glLinkProgram) F(PFNGLGETPROGRAMIVPROC, glGetProgramiv) F(PFNGLUSEPROGRAMPROC, glUseProgram) F(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    F(PFNGLUNIFORM1UIPROC, glUniform1ui) F(PFNGLGENBUFFERSPROC, glGenBuffers) F(PFNGLBINDBUFFERBASEPROC, glBindBufferBase) F(PFNGLBUFFERDATAPROC, glBufferData) \
    F(PFNGLDISPATCHCOMPUTEPROC, glDispatchCompute) F(PFNGLMEMORYBARRIERPROC, glMemoryBarrier) F(PFNGLMAPBUFFERRANGEPROC, glMapBufferRange) F(PFNGLUNMAPBUFFERPROC, glUnmapBuffer) \
    F(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) F(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) F(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) F(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
    F(PFNGLGENTEXTURESPROC, glGenTextures) F(PFNGLBINDTEXTUREPROC, glBindTexture) F(PFNGLTEXSTORAGE2DPROC, glTexStorage2D) F(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) \
    F(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) F(PFNGLVIEWPORTPROC, glViewport) F(PFNGLDRAWARRAYSPROC, glDrawArrays) F(PFNGLREADPIXELSPROC, glReadPixels) \
    F(PFNGLFINISHPROC, glFinish) F(PFNGLGETERRORPROC, glGetError) F(PFNGLGETSTRINGPROC, glGetString)
#define DECLARAR(T, n) static T n##_;
FUNCOES(DECLARAR)
static GLenum(GL_APIENTRY *estadoReinicio)() = nullptr;

// A mesma conta nos dois sombreadores e aqui. Os inteiros têm resposta exata; os reais precisam só ser iguais entre si.
static const char *CONTA = R"(#version 310 es
precision highp float; precision highp int;
uniform uint voltas; uniform uint rodada;
uvec2 conta(uint s) {
    uint a = s * 2654435761u + rodada * 40503u + 1u;
    vec4 f = vec4(float(s) * 0.013 + 1.0, float(s) * 0.007 + 0.3, 0.7, 1.3);
    for (uint i = 0u; i < voltas; ++i) {
        a ^= a << 13; a ^= a >> 17; a ^= a << 5; a = a * 1664525u + 1013904223u;
        f = fract(f.yzwx * 1.6180339 + f * f.wxyz + float(a & 1023u) * 0.0009765625) + 0.25;
    }
    return uvec2(a, floatBitsToUint(f.x + f.y) ^ floatBitsToUint(f.z * f.w));
}
)";
static const char *CALCULO = R"(layout(local_size_x = 64) in;
layout(std430, binding = 0) writeonly buffer S { uvec2 r[]; };
void main() { r[gl_GlobalInvocationID.x] = conta(gl_LocalInvocationID.x); }
)";
static const char *PIXEL = R"(layout(location = 0) out uvec2 cor;
void main() { uvec2 p = uvec2(gl_FragCoord.xy) % 8u; cor = conta(p.y * 8u + p.x); }
)";
static const char *VERTICE = "#version 310 es\nvoid main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }\n";

static unsigned inteiro(unsigned s, unsigned voltas, unsigned rodada)
{
    unsigned a = s * 2654435761u + rodada * 40503u + 1u;
    for (unsigned i = 0; i < voltas; ++i) { a ^= a << 13; a ^= a >> 17; a ^= a << 5; a = a * 1664525u + 1013904223u; }
    return a;
}

static GLuint sombreador(GLenum tipo, const std::string &t)
{
    const GLuint s = glCreateShader_(tipo);
    const char *c = t.c_str();
    glShaderSource_(s, 1, &c, nullptr);
    glCompileShader_(s);
    GLint ok = 0;
    glGetShaderiv_(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char e[600] = {}; glGetShaderInfoLog_(s, sizeof e, nullptr, e); std::fprintf(stderr, "sombreador: %s\n", e); return 0; }
    return s;
}

static GLuint programa(std::initializer_list<GLuint> l)
{
    const GLuint p = glCreateProgram_();
    for (GLuint s : l) { if (!s) return 0; glAttachShader_(p, s); }
    glLinkProgram_(p);
    GLint ok = 0;
    glGetProgramiv_(p, GL_LINK_STATUS, &ok);
    return ok ? p : 0;
}

static int falha(const char *m) { std::fprintf(stderr, "%s\n", m); return 4; }

int main(int argc, char **argv)
{
    const double segundos = argc > 1 ? std::atof(argv[1]) : 10;
    void *egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (!egl) return falha("sem EGL");
    auto pega = [&](auto &f, const char *n) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(dlsym(egl, n)); return f != nullptr; };
    PFNEGLGETPROCADDRESSPROC procurar; PFNEGLINITIALIZEPROC iniciar; PFNEGLBINDAPIPROC api; PFNEGLCREATECONTEXTPROC criar; PFNEGLMAKECURRENTPROC usar; PFNEGLCHOOSECONFIGPROC escolher;
    if (!pega(procurar, "eglGetProcAddress") || !pega(iniciar, "eglInitialize") || !pega(api, "eglBindAPI") || !pega(criar, "eglCreateContext") || !pega(usar, "eglMakeCurrent") || !pega(escolher, "eglChooseConfig")) return falha("EGL incompleto");
    const auto tela = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(procurar("eglGetPlatformDisplayEXT"));
    if (!tela) return falha("EGL sem modo sem janela");
    EGLDisplay d = tela(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (d == EGL_NO_DISPLAY || !iniciar(d, nullptr, nullptr) || !api(EGL_OPENGL_ES_API)) return falha("a placa de vídeo não abriu");
    EGLConfig conf = nullptr;
    EGLint n = 0;
    const EGLint pede[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE};
    escolher(d, pede, &conf, 1, &n);
    // Com aviso de reinício, um travamento vira resposta em vez de fechar o programa.
    const EGLint comAviso[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_CONTEXT_OPENGL_ROBUST_ACCESS_EXT, EGL_TRUE, EGL_CONTEXT_OPENGL_RESET_NOTIFICATION_STRATEGY_EXT, EGL_LOSE_CONTEXT_ON_RESET_EXT, EGL_NONE};
    const EGLint simples[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE};
    EGLContext c = criar(d, n ? conf : nullptr, EGL_NO_CONTEXT, comAviso);
    if (c == EGL_NO_CONTEXT) c = criar(d, n ? conf : nullptr, EGL_NO_CONTEXT, simples);
    if (c == EGL_NO_CONTEXT || !usar(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c)) return falha("OpenGL ES 3.1 não disponível");
#define CARREGAR(T, f) if (!(f##_ = reinterpret_cast<T>(procurar(#f)))) return falha("falta " #f);
    FUNCOES(CARREGAR)
    estadoReinicio = reinterpret_cast<GLenum(GL_APIENTRY *)()>(procurar("glGetGraphicsResetStatusEXT"));
    const char *nome = reinterpret_cast<const char *>(glGetString_(GL_RENDERER));
    std::printf("PLACA %s\n", nome ? nome : "?");
    if (nome && (std::strstr(nome, "llvmpipe") || std::strstr(nome, "softpipe")) && !std::getenv("CRONOS_GPU_TESTE")) return falha("a placa de vídeo não está em uso: só há desenho pela CPU");

    const GLuint calculo = programa({sombreador(GL_COMPUTE_SHADER, std::string(CONTA) + CALCULO)});
    const GLuint desenho = programa({sombreador(GL_VERTEX_SHADER, VERTICE), sombreador(GL_FRAGMENT_SHADER, std::string(CONTA) + PIXEL)});
    if (!calculo || !desenho) return falha("a placa recusou o programa do teste");
    const bool pequeno = std::getenv("CRONOS_GPU_TESTE");
    const unsigned grupos = pequeno ? 256 : 8192, lado = pequeno ? 128 : 1024;     // muito mais do que as 40 unidades atendem de uma vez
    GLuint memoria = 0, vao = 0, textura = 0, quadro = 0;
    glGenBuffers_(1, &memoria);
    glBindBufferBase_(GL_SHADER_STORAGE_BUFFER, 0, memoria);
    glBufferData_(GL_SHADER_STORAGE_BUFFER, GLsizeiptr(grupos) * 64 * 8, nullptr, GL_DYNAMIC_READ);
    glGenVertexArrays_(1, &vao);
    glBindVertexArray_(vao);
    glGenTextures_(1, &textura);
    glBindTexture_(GL_TEXTURE_2D, textura);
    glTexStorage2D_(GL_TEXTURE_2D, 1, GL_RG32UI, GLsizei(lado), GLsizei(lado));
    glGenFramebuffers_(1, &quadro);
    glBindFramebuffer_(GL_FRAMEBUFFER, quadro);
    glFramebufferTexture2D_(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textura, 0);
    if (glCheckFramebufferStatus_(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return falha("a placa recusou o desenho do teste");
    glViewport_(0, 0, GLsizei(lado), GLsizei(lado));

    // Cada pedido dura perto de um décimo de segundo: bem abaixo do limite em que o driver acha que a placa travou.
    unsigned voltas = 200, rodada = 0;
    std::vector<unsigned> pixels(size_t(lado) * lado * 4);
    unsigned long long erradas = 0;
    double calculado = 0, calculando = 0;      // só o tempo da placa no cálculo: é o que mede a velocidade dela
    const double inicio = agora();
    double ultimo = inicio;
    const char *defeito = pequeno ? std::getenv("CRONOS_GPU_ERRO") : nullptr;      // só para testar o próprio teste
    auto conferir = [&](auto valorCru, size_t blocos) {
        std::array<unsigned, 2> v{};
        auto valor = [&](size_t b, unsigned p) { const unsigned *x = valorCru(b, p); v = {x[0], x[1]}; if (defeito && b == 7 && p == 5 && rodada > 5) v[*defeito == 'r'] ^= 1u << 9; return v; };
        // valor(bloco, posição) -> { inteiro, real }
        for (unsigned p = 0; p < 64; ++p) {
            const unsigned certo = inteiro(p, voltas, rodada);
            std::map<unsigned, size_t> votos;
            for (size_t b = 0; b < blocos; ++b) ++votos[valor(b, p)[1]];
            unsigned real = 0;
            size_t mais = 0;
            for (const auto &[v, q] : votos) if (q > mais) { mais = q; real = v; }
            for (size_t b = 0; b < blocos; ++b) if (valor(b, p)[0] != certo || valor(b, p)[1] != real) ++erradas;
        }
    };
    while (agora() - inicio < segundos) {
        ++rodada;
        const bool figura = rodada % 4 == 0;
        const GLuint prog = figura ? desenho : calculo;
        glUseProgram_(prog);
        glUniform1ui_(glGetUniformLocation_(prog, "voltas"), voltas);
        glUniform1ui_(glGetUniformLocation_(prog, "rodada"), rodada);
        const double t0 = agora();
        if (figura) {
            glDrawArrays_(GL_TRIANGLES, 0, 3);
            glReadPixels_(0, 0, GLsizei(lado), GLsizei(lado), GL_RGBA_INTEGER, GL_UNSIGNED_INT, pixels.data());
        } else {
            glDispatchCompute_(grupos, 1, 1);
            glMemoryBarrier_(GL_BUFFER_UPDATE_BARRIER_BIT);
            glFinish_();
        }
        const double levou = agora() - t0;
        // No começo, o clock ainda está subindo e os pedidos são pequenos.
        if (!figura && (levou > 0.04 || pequeno) && agora() - inicio > std::min(3.0, segundos / 3)) { calculado += double(grupos) * 64 * voltas; calculando += levou; }
        if ((estadoReinicio && estadoReinicio() != GL_NO_ERROR) || levou > 8) { std::printf("TRAVOU %u\n", rodada); return 3; }
        if (figura) {
            const size_t blocos = lado / 8;
            conferir([&](size_t b, unsigned p) { return &pixels[(((b / blocos) * 8 + p / 8) * lado + (b % blocos) * 8 + p % 8) * 4]; }, blocos * blocos);
        } else {
            const auto *r = static_cast<const unsigned *>(glMapBufferRange_(GL_SHADER_STORAGE_BUFFER, 0, GLsizeiptr(grupos) * 64 * 8, GL_MAP_READ_BIT));
            if (!r) { std::printf("TRAVOU %u\n", rodada); return 3; }
            conferir([&](size_t b, unsigned p) { return r + (b * 64 + p) * 2; }, grupos);
            glUnmapBuffer_(GL_SHADER_STORAGE_BUFFER);
        }
        if (const GLenum e = glGetError_(); e != GL_NO_ERROR) { std::printf("TRAVOU erro %x\n", e); return 3; }
        if (erradas) { std::printf("ERRADAS %llu na rodada %u\n", erradas, rodada); return 2; }
        if (!figura && levou < 0.07 && voltas < 4000000) voltas += voltas / 4 + 1;
        else if (levou > 0.16 && voltas > 60) voltas -= voltas / 5;
        if (agora() - ultimo > 1) { ultimo = agora(); std::printf("OK %d\n", int(ultimo - inicio)); std::fflush(stdout); }
    }
    std::printf("VAZAO %.0f\n", calculando > 0 ? calculado / calculando / 1e6 : 0);
    return 0;
}
