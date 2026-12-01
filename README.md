# N64 → New 3DS Ports

Jogos de Nintendo 64 rodando **nativos** no **New Nintendo 3DS**, por recompilação estática ([N64: Recompiled](https://github.com/N64Recomp/N64Recomp)) com o runtime [rt64-3ds](https://github.com/oneup03/rt64-3ds). Não é emulação: o código de cada jogo foi traduzido para ARM.

> **Nenhuma ROM está incluída.** Cada port pede a sua própria cópia do cartucho.

## Ports

| Jogo | Pasta | Situação | Download |
|---|---|---|---|
| Pokémon Stadium 2 (USA) | [`pokemon-stadium-2/`](pokemon-stadium-2/) | beta: jogo completo, Transfer Pak e GB Tower | [releases](https://github.com/leonzordhue/N64-3DS-Ports/releases?q=stadium) |
| Mischief Makers (USA 1.1) | [`mischief-makers/`](mischief-makers/) | beta: até a fase 1 testada | [releases](https://github.com/leonzordhue/N64-3DS-Ports/releases?q=mischief) |

Cada pasta tem o seu README (instalação, controles, problemas conhecidos) e o seu BUILDING (como compilar).

## Requisitos gerais

* **New 3DS / New 2DS XL** com custom firmware ([guia](https://3ds.hacks.guide/pt_BR/)). O 3DS antigo não tem CPU suficiente.
* A ROM certa de cada jogo, no formato `.z64`, na pasta que o README do port indica.
* `.cia` (instala pelo FBI, aparece no menu HOME) ou `.3dsx` (Homebrew Launcher).

## Como os ports são feitos

1. O N64Recomp traduz o código MIPS do jogo para C, a partir dos símbolos de um projeto de recompilação para PC.
2. O N64ModernRuntime substitui as bibliotecas do N64 (threads, filas de mensagens, áudio, saves).
3. O rt64-3ds desenha as listas de exibição do jogo na GPU do 3DS (PICA200) e cuida de som, controles e menu HOME.
4. A pasta de cada port guarda só o que é dele: o ponto de entrada do 3DS e os patches em cima dessas bibliotecas.

## Créditos

[N64Recomp / N64ModernRuntime](https://github.com/N64Recomp), [rt64-3ds e BanjoRecomp3D](https://github.com/oneup03) (oneup03), [devkitPro](https://devkitpro.org/), e os projetos de recompilação para PC de cada jogo (citados no README de cada port).

Os jogos são marcas dos seus donos. Projeto de fãs, sem fins lucrativos. Licença: GPL-3.0 ([COPYING](COPYING)).
