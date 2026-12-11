#pragma once
#include <stdbool.h>
#include <stdint.h>

#define VAGAS 3
typedef struct {
    uint32_t id;
    int64_t entrada_ms, proxima_cobranca_ms, prazo_ms;
    uint32_t total, pago, extras;
    bool atrasado, exige_pagamento;
} Carro;

typedef struct {
    Carro carros[VAGAS];
    uint32_t ultimo_id;
    bool pedido;
    int selecionado;
} Controle;

bool atualizar_tarifa(Carro *c, int64_t agora);
int entrar(Controle *s, int livres, int64_t agora);
void selecionar(Controle *s);
bool pagar(Carro *c, int64_t agora);
typedef enum { SEM_PEDIDO, ID_INEXISTENTE, PAGAMENTO_NECESSARIO, SAIDA_LIBERADA } ResultadoSaida;
const char *status_carro(const Carro *c);
ResultadoSaida decidir(Controle *s, uint32_t id, bool liberar, int64_t agora);
