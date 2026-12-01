# Mischief Makers (N64, USA 1.1), Nintendo 3DS. [Claude] 30/11/2026, no molde do Turok 2 (t2-3ds) e do s2-3ds.
#
#   cmake -S platform/3ds -B build-3ds -G Ninja -DCMAKE_TOOLCHAIN_FILE=<rt64-3ds>/cmake/devkitARM-3ds.cmake
#
# MM_ROOT (~/mm-3ds/m3ds): RecompiledFuncs/ (N64Recomp do 3DS + troublemakers.3ds.toml, ver scripts/fase2_gerar_3ds.sh)
# e rsp/aspMain_rsp.cpp; lib = copia de BanjoRecomp3D/lib (rt64-3ds + N64ModernRuntime com os nmr-patches).
cmake_minimum_required(VERSION 3.20)
project(MischiefMakers3DS LANGUAGES C CXX ASM)

set(MM_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
set(RT64_3DS_DIR "${MM_ROOT}/lib/rt64-3ds" CACHE PATH "rt64-3ds checkout")
set(RT64_3DS_NMR_DIR "${MM_ROOT}/lib/N64ModernRuntime" CACHE PATH "N64ModernRuntime com os patches do 3DS")
set(RT64_3DS_STATIC_MODS OFF)
# Sem mods e sem TLB (o MM roda direto em KSEG0). O jogo nao usa Expansion Pak: 4 MB, como no N64.
add_compile_definitions(RECOMP_NO_MODS=1 RECOMP_OS_MEM_SIZE=0x400000)
add_subdirectory("${RT64_3DS_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/rt64-3ds")
option(MM_TRACE "ultramodern debug_printf no stderr" OFF)
if(MM_TRACE AND TARGET ultramodern)
    target_compile_definitions(ultramodern PRIVATE ULTRAMODERN_TRACE)
endif()
# Eventos SP/DP e filas DP/audio no log (scripts/patch_trace_eventos.py).
option(MM_EVENT_TRACE "rastreio de eventos SP/DP do MM no stderr" OFF)
if(MM_EVENT_TRACE AND TARGET ultramodern)
    target_compile_definitions(ultramodern PRIVATE MM_EVENT_TRACE)
endif()

file(GLOB FUNC_SOURCES CONFIGURE_DEPENDS "${MM_ROOT}/RecompiledFuncs/funcs_*.c")
add_library(RecompiledFuncs STATIC ${FUNC_SOURCES} "${MM_ROOT}/RecompiledFuncs/lookup.cpp")
target_include_directories(RecompiledFuncs PRIVATE
    "${MM_ROOT}/RecompiledFuncs" "${CMAKE_CURRENT_LIST_DIR}" "${RT64_3DS_DIR}/include"
    "${RT64_3DS_NMR_DIR}/N64Recomp/include" "${RT64_3DS_NMR_DIR}/ultramodern/include" "${RT64_3DS_NMR_DIR}/librecomp/include")
target_compile_options(RecompiledFuncs PRIVATE
    -O2 -fno-strict-aliasing -w -Wno-implicit-function-declaration -Wno-error=implicit-function-declaration)
# trace.h (trace_mode do troublemakers.3ds.toml): checagem de preempcao em toda funcao; com MM_GAME_PROFILE
# tambem o nome da funcao para o perfil do jogo (settings.ini dbg_profile=2). Igual ao BK_GAME_PROFILE do Banjo.
option(MM_GAME_PROFILE "trace.h guarda a funcao do jogo em execucao, para dbg_profile=2" OFF)
if(MM_GAME_PROFILE)
    target_compile_definitions(RecompiledFuncs PRIVATE MM_GAME_PROFILE)
endif()

add_executable(MischiefMakers3DS
    main_3ds.cpp
    mm_3ds.cpp
    "${MM_ROOT}/rsp/aspMain_rsp.cpp"
)
target_include_directories(MischiefMakers3DS PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}" "${MM_ROOT}/RecompiledFuncs" "${RT64_3DS_DIR}/include" "${RT64_3DS_DIR}/src/platform"
    "${RT64_3DS_NMR_DIR}/N64Recomp/include" "${RT64_3DS_NMR_DIR}/thirdparty")
target_compile_options(MischiefMakers3DS PRIVATE -O2 -Wno-unused-parameter)
# O microcodigo de audio roda escalar no ARM11: o arquivo mais quente.
set_source_files_properties("${MM_ROOT}/rsp/aspMain_rsp.cpp" PROPERTIES COMPILE_OPTIONS "-O3;-fno-strict-aliasing;-w")
option(MM_STATE_TRACE "estado do jogo (gGameState, dialogo) ~1x/s no stderr" OFF)
if(MM_STATE_TRACE)
    target_compile_definitions(MischiefMakers3DS PRIVATE MM_STATE_TRACE)
endif()
option(MM_AUDIO_DIFF "audio HLE comparado ao aspMain recompilado (lento)" OFF)
if(MM_AUDIO_DIFF)
    target_compile_definitions(MischiefMakers3DS PRIVATE MM_AUDIO_DIFF)
endif()
target_link_libraries(MischiefMakers3DS PRIVATE
    recomp_3ds rt64_3ds RecompiledFuncs ultramodern librecomp citro3d ctru m)
target_link_options(MischiefMakers3DS PRIVATE "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/MischiefMakers3DS.map")

add_3dsx(MischiefMakers3DS TITLE "Mischief Makers" DESCRIPTION "Mischief Makers Recompiled - New 3DS"
         ICON "${CMAKE_CURRENT_LIST_DIR}/icon.png")

# CIA para instalar no menu HOME (como o Stadium 2): template do rt64-3ds (SystemModeExt 124MB no New 3DS).
# Sem banner proprio: o padrao do rt64-3ds. UNIQUEID livre, diferente dos outros ports.
include("${RT64_3DS_DIR}/cmake/Cia.cmake")
add_cia(MischiefMakers3DS RSF "${RT64_3DS_DIR}/cia/template.rsf" TITLE "Mischief Makers" PRODUCT "MSMK-3DS" UNIQUEID 0xF5D31
        ICON "${CMAKE_CURRENT_LIST_DIR}/icon.png" DESCRIPTION "Mischief Makers Recompiled - New 3DS"
        # Banner: arte original (scripts/gerar_banner.py); jingle do rt64-3ds, como no Stadium 2.
        BANNER_PNG "${CMAKE_CURRENT_LIST_DIR}/cia/banner.png" BANNER_WAV "${RT64_3DS_DIR}/cia/banner.wav")
