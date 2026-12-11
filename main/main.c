#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/timers.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "wifi.h"
#include "oled.h"
#include "my_mqtt.h"
#include "mqtt_client.h"
#include "comando.h"
#include "controle.h"

typedef enum { ENTRADA, SAIDA, SEL, PAG, ONLINE, OFFLINE, LIBERAR, BLOQUEIO } Evento;
typedef struct { Evento tipo; uint32_t id; } Mensagem;
enum {
    GPIO_CANCELA_FECHADA = 19,
    GPIO_CANCELA_ABERTA = 23,
    GPIO_BUZZER = 27,
};

static const gpio_num_t botoes[] = {32, 33, 25, 26};
static const gpio_num_t leds[] = {12, 13, 14};
static const adc_channel_t canais[] = {ADC_CHANNEL_6, ADC_CHANNEL_7, ADC_CHANNEL_0};
static const int limiar_ocupar[] = {1500,1500,1500};
static const int limiar_liberar[] = {2200,2200,2200};
static QueueHandle_t eventos;
SemaphoreHandle_t wificonnectedSemaphore;
static adc_oneshot_unit_handle_t adc;
static Controle sistema;
static bool ocupada[VAGAS], conhecida[VAGAS], online, display;
static int64_t fechar_em, silenciar_em;
static char aviso[64] = "PRONTO";

static SemaphoreHandle_t s_mutex;
static TimerHandle_t timer_cancela;
static TaskHandle_t task_painel_handle;
static TickType_t ultimo_toque[4];
static bool toque_anterior[4];

static void botao_isr(void *arg)
{
    unsigned i = (uintptr_t)arg;
    TickType_t agora = xTaskGetTickCountFromISR();
    if (toque_anterior[i] && agora - ultimo_toque[i] < pdMS_TO_TICKS(150)) return;
    toque_anterior[i] = true;
    ultimo_toque[i] = agora;
    BaseType_t acordar = pdFALSE;
    Mensagem msg = {.tipo = (Evento)i};
    if (xQueueSendFromISR(eventos, &msg, &acordar) == pdPASS && acordar)
        portYIELD_FROM_ISR();
}

// O callback roda em contexto de task. A consumidora nunca aguarda a rede.
static void evento_mqtt(void *arg, esp_event_base_t base, int32_t id, void *dados)
{
    static int inscricao = -1;
    esp_mqtt_event_handle_t evento = dados;
    Mensagem msg = {0};
    switch (id) {
    case MQTT_EVENT_CONNECTED:
        inscricao = mqtt_subscribe(CONFIG_TOPICO_COMANDO);
        if (inscricao < 0) ESP_LOGE("MQTT", "Falha ao assinar o topico de comando");
        return;
    case MQTT_EVENT_SUBSCRIBED:
        if (inscricao < 0 || evento->msg_id != inscricao) return;
        if (evento->error_handle &&
            evento->error_handle->error_type == MQTT_ERROR_TYPE_SUBSCRIBE_FAILED) {
            ESP_LOGE("MQTT", "Broker recusou a assinatura");
            msg.tipo = OFFLINE;
        } else {
            msg.tipo = ONLINE;
        }
        break;
    case MQTT_EVENT_DISCONNECTED:
        inscricao = -1;
        msg.tipo = OFFLINE;
        break;
    case MQTT_EVENT_DATA: {
        bool liberar;
        if (evento->retain || evento->current_data_offset != 0 ||
            evento->data_len != evento->total_data_len ||
            evento->topic_len != (int)strlen(CONFIG_TOPICO_COMANDO) ||
            memcmp(evento->topic, CONFIG_TOPICO_COMANDO, evento->topic_len) != 0 ||
            !ler_comando(evento->data, evento->data_len, &liberar, &msg.id)) return;
        msg.tipo = liberar ? LIBERAR : BLOQUEIO;
        break;
    }
    default:
        return;
    }
    xQueueSend(eventos, &msg, portMAX_DELAY);
}

static int livres(void)
{
    int n = 0;
    for (int i = 0; i < VAGAS; i++) n += conhecida[i] && !ocupada[i];
    return n;
}

typedef struct {
    Controle controle;
    int livres, ocupadas;
    const char *vaga[VAGAS];
    bool aberta, conectado;
    char aviso[sizeof(aviso)];
} Painel;

static void atualizar_telas(const Painel *foto, int64_t agora)
{
    char linha[96], id[16] = "-";
    uint32_t selecionado = foto->controle.carros[foto->controle.selecionado].id;
    if (selecionado) snprintf(id, sizeof(id), "%" PRIu32, selecionado);
    if (display) {
        oled_limpar();
        
        snprintf(linha,sizeof(linha),"Liv:%d Ocup:%d",foto->livres,foto->ocupadas);
        oled_texto(0,0,1,linha);
        snprintf(linha,sizeof(linha),"V1:%c V2:%c V3:%c",
                 foto->vaga[0][0],foto->vaga[1][0],foto->vaga[2][0]);
        oled_texto(0,8,1,linha);
        oled_texto(0,16,1,foto->aviso);
    }
    char texto[896];
    int usados = snprintf(texto,sizeof(texto),
        "ESTACIONAMENTO | %d de 3 vagas livres\nCancela: %s | Seleção de pagamento: %s\n"
        "Vaga 1: %s; Vaga 2: %s; Vaga 3: %s\n%s\n",
        foto->livres, foto->aberta ? "aberta":"fechada", id,
        foto->vaga[0],foto->vaga[1],foto->vaga[2],foto->aviso);
    if (foto->controle.pedido)
        usados += snprintf(texto+usados,sizeof(texto)-usados,
            "SOLICITAÇÃO DE SAÍDA | Responda LIBERAR <ID> ou BLOQUEIO <ID>\n");
    for (int i=0; i<VAGAS; ++i) {
        const Carro *c = &foto->controle.carros[i];
        if (!c->id) continue;
        uint32_t saldo = c->total - c->pago;
        usados += snprintf(texto+usados,sizeof(texto)-usados,
            "ID[%" PRIu32 "] | Tempo: %" PRId64 " s | Pagar: R$ %" PRIu32
            " | %s | Extras: R$ %" PRIu32 "\n", c->id,
            (agora-c->entrada_ms)/1000, saldo, status_carro(c), c->extras);
        if (display) {
            snprintf(linha,sizeof(linha),"%cID%" PRIu32 " R$%" PRIu32,
                     i==foto->controle.selecionado?'>':' ',c->id,saldo);
            oled_texto(0,24+i*8,1,linha);
        }
    }
    if (display) oled_atualizar();
    if (foto->conectado && mqtt_publish(CONFIG_TOPICO_RESUMO, texto) < 0) ESP_LOGW("MQTT","Falha ao publicar resumo");
}

static void cancela(bool aberta, int64_t agora)
{
    gpio_set_level(GPIO_CANCELA_FECHADA, !aberta);
    gpio_set_level(GPIO_CANCELA_ABERTA, aberta);
    fechar_em = aberta ? agora+3000 : 0;
    if (aberta) {
        BaseType_t enviado = xTimerChangePeriod(timer_cancela, pdMS_TO_TICKS(3000), portMAX_DELAY);
        ESP_ERROR_CHECK(enviado == pdPASS ? ESP_OK : ESP_FAIL);
    }
}

static void tratar(Evento e, uint32_t alvo, int64_t agora)
{
    Carro *c = &sistema.carros[sistema.selecionado];
    if (e <= PAG) {
        gpio_set_level(GPIO_BUZZER, 1);
        silenciar_em = agora+100;
    }
    switch (e) {
    case ENTRADA: {
        int i = entrar(&sistema,livres(),agora);
        if (i < 0) strcpy(aviso,"LOTADO");
        else {
            cancela(true,agora);
            snprintf(aviso,sizeof(aviso),"ENTRADA ID %" PRIu32,sistema.carros[i].id);
        }
        break;
    }
    case SEL:
        selecionar(&sistema);
        strcpy(aviso,"SELECAO");
        break;
    case PAG:
        strcpy(aviso,pagar(c,agora)?"PAGO":"SEM COBRANCA");
        break;
    case SAIDA:
        if (!online) strcpy(aviso,"MQTT OFFLINE");
        else {
            sistema.pedido = true;
            strcpy(aviso,"SAIDA SOLICITADA");
        }
        break;
    case ONLINE:
        online = true;
        strcpy(aviso, "MQTT ONLINE");
        break;
    case OFFLINE:
        online=false;
        sistema.pedido=0;
        strcpy(aviso,"MQTT OFFLINE");
        break;
    case LIBERAR:
    case BLOQUEIO: {
        ResultadoSaida resultado = decidir(&sistema, alvo, e == LIBERAR, agora);
        if (resultado == SAIDA_LIBERADA) {
            cancela(true,agora);
            snprintf(aviso,sizeof(aviso),"SAIDA ID %" PRIu32,alvo);
        } else if (resultado == PAGAMENTO_NECESSARIO) {
            snprintf(aviso,sizeof(aviso),"PAGAR ID %" PRIu32,alvo);
        } else if (resultado == ID_INEXISTENTE) {
            strcpy(aviso,"ID INEXISTENTE");
        }
        break;
    }
    }
}

static int64_t agora_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void fechar_cancela(TimerHandle_t timer)
{
    // O callback apenas acorda a tarefa; o daemon de timers nunca espera pelo mutex.
    xTaskNotifyGive((TaskHandle_t)pvTimerGetTimerID(timer));
}

static void task_fechamento(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        if (fechar_em && agora_ms() >= fechar_em) {
            cancela(false, 0);
            xTaskNotifyGive(task_painel_handle);
        } else if (fechar_em) {
            // A expiração pode preceder o prazo em uma fração de tick.
            BaseType_t ok = xTimerChangePeriod(timer_cancela, 1, portMAX_DELAY);
            ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_FAIL);
        }
        xSemaphoreGive(s_mutex);
    }
}

static void processar(Evento tipo, uint32_t id)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    tratar(tipo, id, agora_ms());
    xSemaphoreGive(s_mutex);
    xTaskNotifyGive(task_painel_handle);
}

static void task_controle(void *arg)
{
    Mensagem msg;
    for (;;) {
        if (xQueueReceive(eventos, &msg, portMAX_DELAY) == pdTRUE)
            processar(msg.tipo, msg.id);
    }
}

static void task_vagas(void *arg)
{
    TickType_t ciclo = xTaskGetTickCount();
    for (;;) {
        int leitura[VAGAS];
        for (int i=0; i<VAGAS; i++) {
            if (adc_oneshot_read(adc,canais[i],&leitura[i]) != ESP_OK) leitura[i] = -1;
        }
        bool mudou = false;
        xSemaphoreTake(s_mutex,portMAX_DELAY);
        int64_t agora = agora_ms();
        for (int i=0; i<VAGAS; i++) {
            mudou |= atualizar_tarifa(&sistema.carros[i], agora);
            if (leitura[i] < 0) continue;
            bool anterior = ocupada[i];
            if (leitura[i] <= limiar_ocupar[i]) ocupada[i] = true;
            else if (leitura[i] >= limiar_liberar[i]) ocupada[i] = false;
            else continue;
            mudou |= !conhecida[i] || anterior != ocupada[i];
            conhecida[i] = true;
            gpio_set_level(leds[i], ocupada[i]);
        }
        if (silenciar_em && agora >= silenciar_em) {
            gpio_set_level(GPIO_BUZZER, 0);
            silenciar_em=0;
        }
        xSemaphoreGive(s_mutex);
        if (mudou) xTaskNotifyGive(task_painel_handle);
        vTaskDelayUntil(&ciclo, pdMS_TO_TICKS(100));
    }
}

static void task_painel(void *arg)
{
    TickType_t periodo = pdMS_TO_TICKS(10000);
    TickType_t inicio = xTaskGetTickCount();
    for (;;) {
        Painel foto;
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        int64_t agora = agora_ms();
        foto.controle = sistema;
        foto.livres = livres();
        foto.ocupadas = 0;
        foto.aberta = fechar_em != 0;
        foto.conectado = online;
        memcpy(foto.aviso, aviso, sizeof(aviso));
        for (int i=0; i<VAGAS; i++) {
            foto.ocupadas += ocupada[i];
            foto.vaga[i] = !conhecida[i] ? "indefinida" : (ocupada[i] ? "ocupada" : "livre");
        }
        xSemaphoreGive(s_mutex);
        atualizar_telas(&foto, agora);
        TickType_t decorrido = xTaskGetTickCount() - inicio;
        if (decorrido >= periodo) {
            inicio += (decorrido / periodo) * periodo;
            decorrido %= periodo;
        }
        ulTaskNotifyTake(pdTRUE, periodo - decorrido);
    }
}

void app_main(void)
{
    eventos=xQueueCreate(32,sizeof(Mensagem));
    wificonnectedSemaphore=xSemaphoreCreateBinary();
    ESP_ERROR_CHECK(eventos && wificonnectedSemaphore ? ESP_OK : ESP_ERR_NO_MEM);
    s_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(s_mutex ? ESP_OK : ESP_ERR_NO_MEM);
    adc_oneshot_unit_init_cfg_t unidade={.unit_id=ADC_UNIT_1};
    adc_oneshot_chan_cfg_t canal={.atten=ADC_ATTEN_DB_12,.bitwidth=ADC_BITWIDTH_12};
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unidade,&adc));
    uint64_t mascara = (1ULL << GPIO_CANCELA_FECHADA) | (1ULL << GPIO_CANCELA_ABERTA) | (1ULL << GPIO_BUZZER);
    for(int i=0;i<VAGAS;i++) {
        mascara |= 1ULL<<leds[i];
        ESP_ERROR_CHECK(adc_oneshot_config_channel(adc,canais[i],&canal));
    }
    gpio_config_t saidas={.pin_bit_mask=mascara,.mode=GPIO_MODE_OUTPUT};
    ESP_ERROR_CHECK(gpio_config(&saidas));
    cancela(false,0);
    display=oled_init(21,22)==ESP_OK;
    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    for(int i=0;i<4;i++) {
        gpio_config_t cfg={.pin_bit_mask=1ULL<<botoes[i],.mode=GPIO_MODE_INPUT,
                .pull_up_en=GPIO_PULLUP_ENABLE,.intr_type=GPIO_INTR_NEGEDGE};
        ESP_ERROR_CHECK(gpio_config(&cfg));
        ESP_ERROR_CHECK(gpio_isr_handler_add(botoes[i],botao_isr,(void *)(uintptr_t)i));
    }
    esp_err_t err=nvs_flash_init();
    if(err==ESP_ERR_NVS_NO_FREE_PAGES || err==ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase()); err=nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    TaskHandle_t fechamento;
    ESP_ERROR_CHECK(xTaskCreate(task_painel,"task_painel",6144,NULL,4,&task_painel_handle)==pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(task_fechamento,"task_fechamento",3072,NULL,6,&fechamento)==pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    timer_cancela = xTimerCreate("cancela",pdMS_TO_TICKS(3000),pdFALSE,fechamento,fechar_cancela);
    ESP_ERROR_CHECK(timer_cancela ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(task_vagas,"task_vagas",4096,NULL,4,NULL)==pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(task_controle,"task_controle",4096,NULL,5,NULL)==pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    wifi_start();
    xSemaphoreTake(wificonnectedSemaphore,portMAX_DELAY);
    mqtt_start_com_handler(evento_mqtt);
}
