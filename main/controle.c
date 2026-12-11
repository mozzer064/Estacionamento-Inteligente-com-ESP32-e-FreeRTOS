#include "controle.h"

#define INTERVALO_MS 5000
#define PRAZO_MS 20000

bool atualizar_tarifa(Carro *c, int64_t agora)
{
    if (!c->id || agora < c->proxima_cobranca_ms) return false;
    uint32_t periodos = 1 + (agora - c->proxima_cobranca_ms) / INTERVALO_MS;
    c->total += 2 * periodos;
    c->proxima_cobranca_ms += (int64_t)periodos * INTERVALO_MS;
    if (c->prazo_ms) {
        c->atrasado = true;
        c->extras += 2 * periodos;
    }
    return true;
}

int entrar(Controle *s, int livres, int64_t agora)
{
    if (livres <= 0 || s->ultimo_id == UINT32_MAX) return -1;
    for (int i = 0; i < VAGAS; ++i) {
        if (s->carros[i].id) continue;
        s->carros[i] = (Carro){.id = ++s->ultimo_id, .entrada_ms = agora,
            .total = 5, .proxima_cobranca_ms = agora + INTERVALO_MS};
        if (!s->carros[s->selecionado].id) s->selecionado = i;
        return i;
    }
    return -1;
}

void selecionar(Controle *s)
{
    for (int n = 1; n <= VAGAS; ++n) {
        int i = (s->selecionado + n) % VAGAS;
        if (s->carros[i].id) { s->selecionado = i; return; }
    }
}

bool pagar(Carro *c, int64_t agora)
{
    if (!c->id) return false;
    atualizar_tarifa(c, agora);
    if (c->total == c->pago && !c->exige_pagamento) return false;
    c->pago = c->total;
    c->atrasado = false;
    c->exige_pagamento = false;
    c->prazo_ms = agora + PRAZO_MS;
    c->proxima_cobranca_ms = c->prazo_ms;
    return true;
}

const char *status_carro(const Carro *c)
{
    if (c->atrasado) return "Atraso";
    if (c->prazo_ms && !c->exige_pagamento) return "Saindo";
    return "Ativo";
}

ResultadoSaida decidir(Controle *s, uint32_t id, bool liberar, int64_t agora)
{
    if (!s->pedido) return SEM_PEDIDO;
    for (int i = 0; i < VAGAS; ++i) {
        Carro *c = &s->carros[i];
        if (!c->id || c->id != id) continue;
        s->pedido = false;
        atualizar_tarifa(c, agora);
        if (!liberar || !c->prazo_ms || c->pago != c->total || c->exige_pagamento) {
            c->exige_pagamento = true;
            return PAGAMENTO_NECESSARIO;
        }
        *c = (Carro){0};
        if (s->selecionado == i) selecionar(s);
        return SAIDA_LIBERADA;
    }
    return ID_INEXISTENTE;
}
