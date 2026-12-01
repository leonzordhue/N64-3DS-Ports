// Incluido pelas funcoes recompiladas (trace_mode no troublemakers.3ds.toml, scripts/toml_3ds.py): TRACE_ENTRY no
// inicio de cada funcao, TRACE_RETURN antes de cada return. Folhas simples ficam sem (trace_skip_simple_leaves).
// Copia do trace.h do BanjoRecomp3D (platform/3ds/trace.h). [Claude] 30/11/2026.
#ifndef MM_TRACE_H
#define MM_TRACE_H

// Checagem de preempcao do rt64-3ds (nmr 0025): um evento externo pendente (retraco de VI, fim de tarefa) e
// entregue aqui e troca para a thread do jogo de maior prioridade acordada, como a interrupcao do console faria.
// Sem isso um trecho longo de logica segura a thread de audio ate a proxima fila de mensagens.
#include "rt64_3ds_preempt.h"
#define TRACE_PREEMPT_CHECK() RT64_3DS_PREEMPT_CHECK(rdram)

#ifdef MM_GAME_PROFILE
// A funcao em execucao, para o perfil do jogo (settings.ini dbg_profile=2, game_profile.h do rt64-3ds).
extern const char* volatile recomp3ds_trace_func;
#define TRACE_ENTRY() \
    TRACE_PREEMPT_CHECK() \
    const char* const trace_prev_ = recomp3ds_trace_func; \
    recomp3ds_trace_func = __func__;
#define TRACE_RETURN() \
    recomp3ds_trace_func = trace_prev_;
#else
#define TRACE_ENTRY() TRACE_PREEMPT_CHECK()
#define TRACE_RETURN()
#endif

#endif
