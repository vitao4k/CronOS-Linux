.pragma library
// Nomes das ações, iguais para controle e teclado.
function confirma(k) { return k === Qt.Key_Select || k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space }
function volta(k)    { return k === Qt.Key_Back || k === Qt.Key_Escape || k === Qt.Key_Backspace }
function opcoes(k)   { return k === Qt.Key_F2 }    // X
function busca(k)    { return k === Qt.Key_F3 }    // Y
function menu(k)     { return k === Qt.Key_F10 }   // Start
function limitar(v, min, max) { return Math.max(min, Math.min(max, v)) }
