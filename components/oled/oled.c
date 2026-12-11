#include <stdint.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "driver/i2c.h"
#include "esp_log.h"

#include "oled.h"
#include "font8x8.h"

#define OLED_I2C_PORT I2C_NUM_0
#define OLED_ENDERECO 0x3C      // Endereço I2C padrão do SSD1306
#define OLED_FREQ_HZ 400000
#define OLED_TIMEOUT pdMS_TO_TICKS(100)

#define OLED_PAGINAS (OLED_ALTURA / 8)

#define CTRL_COMANDO 0x00       // Os próximos bytes são comandos
#define CTRL_DADO 0x40          // Os próximos bytes são pixels

static const char *TAG = "OLED";

/*
Buffer do desenho: uma linha por página do display (8 pixels de altura).
Em cada byte, o bit 0 é o pixel de cima da página.
*/
static uint8_t tela[OLED_PAGINAS][OLED_LARGURA];

static esp_err_t oled_comandos(const uint8_t *cmds, int qtd)
{
    uint8_t buf[32];

    if (qtd > (int)sizeof(buf) - 1)
    {
        return ESP_ERR_INVALID_SIZE;
    }

    buf[0] = CTRL_COMANDO;
    memcpy(&buf[1], cmds, qtd);

    return i2c_master_write_to_device(OLED_I2C_PORT, OLED_ENDERECO, buf, qtd + 1, OLED_TIMEOUT);
}

esp_err_t oled_init(int sda, int scl)
{
    esp_err_t ret;

    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = OLED_FREQ_HZ,
    };

    ret = i2c_param_config(OLED_I2C_PORT, &conf);
    if (ret != ESP_OK)
    {
        return ret;
    }

    ret = i2c_driver_install(OLED_I2C_PORT, I2C_MODE_MASTER, 0, 0, 0);
    if (ret != ESP_OK)
    {
        return ret;
    }

    // Sequência de inicialização do SSD1306 (128x64)
    const uint8_t init[] = {
        0xAE,       // Display desligado
        0xD5, 0x80, // Clock
        0xA8, 0x3F, // Multiplex: 64 linhas
        0xD3, 0x00, // Sem deslocamento vertical
        0x40,       // Linha inicial = 0
        0x8D, 0x14, // Liga o charge pump (alimentação interna)
        0x20, 0x02, // Endereçamento por página
        0xA1,       // Espelha as colunas
        0xC8,       // Espelha as linhas
        0xDA, 0x12, // Configuração dos pinos COM
        0x81, 0xCF, // Contraste
        0xD9, 0xF1, // Pré-carga
        0xDB, 0x40, // Nível VCOMH
        0xA4,       // Mostra o conteúdo da memória
        0xA6,       // Display normal (não invertido)
        0xAF,       // Display ligado
    };

    ret = oled_comandos(init, sizeof(init));
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Display nao respondeu (%s)", esp_err_to_name(ret));
        return ret;
    }

    oled_limpar();

    return oled_atualizar();
}

void oled_limpar(void)
{
    memset(tela, 0, sizeof(tela));
}

// Acende um pixel do buffer (ignora o que estiver fora da tela)
static void oled_pixel(int x, int y)
{
    if ((x < 0) || (x >= OLED_LARGURA) || (y < 0) || (y >= OLED_ALTURA))
    {
        return;
    }

    tela[y / 8][x] |= (1 << (y % 8));
}

void oled_texto(int x, int y, int escala, const char *texto)
{
    unsigned char c;
    uint8_t bits;

    if (escala < 1)
    {
        escala = 1;
    }

    for (int i = 0; texto[i] != '\0'; i++)
    {
        c = (unsigned char)texto[i];

        // A fonte só tem os caracteres ASCII
        if (c > 127)
        {
            c = '?';
        }

        for (int lin = 0; lin < 8; lin++)
        {
            bits = font8x8[c][lin];

            for (int col = 0; col < 8; col++)
            {
                if (bits & (1 << col))
                {
                    // Cada pixel da fonte vira um quadrado escala x escala
                    for (int dy = 0; dy < escala; dy++)
                    {
                        for (int dx = 0; dx < escala; dx++)
                        {
                            oled_pixel(x + col * escala + dx, y + lin * escala + dy);
                        }
                    }
                }
            }
        }

        x += 8 * escala;
    }
}

esp_err_t oled_atualizar(void)
{
    esp_err_t ret;
    uint8_t cmds[3];
    uint8_t buf[OLED_LARGURA + 1];

    for (int pag = 0; pag < OLED_PAGINAS; pag++)
    {
        cmds[0] = 0xB0 + pag; // Seleciona a página
        cmds[1] = 0x00;       // Coluna 0 (parte baixa)
        cmds[2] = 0x10;       // Coluna 0 (parte alta)

        ret = oled_comandos(cmds, 3);
        if (ret != ESP_OK)
        {
            return ret;
        }

        buf[0] = CTRL_DADO;
        memcpy(&buf[1], tela[pag], OLED_LARGURA);

        ret = i2c_master_write_to_device(OLED_I2C_PORT, OLED_ENDERECO, buf, sizeof(buf), OLED_TIMEOUT);
        if (ret != ESP_OK)
        {
            return ret;
        }
    }

    return ESP_OK;
}
