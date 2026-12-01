# Mischief Makers para New Nintendo 3DS

Port nativo do **Mischief Makers (N64, versão americana 1.1)** para o **New Nintendo 3DS**, feito com recompilação estática ([N64: Recompiled](https://github.com/N64Recomp/N64Recomp)) e o runtime [rt64-3ds](https://github.com/oneup03/rt64-3ds). Não é emulação: o código do jogo foi traduzido para ARM e roda direto no console.

> **A ROM não está incluída.** Você precisa da sua própria cópia do cartucho.

### [Baixe aqui](https://github.com/leonzordhue/N64-3DS-Ports/releases?q=mischief)

## Situação atual (beta)

* Testado do boot até a fase 1 no console. No Azahar, 60 fps estáveis e som sem cortes.
* Imagem em 4:3, sem bordas.
* Save na EEPROM, gravado no cartão SD.
* Fases depois da 1 ainda não foram testadas uma a uma. Se travar em algum lugar, abra uma issue dizendo a fase.

## O que você precisa

1. **New Nintendo 3DS / New 2DS XL.** O 3DS antigo não tem CPU suficiente.
2. **Custom firmware** ([Luma3DS](https://github.com/LumaTeam/Luma3DS)). Guia: **https://3ds.hacks.guide/pt_BR/**
3. A ROM **Mischief Makers (USA) (Rev 1)**, formato `.z64` (big-endian), SHA-256
   `e00ab74c3dee79efaafe8e10f2a6b67784d7327ab588d8ef90ad8945427da627`. A versão 1.0 (Rev 0) **não** funciona.

## Instalação

1. Coloque a ROM em `sdmc:/3ds/MischiefMakers/mischiefmakers.z64` (crie a pasta e renomeie o arquivo).
2. Escolha um:
   * **`.cia`**: copie para o SD e instale pelo **FBI**. O jogo aparece no menu HOME.
   * **`.3dsx`**: copie para `sdmc:/3ds/` e abra pelo **Homebrew Launcher**.
3. Abra o jogo. Sem ROM, ou com a ROM errada, a tela de baixo diz o que falta.

## Controles

| 3DS | N64 | No jogo |
|---|---|---|
| Circle Pad | Analógico | Andar |
| D-pad | D-pad | Andar |
| A | A | Pular |
| B | B | Agarrar / sacudir |
| X / Y / C-Stick | Botões C | Boost |
| L / R | L / R | Passar diálogo |
| ZL / ZR | Z | Z |
| START | START | Pausa |
| SELECT | — | Menu de configurações do port (segure 1 s: print da tela) |
| HOME | — | Pergunta se quer sair (X sai, B volta) |

## Problemas conhecidos

* Nenhum confirmado na v0.6. A v0.6 corrigiu as linhas amarelas na sala do professor, a linha escura no horizonte (modo cópia do RDP agora sem filtro) e a faixa no topo da tela durante os logos (rascunho de paleta que a TV escondia).

## Compilando

Não precisa compilar para jogar. Para compilar a partir do código, veja [BUILDING.md](BUILDING.md). Exige a sua ROM.

## Créditos

* [trouble-makers-pc-recomp](https://github.com/ThiagoLira/trouble-makers-pc-recomp) (ThiagoLira): recompilação do Mischief Makers para PC (símbolos, configuração e patches de runtime usados aqui).
* [N64Recomp](https://github.com/N64Recomp/N64Recomp) e [N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime).
* [rt64-3ds](https://github.com/oneup03/rt64-3ds) e [BanjoRecomp3D](https://github.com/oneup03/BanjoRecomp3D) (oneup03): runtime e renderizador para 3DS.
* [devkitPro](https://devkitpro.org/) / libctru.

Mischief Makers é marca da Nintendo, Enix e Treasure. Projeto de fãs, sem fins lucrativos e sem ligação com essas empresas. Licença: GPL-3.0 (ver [COPYING](../COPYING)).
