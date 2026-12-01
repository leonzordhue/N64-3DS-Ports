# Compilando o Mischief Makers para New 3DS

> Não é preciso compilar para jogar: baixe o `.cia` ou o `.3dsx` nos [releases](https://github.com/leonzordhue/N64-3DS-Ports/releases?q=mischief).
> Compilar exige Linux/WSL e **a sua ROM**. Nenhum código gerado a partir da ROM fica neste repositório.

## O que tem aqui

| Pasta | Conteúdo |
|---|---|
| `source/platform/3ds/` | Ponto de entrada (`main_3ds.cpp`: vídeo, controles, ROM), funções de host do jogo (`mm_3ds.cpp`: AI_LEN, rmon, stubs de widescreen), CMake do port e ícone |
| `tools/toml_3ds.py` | Gera `troublemakers.3ds.toml` a partir do toml de PC (tira os patches de widescreen e redireciona a leitura direta de AI_LEN) |
| `patches/rt64-3ds.diff` | Em cima do `lib/rt64-3ds` do BanjoRecomp3D (commit `c449a78`): microcode F3D (gspFast3D), imagem 4:3, game-profile, cópia de ROM por palavra |
| `patches/N64ModernRuntime.diff` | Em cima do `lib/N64ModernRuntime` do BanjoRecomp3D (commit `cdf5abb`): patches de 3DS e do MM, entre eles a fila de mensagens externas sem duplicatas (o fps caía de 60 a 1 em minutos sem isso) |
| `patches/N64Recomp.diff` | Em cima do `N64Recomp` que esse runtime fixa (`81213c1`) |

## Dependências

* Linux ou WSL2 (Ubuntu 22.04+), `cmake`, `ninja`, `git`, `python3`, `g++`.
* **devkitARM recente** (gcc 14+). Imagem Docker `devkitpro/devkitarm:latest` serve.
* Para o `.cia`: `makerom` e `bannertool`.

## Passos

```bash
mkdir ~/mm-3ds && cd ~/mm-3ds
git clone --recursive https://github.com/oneup03/BanjoRecomp3D.git
git -C BanjoRecomp3D checkout b11010f && git -C BanjoRecomp3D submodule update --init --recursive
git clone --recursive https://github.com/ThiagoLira/trouble-makers-pc-recomp.git pc
git clone https://github.com/leonzordhue/N64-3DS-Ports.git ports
R=ports/mischief-makers

# 1. Árvore do port: lib do BanjoRecomp3D + patches
mkdir m3ds && cp -a BanjoRecomp3D/lib m3ds/lib
(cd m3ds/lib/rt64-3ds && patch -p1 < ../../../$R/patches/rt64-3ds.diff)
(cd m3ds/lib/N64ModernRuntime && patch -p1 < ../../../$R/patches/N64ModernRuntime.diff)
(cd m3ds/lib/N64ModernRuntime/N64Recomp && patch -p1 < ../../../../$R/patches/N64Recomp.diff)
cp -r $R/source/platform m3ds/

# 2. A sua ROM (USA Rev 1, z64)
mkdir -p pc/input && cp /caminho/da/rom.z64 pc/input/troublemakers.us1.z64
echo "e00ab74c3dee79efaafe8e10f2a6b67784d7327ab588d8ef90ad8945427da627  pc/input/troublemakers.us1.z64" | sha256sum -c -

# 3. Recompilador (o do runtime do 3DS) e geração do código
cmake -S m3ds/lib/N64ModernRuntime/N64Recomp -B n64recomp -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C n64recomp N64RecompCLI RSPRecomp
cd pc
python3 ../$R/tools/toml_3ds.py . input/troublemakers.us1.z64
../n64recomp/N64Recomp troublemakers.3ds.toml && mv RecompiledFuncs ../m3ds/
../n64recomp/RSPRecomp aspMain.us1.rsp.toml
mkdir -p ../m3ds/rsp && cp src/rsp/generated/aspMain.cpp ../m3ds/rsp/aspMain_rsp.cpp
cd ../m3ds

# 4. Build (.3dsx)
export DEVKITPRO=/opt/devkitpro DEVKITARM=/opt/devkitpro/devkitARM
cmake -S platform/3ds -B build-3ds -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_TOOLCHAIN_FILE=$PWD/lib/rt64-3ds/cmake/devkitARM-3ds.cmake
ninja -C build-3ds

# 5. .cia (opcional)
cmake -DMAKEROM_EXE=$(which makerom) -DBANNERTOOL_EXE=$(which bannertool) build-3ds
ninja -C build-3ds MischiefMakers3DS_cia
```

O nome do executável do N64Recomp pode ser `N64Recomp` ou `N64RecompCLI`, conforme a versão; use o que a pasta `n64recomp/` tiver.

## Depuração

* `-DMM_GAME_PROFILE=ON` e `dbg_profile=2` no `settings.ini`: perfil por função do jogo no log.
* `-DMM_EVENT_TRACE=ON`: eventos SP/DP no log.
* `AUTOTEST.TXT` ao lado do `settings.ini`: entrada roteirizada (formato em `lib/rt64-3ds/src/platform/autotest.cpp`).
