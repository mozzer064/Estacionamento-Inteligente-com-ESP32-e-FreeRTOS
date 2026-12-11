#ifndef OLED_H
#define OLED_H

#include "esp_err.h"

/*
Driver simples para display OLED SSD1306 128x64 via I2C.

O desenho é feito primeiro em um buffer na memória (oled_limpar e
oled_texto) e só aparece no display quando oled_atualizar é chamada.
*/

#define OLED_LARGURA 128
#define OLED_ALTURA 64

// Inicializa o I2C e o display. Retorna ESP_OK se o display respondeu.
esp_err_t oled_init(int sda, int scl);

// Apaga todo o desenho do buffer
void oled_limpar(void);

/*
Escreve um texto no buffer.
x, y   -> posição do canto superior esquerdo, em pixels
escala -> 1 = letras de 8x8 pixels | 2 = letras de 16x16 pixels
*/
void oled_texto(int x, int y, int escala, const char *texto);

// Envia o buffer para o display
esp_err_t oled_atualizar(void);

#endif
