#pragma once
#include <QElapsedTimer>
#include <QString>

// Mouse e teclado virtuais do kernel (/dev/uinput). No desktop Wayland, mover o ponteiro pelo X11 não move o que
// aparece na tela; um mouse de verdade, mesmo virtual, move. Precisa de permissão, que as regras da
// Steam já dão ao usuário. Sem ela, o launcher continua usando o X11.
class Ponteiro {
public:
    ~Ponteiro();
    bool abrir();
    bool pronto() const { return m_fd >= 0; }
    void mover(int dx, int dy);
    void botao(int botaoX11, bool apertado);   // 1 esquerdo, 3 direito, 4 e 5 rolagem, 8 e 9 laterais
    bool negado() const { return m_tentou && m_fd < 0; }        // o sistema não deixou criar o mouse
    static QString nome();
    // Teclado: o sistema leva um instante para notar um novo, por isso é criado antes de ser preciso.
    bool abrirTeclado();
    void tecla(int codigoX11, bool aperta);
    int faltaParaTeclas() const;       // milissegundos até o sistema notar o teclado novo
    static constexpr int SHIFT = 50, ALTGR = 108;      // códigos do X11
private:
    static void enviar(int fd, int tipo, int codigo, int valor);
    static int criar(bool teclado);
    int m_fd = -1, m_teclas = -1;
    QElapsedTimer m_desdeTeclas;
    bool m_tentou = false, m_tentouTeclas = false;
};
