#include "comando.h"
#include <string.h>

// O payload MQTT tem tamanho explícito e pode vir sem terminador nulo.
bool ler_comando(const char *dados, size_t tamanho, bool *liberar, uint32_t *id)
{
    if (!dados) return false;
    while (tamanho && (dados[tamanho - 1] == '\r' || dados[tamanho - 1] == '\n'))
        --tamanho;

    bool autorizar;
    size_t pos;
    if (tamanho > 8 && memcmp(dados, "LIBERAR ", 8) == 0) {
        autorizar = true;
        pos = 8;
    } else if (tamanho > 9 && memcmp(dados, "BLOQUEIO ", 9) == 0) {
        autorizar = false;
        pos = 9;
    } else {
        return false;
    }

    uint32_t valor = 0;
    for (; pos < tamanho; ++pos) {
        if (dados[pos] < '0' || dados[pos] > '9') return false;
        unsigned digito = dados[pos] - '0';
        if (valor > (UINT32_MAX - digito) / 10) return false;
        valor = valor * 10 + digito;
    }
    if (!valor) return false;
    *id = valor;
    *liberar = autorizar;
    return true;
}
