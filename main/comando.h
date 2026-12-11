#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool ler_comando(const char *dados, size_t tamanho, bool *liberar, uint32_t *id);
