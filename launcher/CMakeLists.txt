cmake_minimum_required(VERSION 3.21)
project(cronos-launcher VERSION 1.6.1 LANGUAGES CXX)

# O nome do sistema fica SÓ aqui. Para trocar: cmake -DNOME_SISTEMA="Outro Nome" ...
set(NOME_SISTEMA "CronOS" CACHE STRING "Nome mostrado na interface")
# De onde vêm as versões novas do launcher (Releases do GitHub).
set(REPOSITORIO "vitao4k/CronOS-Linux" CACHE STRING "Dono/projeto no GitHub")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core DBus Gui Network Qml Quick Svg)
find_package(SDL2 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb xcb-aux xcb-keysyms xcb-xtest)
pkg_check_modules(VTERM REQUIRED IMPORTED_TARGET vterm)
pkg_check_modules(ARQUIVO REQUIRED IMPORTED_TARGET libarchive)
qt_standard_project_setup()

# Lógica separada da interface, para poder ser testada sozinha.
qt_add_library(cronos_nucleo STATIC
  src/ajustes.h src/ajustes.cpp src/ajudante.cpp src/opcoessteam.cpp src/steamleve.cpp src/visualc.cpp
  src/ampliador.h src/ampliador.cpp src/anticheat.h src/anticheat.cpp
  src/aplicativos.h src/aplicativos.cpp
  src/armazenamento.h src/armazenamento.cpp
  src/arquivos.h src/arquivos.cpp
  src/arte.h src/arte.cpp
  src/atalhos.h src/atalhos.cpp
  src/biblioteca.h src/biblioteca.cpp
  src/capas.h src/capas.cpp
  src/conexoes.h src/conexoes.cpp
  src/consumo.h src/consumo.cpp
  src/quadros.h src/quadros.cpp
  src/enxuto.h src/enxuto.cpp
  src/desinstalador.h src/desinstalador.cpp
  src/atualizador.h src/atualizador.cpp src/temperatura.h src/temperatura.cpp
  src/controle.h src/controle.cpp src/cursor.h src/cursor.cpp src/fundos.h src/fundos.cpp
  src/despedida.h src/despedida.cpp
  src/downloads.h src/downloads.cpp
  src/entrada.h src/entrada.cpp
  src/epic.h src/epic.cpp
  src/executor.h src/executor.cpp
  src/glifos.h src/glifos.cpp
  src/volta.h src/volta.cpp src/telas.h src/telas.cpp
  src/gog.h src/gog.cpp
  src/hardware.h src/hardware.cpp
  src/instalar.h src/instalar.cpp
  src/janelas.h src/janelas.cpp
  src/kwin.h src/kwin.cpp
  src/teclas.h src/teclas.cpp
  src/loja.h src/loja.cpp
  src/lojarecomp.h src/lojarecomp.cpp
  src/memoria.h src/memoria.cpp
  src/recomp.h src/recomp.cpp
  src/unidades.h src/unidades.cpp
  src/nvidia.h src/nvidia.cpp
  src/efeitos.h src/efeitos.cpp
  src/contasteam.h src/contasteam.cpp
  src/overclock.h src/overclock.cpp
  src/ponteiro.h src/ponteiro.cpp
  src/processador.h src/processador.cpp
  src/processos.h src/processos.cpp
  src/proton.h src/proton.cpp src/protons.h src/protons.cpp src/otimizacao.h src/otimizacao.cpp
  src/rede.h src/rede.cpp
  src/segredos.h src/segredos.cpp
  src/sistema.h src/sistema.cpp
  src/site.h src/site.cpp
  src/som.h src/som.cpp
  src/steam.h src/steam.cpp
  src/terminal.h src/terminal.cpp
  src/vdf.h src/vdf.cpp
  src/vitrine.h src/vitrine.cpp)
# Teste de clock da CPU da BC-250: roda com sudo, então é copiado para uma pasta comum na hora de usar.
file(GLOB BIBLIOTECA_CPU RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS dados/cpu/bc250_smu/*)
qt_add_resources(cronos_nucleo cpu PREFIX /cpu BASE dados/cpu FILES dados/cpu/cpu.py ${BIBLIOTECA_CPU})
qt_add_resources(cronos_nucleo gpu PREFIX /gpu BASE dados/gpu FILES dados/gpu/tensao.py)
qt_add_resources(cronos_nucleo cu PREFIX /cu BASE dados/cu FILES dados/cu/cu.py dados/cu/registros.py)
qt_add_resources(cronos_nucleo servico PREFIX /servico BASE dados/servico FILES dados/servico/ajudante.py dados/servico/jogo.py dados/servico/temperatura.py dados/servico/sistema.py dados/servico/versoes-bc250.txt dados/servico/papel.jpg dados/servico/papel.js dados/servico/abertura.py dados/servico/abertura-720.xz dados/servico/abertura-1080.xz dados/servico/abertura-1440.xz dados/servico/abertura-2160.xz dados/servico/instalar.sh)
qt_add_resources(cronos_nucleo steam PREFIX /steam BASE dados/steam FILES dados/steam/jogo)
qt_add_resources(cronos_nucleo swap PREFIX /swap BASE dados/swap FILES dados/swap/swap.sh)
file(GLOB SONS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS dados/sons/*.wav)
qt_add_resources(cronos_nucleo sons PREFIX /sons BASE dados/sons FILES ${SONS})
target_include_directories(cronos_nucleo PUBLIC src)
target_compile_definitions(cronos_nucleo PUBLIC
  REPOSITORIO="${REPOSITORIO}" NOME_SISTEMA="${NOME_SISTEMA}" VERSAO_SISTEMA="${PROJECT_VERSION}")
target_compile_options(cronos_nucleo PRIVATE -Wall -Wextra)
target_link_libraries(cronos_nucleo PUBLIC Qt6::Core Qt6::DBus Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::Svg SDL2::SDL2 PkgConfig::XCB PkgConfig::VTERM PkgConfig::ARQUIVO util)

qt_add_executable(cronos-launcher src/main.cpp)
set(ARQUIVOS_QML
  qml/Main.qml qml/App.qml qml/TelaAbrindo.qml qml/PainelRapido.qml qml/PainelRegistro.qml
  qml/Tema.qml qml/Glifo.qml qml/Contorno.qml qml/Botao.qml
  qml/OpcoesEnergia.qml qml/CaixaEnergia.qml qml/AvisoCalor.qml qml/CaixaCalor.qml qml/Medidor.qml qml/JanelaMedidor.qml qml/BotaoFechar.qml qml/PainelInstalar.qml qml/FundoVivo.qml qml/Chip.qml qml/Tecla.qml qml/CartaoInicio.qml qml/CartaoJogo.qml qml/CartaoApp.qml
  qml/FundoHeroi.qml qml/BarraSuperior.qml qml/Rodape.qml qml/PaginaInicio.qml qml/PaginaBiblioteca.qml
  qml/PaginaApps.qml qml/PaginaLoja.qml qml/PaginaColecao.qml qml/PaginaTerminal.qml qml/PaginaAjustes.qml qml/LinhaAjuste.qml qml/PainelSensores.qml qml/PainelConsumo.qml qml/Girando.qml qml/SeloNovo.qml qml/Abertura.qml qml/Avatar.qml qml/PainelArmazenamento.qml qml/DialogoOverclock.qml qml/DialogoTela.qml qml/CartaoLoja.qml qml/CampoBusca.qml
  qml/PainelJogoLoja.qml qml/PainelDownloads.qml qml/PainelConta.qml qml/SeletorCapa.qml qml/FormExecutavel.qml qml/NavegadorArquivos.qml qml/TecladoVirtual.qml qml/TecladoFlutuante.qml
  qml/MenuOpcoes.qml qml/PainelDetalhes.qml qml/Aviso.qml qml/FaixaAjuste.qml qml/Teclas.js)
# Os arquivos ficam na raiz do módulo, junto do qmldir (senão o Tema não é visto como singleton).
foreach(arq ${ARQUIVOS_QML})
  get_filename_component(nome ${arq} NAME)
  set_source_files_properties(${arq} PROPERTIES QT_RESOURCE_ALIAS ${nome})
endforeach()
set_source_files_properties(qml/Tema.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(cronos-launcher
  URI CronOS
  VERSION 1.0
  RESOURCE_PREFIX /qt/qml
  QML_FILES ${ARQUIVOS_QML})
qt_add_resources(cronos-launcher marcas PREFIX /marcas BASE dados/marcas
  FILES dados/marcas/steam.svg dados/marcas/epicgames.svg dados/marcas/gogdotcom.svg dados/marcas/recomplauncher.svg)
target_link_libraries(cronos-launcher PRIVATE cronos_nucleo)

install(TARGETS cronos-launcher RUNTIME DESTINATION bin)
install(FILES dados/cronos-launcher.desktop DESTINATION share/applications)
install(FILES dados/cronos-launcher.svg DESTINATION share/icons/hicolor/scalable/apps)
install(PROGRAMS dados/cronos-sessao DESTINATION bin)
install(FILES dados/cronos.desktop DESTINATION share/wayland-sessions)
install(DIRECTORY dados/fontes DESTINATION share/cronos-launcher)
# Fora de bin/, para o empacotador do AppImage não ligá-lo ao Qt que vai junto: ele usa o Qt do sistema.
add_executable(abrir-login src/entrar.cpp)
target_link_libraries(abrir-login PRIVATE Qt6::Gui Qt6::Qml xcb)
set_target_properties(abrir-login PROPERTIES INSTALL_RPATH "")
install(TARGETS abrir-login RUNTIME DESTINATION share/cronos-launcher)
install(FILES dados/entrar.qml dados/site.qml dados/TecladoPagina.qml DESTINATION share/cronos-launcher)
find_package(Threads REQUIRED)
add_executable(carga-cpu src/carga.cpp)
target_compile_options(carga-cpu PRIVATE -O2)
target_link_options(carga-cpu PRIVATE -static-libstdc++ -static-libgcc)
set_target_properties(carga-cpu PROPERTIES INSTALL_RPATH "")
install(TARGETS carga-cpu RUNTIME DESTINATION share/cronos-launcher)
include(CheckIncludeFileCXX)
check_include_file_cxx("GLES3/gl31.h" TEM_GLES31)
if(NOT TEM_GLES31)
  message(FATAL_ERROR "Falta GLES3/gl31.h. Arch: libglvnd. Debian/Ubuntu: libgles-dev e libegl-dev. Fedora: libglvnd-devel.")
endif()
add_executable(carga-gpu src/cargagpu.cpp)
target_link_libraries(carga-gpu PRIVATE ${CMAKE_DL_LIBS})
target_link_options(carga-gpu PRIVATE -static-libstdc++ -static-libgcc)
set_target_properties(carga-gpu PROPERTIES INSTALL_RPATH "")
install(TARGETS carga-gpu RUNTIME DESTINATION share/cronos-launcher)
# legendary e gogdl junto do launcher (usado pelo AppImage). Em um pacote de distro, deixe vazio e dependa deles.
set(PASTA_FERRAMENTAS "" CACHE PATH "Pasta com os executáveis legendary e gogdl")
if(PASTA_FERRAMENTAS)
  install(PROGRAMS "${PASTA_FERRAMENTAS}/legendary" "${PASTA_FERRAMENTAS}/gogdl" DESTINATION share/cronos-launcher/ferramentas)
endif()

option(TESTES "Compilar os testes automáticos" OFF)
if(TESTES)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  enable_testing()
  qt_add_executable(testes-cronos testes/testes.cpp)
  target_link_libraries(testes-cronos PRIVATE cronos_nucleo Qt6::Test)
  target_compile_definitions(testes-cronos PRIVATE PASTA_FONTE="${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME cronos COMMAND testes-cronos)
endif()
option(ENSAIOS "Compilar as ferramentas dos ensaios em máquina virtual" OFF)
if(ENSAIOS)
  qt_add_executable(digita testes/digita.cpp)
  target_link_libraries(digita PRIVATE cronos_nucleo Qt6::Quick)
endif()
