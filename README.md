# Estacionamento-Inteligente-com-ESP32-e-FreeRTOS
Projeto desenvolvido para a disciplina de Software Embarcado da Universidade Federal de Juiz de Fora (UFJF). O sistema utiliza ESP32, ESP-IDF e FreeRTOS para gerenciar um estacionamento de três vagas, com monitoramento de ocupação por sensores LDR, controle de entrada e saída, identificação de veículos, cobrança automatizada e interface OLED
# Estacionamento Inteligente com ESP32, FreeRTOS e MQTT

Projeto final da disciplina **Software Embarcado (CEL080)**, da **Universidade Federal de Juiz de Fora (UFJF)**.

O sistema é um protótipo de estacionamento com **três vagas monitoradas por sensores LDR**, controle de entrada e saída por botões, **identificação sequencial de veículos**, **cobrança por tempo**, indicação por LEDs e buzzer, **display OLED** e comunicação **MQTT** para acompanhamento e decisão remota de saída.

O firmware foi desenvolvido em **C**, utilizando **ESP-IDF e FreeRTOS**. Não utiliza o framework Arduino.

> **Escopo deste README:** a descrição da lógica foi conferida nos arquivos finais `main.c`, `controle.c/.h`, `comando.c/.h`, `CMakeLists.txt` e `Kconfig.projbuild`. Os componentes externos `wifi`, `my_mqtt` e `oled` são referenciados, mas suas implementações não fazem parte dos arquivos de código-fonte analisados. Para reproduzir a compilação, eles precisam estar disponíveis no projeto.

---

## 1. O que o sistema faz?

O protótipo foi construído para demonstrar como um microcontrolador pode administrar atividades simultâneas de um estacionamento:

- Detectar se cada uma das **três vagas** está ocupada ou livre a partir da luminosidade percebida pelos LDRs.
- Registrar a **entrada de um veículo**, atribuindo-lhe um **ID sequencial** e acionando a sinalização de cancela aberta.
- Calcular o valor devido conforme o **tempo de permanência**.
- Permitir **selecionar um veículo** e registrar seu pagamento por botões.
- Solicitar a **saída de um veículo**, cuja decisão é recebida remotamente pelo MQTT.
- Mostrar vagas livres/ocupadas, mensagens de estado, IDs e valores no **OLED**.
- Publicar um **resumo do estacionamento** para acompanhamento por um cliente MQTT.

O monitoramento físico das vagas e o cadastro dos veículos são **informações distintas**: os LDRs informam `livre/ocupada`, enquanto os tickets, pagamentos e autorizações ficam armazenados no módulo de controle. O código não associa automaticamente um ticket à vaga física em que um carro estacionou.

## 2. Hardware e ligações

### Componentes principais

| Componente | Quantidade | Utilização |
|---|---:|---|
| Placa baseada em ESP32 clássico | 1 | Processamento, GPIO, ADC1 e Wi-Fi |
| LDR (fotoresistor) | 3 | Monitorar a luminosidade nas vagas |
| Resistor fixo do divisor | 3 | Divisores de tensão dos LDRs |
| Botão de pressão, normalmente aberto | 4 | Entrada, Saída, Seleção e Pagamento |
| LED de cor única | 3 | Ocupação das vagas |
| LED bicolor vermelho/verde | 1 | Sinalização da cancela (dois GPIOs) |
| Resistores limitadores para LEDs | 5 | Um por LED de vaga e um por canal de cor |
| Buzzer | 1 | Feedback sonoro |
| Display OLED com interface I²C | 1 | Informações locais |
| Protoboard, jumpers e alimentação | Conforme montagem | Interligação dos componentes |

**Valores dos resistores:** como orientação de montagem, podem ser usados **10 kΩ** nos divisores LDR e **330 Ω** em série com cada LED, mas os valores reais devem seguir o protótipo construído e sua calibração. O buzzer deve ser acionado de acordo com a corrente admissível do seu modelo (empregue driver, se necessário).

### Mapeamento de GPIOs

| Função | Pino ESP32 | Configuração |
|---|---|---|
| LDR — vaga 1 | GPIO 34 | ADC1, canal 6 |
| LDR — vaga 2 | GPIO 35 | ADC1, canal 7 |
| LDR — vaga 3 | GPIO 36 | ADC1, canal 0 |
| Botão Entrada | GPIO 32 | Entrada com pull-up e interrupção |
| Botão Saída | GPIO 33 | Entrada com pull-up e interrupção |
| Botão Seleção | GPIO 25 | Entrada com pull-up e interrupção |
| Botão Pagamento | GPIO 26 | Entrada com pull-up e interrupção |
| LED da vaga 1 | GPIO 12 | Saída digital |
| LED da vaga 2 | GPIO 13 | Saída digital |
| LED da vaga 3 | GPIO 14 | Saída digital |
| Cancela fechada (vermelho) | GPIO 19 | Saída digital |
| Cancela aberta (verde) | GPIO 23 | Saída digital |
| Buzzer | GPIO 27 | Saída digital |
| OLED — SDA | GPIO 21 | Comunicação I²C, conforme ligação utilizada |
| OLED — SCL | GPIO 22 | Comunicação I²C, conforme ligação utilizada |

### Ligação dos LDRs

A lógica do firmware final considera **ADC baixo = vaga ocupada**, conforme os limiares no `main.c`. Para reproduzir essa polaridade, o divisor de tensão pode ser ligado assim:

```text
         3,3 V
           |
          LDR
           |
           +----------> GPIO 34 / 35 / 36 (ADC)
           |
      Resistor fixo
           |
          GND
```

Cada vaga exige **um divisor independente**; não una os três pontos de leitura. A ligação dos divisores ao 3,3 V é importante para manter as entradas do ESP32 em níveis compatíveis. Os botões são conectados entre seus GPIOs e o **GND**, usando o pull-up interno configurado pelo firmware. Todos os módulos precisam de referência de GND comum.

**Histerese da detecção:**

| Leitura ADC bruta | Classificação |
|---:|---|
| Menor ou igual a **1500** | **Ocupada** |
| Maior ou igual a **2200** | **Livre** |
| Entre 1500 e 2200 | **Mantém a classificação anterior** |

Os valores devem ser conferidos com medições reais. Antes da primeira leitura conclusiva, a vaga é considerada **indefinida** e não entra na contagem de vagas livres.

> **Atenção:** o GPIO 12 do ESP32 clássico participa do processo de strapping na inicialização. Confira a compatibilidade da ligação do LED com o boot da placa. Não conecte diretamente dispositivos de 5 V às entradas ADC do ESP32.

---

## 3. Preparando o ambiente ESP-IDF

O caminho mais simples para começar é utilizar o **Visual Studio Code + extensão oficial ESP-IDF**.

### Passo 1 — Instalar as ferramentas

1. Instale o **Visual Studio Code**: <https://code.visualstudio.com/>.
2. No VS Code, abra **Extensions** e instale a extensão **ESP-IDF**, publicada pela Espressif.
3. Abra a **Command Palette** e execute **`ESP-IDF: Open ESP-IDF Installation Manager`** para instalar o framework e as ferramentas de compilação. Em versões da extensão que apresentem outro fluxo de configuração, acompanhe o assistente oficial.
4. Selecione a instalação desejada em **`ESP-IDF: Select Current ESP-IDF Version`**.
5. Confirme que o ambiente está configurado no **ESP-IDF Terminal** da extensão.

Consulte o guia oficial de instalação: <https://docs.espressif.com/projects/vscode-esp-idf-extension/en/latest/installation.html>.

**Versão:** o projeto final não informa, nos arquivos enviados, a versão exata do ESP-IDF usada em bancada. Para reproduzir o comportamento, prefira a versão efetivamente testada pelo grupo. O manifesto do projeto declara compatibilidade `idf >= 4.1.0`, mas essa condição, isoladamente, **não garante** que todos os componentes externos compilem em qualquer versão.

### Passo 2 — Organizar os arquivos do projeto

A estrutura esperada de um projeto ESP-IDF pode ser semelhante a seguinte que foi utilizada no projeto:

```text
WIFI_MQTT/
├── CMakeLists.txt
├── README.md
├── sdkconfig
├── dependencies.lock
├── main/
│   ├── CMakeLists.txt
│   ├── Kconfig.projbuild
│   ├── idf_component.yml
│   ├── main.c
│   ├── controle.c
│   ├── controle.h
│   ├── comando.c
│   └── comando.h
├── components/
│   ├── wifi/
│   │   ├── CMakeLists.txt
│   │   ├── wifi.c
│   │   └── wifi.h
│   ├── my_mqtt/
│   │   ├── CMakeLists.txt
│   │   ├── idf_component.yml
│   │   ├── my_mqtt.c
│   │   └── my_mqtt.h
│   └── oled/
│       ├── CMakeLists.txt
│       ├── oled.c
│       ├── oled.h
│       └── font8x8.h
├── managed_components/
├── build/
└── .vscode/
```


### Passo 3 — Selecionar o chip

Com o ESP-IDF Terminal aberto **na raiz do projeto**, e utilizando um **ESP32 clássico**:

```bash
idf.py set-target esp32
```

Execute essa seleção na configuração inicial do projeto ou quando realmente precisar mudar o alvo: `set-target` pode recriar configurações de build e atualizar o `sdkconfig`.

No VS Code, também é possível utilizar **`ESP-IDF: Set Espressif Device Target`**.

### Passo 4 — Configurar Wi-Fi e MQTT

Abra:

```bash
idf.py menuconfig
```

No menu **`Wifi Configuration`** do projeto, configure:

| Parâmetro | Uso | Padrão declarado |
|---|---|---|
| `ESP_WIFI_SSID` | Nome da rede Wi-Fi | `Label Aulas` |
| `ESP_WIFI_PASSWORD` | Senha da rede | String vazia |
| `ESP_WIFI_MAXIMUM_RETRY` | Máximo configurado de tentativas de reconexão | `5` |
| `BROKER_URL` | Endereço do broker MQTT | `mqtt://mqtt.eclipseprojects.io` |
| `TOPICO_COMANDO` | Recebimento de decisões de saída | `softwarefinal/estacionamento/comando` |
| `TOPICO_RESUMO` | Publicação do estado do estacionamento | `softwarefinal/estacionamento/resumo` |

Os valores de SSID e senha são **padrões de configuração**, não uma garantia de que a rede esteja disponível. Altere-os para a rede usada na execução e não publique senhas reais no GitHub.

Também é possível acessar o editor gráfico pelo comando **`ESP-IDF: SDK Configuration Editor`** no VS Code.

### Passo 5 — Verificar as dependências

O projeto utiliza interfaces do ESP-IDF para ADC, GPIO, temporização, NVS e MQTT, além dos componentes `wifi`, `my_mqtt` e `oled`.

No `idf_component.yml` recebido existe também:

```yaml
dependencies:
  esp-idf-lib/dht: "1.2.2"
  idf:
    version: ">=4.1.0"
```

O firmware final utiliza **LDRs no ADC** e não faz leitura de DHT11 em `main.c`. Essa dependência está declarada no manifesto, mas não corresponde a um sensor utilizado na lógica principal apresentada. Mantenha o manifesto coerente com as dependências reais do repositório, validando as alterações por compilação.

Você **não precisa unir `components/` e `managed_components/`**: o ESP-IDF é capaz de resolver componentes locais e gerenciados no mesmo projeto.

### Passo 6 — Compilar

No ESP-IDF Terminal:

```bash
idf.py build
```

Se você moveu componentes e precisa atualizar a configuração:

```bash
idf.py reconfigure
idf.py build
```

Se aparecer `fatal error: wifi.h: No such file or directory`, `my_mqtt.h` ou `oled.h`, verifique a existência e o registro desses componentes. Se aparecer `undefined reference`, confira as funções e variáveis realmente definidas nos arquivos compilados.

### Passo 7 — Conectar o ESP32 e gravar o firmware

Conecte a placa por um **cabo USB de dados**, identifique a porta serial e execute:

```bash
idf.py -p PORTA flash monitor
```

Exemplos de nomes de porta: `COM5` no Windows, `/dev/ttyUSB0` no Linux ou `/dev/cu.usbserial-...` no macOS. Substitua `PORTA` pelo nome encontrado no seu computador.

Você também pode usar os comandos **Build**, **Flash** e **Monitor** da extensão ESP-IDF no VS Code.

Se o ESP32 não entrar automaticamente em modo de gravação, consulte as instruções do fabricante da placa para o botão **BOOT** e o botão **EN/RESET**.

Guia oficial: <https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/linux-macos-start-project.html>.

---

## 4. Arquitetura do firmware

O firmware organiza o sistema em **quatro tasks de aplicação**, além das tarefas internas do ESP-IDF/FreeRTOS:

| Task | Prioridade | Stack configurada | Responsabilidade |
|---|---:|---:|---|
| `task_fechamento` | 6 | 3072 bytes | Finalizar a abertura temporizada da cancela |
| `task_controle` | 5 | 4096 bytes | Receber e processar eventos de botões e MQTT |
| `task_vagas` | 4 | 4096 bytes | Ler ADC a cada 100 ms e atualizar ocupação e tarifas |
| `task_painel` | 4 | 6144 bytes | Atualizar OLED e publicar o resumo MQTT |

### Como os módulos se relacionam

```text
Botões (4 GPIOs)                 Broker MQTT
       |                              |
       v                              v
  Interrupção GPIO              Callback MQTT
       |                              |
       +------------+-----------------+
                    |
                    v
            Fila `eventos`
            (32 mensagens)
                    |
                    v
              task_controle
                    |
                    v
          controle.c / estado do sistema
                    |
                    +---- notificação ----> task_painel
                    |                          |
                    |                       OLED / MQTT
                    v
               Cancela aberta
                    |
             Software Timer 3 s
                    |
              callback curto
                    |
               notificação
                    v
              task_fechamento
                    |
               Cancela fechada

LDRs (ADC1) -> task_vagas (100 ms) -> ocupação/LEDs
                    |
                    +---- notificação ----> task_painel
```

### Principais mecanismos FreeRTOS

- **Fila `eventos`:** armazena até 32 mensagens com um tipo de evento e um ID opcional. Botões e MQTT usam o mesmo caminho de processamento.
- **Interrupções GPIO:** detectam os quatro botões e encaminham eventos por `xQueueSendFromISR()`; o debounce configurado é de **150 ms**.
- **Mutex `s_mutex`:** protege o acesso às informações compartilhadas de ocupação, controle, sinalização e cobrança.
- **Notificações diretas:** acordam `task_painel` após mudanças ou `task_fechamento` quando o timer vence.
- **Software Timer one-shot:** solicita o fechamento da cancela após aproximadamente **3 segundos**. O callback apenas notifica a task de fechamento, evitando esperar pelo mutex no contexto do serviço de timers.
- **`vTaskDelayUntil()`:** estabelece o período nominal de **100 ms** para a task de sensores.

A `task_painel` pode ser acordada por uma notificação de mudança ou por uma espera que vence em até aproximadamente **10 segundos**, conforme o controle de periodicidade do firmware.

---

## 5. Como usar o estacionamento na prática

### 5.1. Iniciar o sistema

1. Verifique a montagem, a alimentação dos divisores LDR em **3,3 V** e o GND comum.
2. Conecte o ESP32 ao computador/alimentação.
3. Inicialize o firmware e acompanhe a placa pelo OLED e, se necessário, pelo Monitor Serial.
4. Aguarde as primeiras leituras dos três LDRs: inicialmente uma vaga pode aparecer como **indefinida** até ultrapassar um limiar de classificação.
5. Quando o Wi-Fi e a inscrição MQTT forem estabelecidos, o sistema poderá divulgar o estado e receber comandos.

### 5.2. Verificar vagas livres e ocupadas

Cada LDR mede a iluminação recebida. Com a polaridade elétrica utilizada no código:

- **LDR descoberto/iluminado:** leitura suficientemente alta → **vaga livre**.
- **LDR coberto/escurecido:** leitura suficientemente baixa → **vaga ocupada**.
- **Leitura intermediária:** o estado anterior é mantido para evitar oscilações.

Os três LEDs de vaga são atualizados de acordo com `ocupada[]`: no circuito ativo-alto, um LED de vaga aceso indica **ocupação**.

No OLED, o firmware apresenta a quantidade de vagas livres e ocupadas, a classificação das vagas, mensagens de status e informações de IDs/saldos quando houver veículos registrados.

### 5.3. Registrar a entrada de um carro

1. Pressione o botão **Entrada** (GPIO 32).
2. A interrupção encaminha o evento à fila, e a task de controle avalia a disponibilidade.
3. Se houver capacidade e uma posição lógica livre para o cadastro, o sistema cria um **ticket com ID sequencial**.
4. O veículo começa com tarifa de **R$ 5,00**.
5. A sinalização da cancela fica **verde** por aproximadamente **3 segundos** e depois volta à condição **fechada/vermelha**.
6. O status de entrada com o ID pode aparecer no OLED e no resumo MQTT.

Se a entrada não for permitida, o firmware informa **`LOTADO`**. A detecção física da ocupação por LDR é independente do acionamento do botão Entrada: o LDR não gera automaticamente um novo ticket.

### 5.4. Cobrança por permanência

O valor total do ticket inicia em **R$ 5,00**. A cada período completo de **5 segundos**, a cobrança acrescenta **R$ 2,00**.

| Permanência de referência | Total antes de pagamento |
|---:|---:|
| Entrada | R$ 5,00 |
| 5 s | R$ 7,00 |
| 10 s | R$ 9,00 |
| 15 s | R$ 11,00 |
| 20 s | R$ 13,00 |

Os instantes são exemplos teóricos, sujeitos ao momento efetivo da atualização. Caso o firmware passe mais de um intervalo sem atualizar, a lógica contabiliza os períodos vencidos acumulados.

### 5.5. Selecionar um veículo e pagar

1. Pressione **Seleção** (GPIO 25) para alternar entre os veículos cadastrados.
2. Confira o **ID selecionado** e o saldo apresentado.
3. Pressione **Pagamento** (GPIO 26).
4. O sistema atualiza o total devido até aquele instante e registra como pago o valor total do ticket.
5. Após o pagamento, concede um **prazo de 20 segundos** para a saída. Nesse intervalo, a próxima cobrança adicional fica agendada para o vencimento do prazo.

O botão **não realiza uma transação bancária**: ele simula a confirmação do pagamento no controle embarcado.

### 5.6. Solicitar saída

1. Pressione **Saída** (GPIO 33).
2. Se o MQTT estiver online, o sistema registra a solicitação e publica uma mensagem no resumo indicando que é necessária uma decisão remota.
3. Um operador utiliza um **cliente MQTT** para enviar o comando de autorização ou bloqueio, informando o **ID do carro**.
4. O sistema verifica o ticket, o pedido de saída, o pagamento e as condições de liberação.
5. Se a saída for autorizada, o registro lógico do veículo é removido e a cancela abre pelo prazo nominal de três segundos.

Se o MQTT estiver offline, o botão Saída gera o aviso **`MQTT OFFLINE`** em vez de registrar uma solicitação remota.

### 5.7. Atraso após pagamento

Após o prazo de 20 segundos, um novo vencimento de cobrança pode aumentar o total em **R$ 2,00** e registrar esse valor também no campo informativo de extras. Assim, se o valor pago se tornar menor que o total cobrado, será necessário um novo pagamento antes da liberação.

Quando o pagamento adicional é confirmado, é concedido **novo prazo de 20 segundos**.

> O campo de extras faz parte do valor total devido: não deve ser somado novamente ao total como se fosse uma cobrança separada.

---

## 6. Como acompanhar e controlar pelo MQTT

Este projeto utiliza o modelo de comunicação **publish/subscribe**: o ESP32 troca informações com um broker MQTT, e um cliente externo pode acompanhar os tópicos.

### Tópicos padrão

**Resumo publicado pelo ESP32:**

```text
softwarefinal/estacionamento/resumo
```

**Comandos enviados ao ESP32:**

```text
softwarefinal/estacionamento/comando
```

**Broker configurado por padrão:**

```text
mqtt://mqtt.eclipseprojects.io
```

Esses valores podem ser alterados pelo `menuconfig`.

### Visualizar o resumo

Em um cliente MQTT, como o MQTT Explorer ou o `mosquitto_sub`, conecte-se ao mesmo broker configurado no ESP32 e assine o tópico de resumo.

Exemplo **se o broker e os tópicos padrão estiverem em uso**:

```bash
mosquitto_sub -h mqtt.eclipseprojects.io \
  -t 'softwarefinal/estacionamento/resumo' -v
```

O resumo é publicado como **texto legível**, com vagas livres, estado da cancela, IDs, tempo de permanência, saldo e outros campos; **não é um JSON** no código final.

### Enviar decisão de saída

Após pressionar o botão Saída e confirmar o ID correto, publique um dos comandos abaixo no tópico de comandos:

```text
LIBERAR 3
```

ou

```text
BLOQUEIO 3
```

Exemplo usando `mosquitto_pub`:

```bash
mosquitto_pub -h mqtt.eclipseprojects.io \
  -t 'softwarefinal/estacionamento/comando' \
  -m 'LIBERAR 3'
```

**Substitua `3` por um ID realmente cadastrado.** A mensagem deve respeitar a grafia e o formato que o parser aceita: `LIBERAR <ID>` ou `BLOQUEIO <ID>`, com ID decimal positivo. O código rejeita comandos fora do formato, mensagens retidas e payloads MQTT fragmentados.

Uma decisão de **`BLOQUEIO`** não remove o veículo; a regra implementada retorna necessidade de pagamento para o ticket identificado. Uma ordem **`LIBERAR`** também pode ser recusada se não houver pedido válido ou se houver débito pendente.

### Segurança e conectividade

A configuração padrão utiliza **MQTT sem TLS**, em um broker público. Isso é adequado apenas para **demonstração ou ambiente controlado**. Não utilize esse mecanismo sem autenticação e segurança apropriada para controlar uma cancela real ou tratar dados sensíveis.

Quando a rede não está disponível, as tasks locais de sensores, controle e painel continuam podendo executar, mas a **autorização remota de saída depende da conexão MQTT**. O comportamento detalhado de reconexão depende dos componentes externos `wifi` e `my_mqtt`.

---

## 7. Exemplo de operação completa

Imagine que o estacionamento tenha três vagas reconhecidas como livres e nenhum carro registrado:

1. **Entrada:** o usuário pressiona Entrada. O sistema atribui **ID 1**, cobra inicialmente **R$ 5** e abre a cancela por 3 segundos.
2. **Ocupação:** o veículo cobre um dos LDRs. A leitura ADC cai, a vaga passa a **ocupada**, seu LED acende e o painel passa a indicar duas vagas livres.
3. **Permanência:** após dois períodos completos de 5 segundos, o total do ID 1 alcança **R$ 9**.
4. **Pagamento:** o usuário seleciona o ID 1 e pressiona Pagamento; o valor devido é registrado como pago e começa o prazo de **20 segundos**.
5. **Pedido de saída:** o usuário pressiona Saída e o sistema registra o pedido, se o MQTT estiver online.
6. **Decisão remota:** o operador envia **`LIBERAR 1`** no tópico de comandos.
7. **Liberação:** se as condições forem atendidas, o registro lógico do carro é zerado, a cancela abre e fecha automaticamente após aproximadamente 3 segundos.
8. **Vaga física livre:** quando o LDR deixar de estar coberto e a medição ultrapassar o limiar de liberação, a vaga volta a ser indicada como livre.

Esse exemplo ilustra o fluxo esperado. O tempo real de resposta pode variar conforme as tarefas, a leitura dos sensores e a comunicação de rede.

---

## 8. Estrutura de controle e timers: visão resumida

```text
[Botão Entrada] ----> Evento ENTRADA ----> Registrar ticket
                                          |
                                          v
                                       Cancela

[Botão SEL] --------> Evento SEL --------> Selecionar ticket

[Botão PAG] --------> Evento PAG --------> Registrar pagamento

[Botão SAÍDA] ------> Evento SAIDA ------> Solicitar decisão MQTT

[Comando MQTT] -----> Evento LIBERAR/BLOQUEIO
                                          |
                                          v
                                       Validar ID,
                                       pedido e saldo

[LDRs] ---> Leitura ADC periódica ---> Ocupação das vagas
                                          |
                                          v
                                     LEDs + OLED
```

O Software Timer não mantém uma task esperando ativamente pelos três segundos: ele vence, executa um callback curto e **notifica `task_fechamento`**, responsável pela operação de fechamento com acesso sincronizado ao estado compartilhado.

---

## 9. Diagnóstico de problemas comuns

| Sintoma | O que conferir |
|---|---|
| O projeto não encontra `wifi.h`, `my_mqtt.h` ou `oled.h` | Componentes externos ausentes ou não registrados no CMake |
| Não compila após baixar do GitHub | Versão do ESP-IDF, dependências locais, CMake da raiz e do `main/`, ambiente ESP-IDF corretamente ativado |
| Um LDR indica o estado invertido | Ordem do LDR e resistor no divisor, polaridade de leitura e valores do ADC |
| Vaga fica indefinida | O ADC ainda não ultrapassou um dos limiares de classificação |
| OLED não atualiza | Alimentação, SDA/SCL, disponibilidade do driver e inicialização do display |
| Sem conexão Wi-Fi | SSID, senha, sinal, compatibilidade da rede e callbacks do componente `wifi` |
| MQTT não recebe comandos | Broker/tópico de comando, inscrição confirmada, texto do comando e ID válido |
| Comando de saída não libera | Pedido de saída não registrado, ID inexistente, saldo pendente ou bloqueio remoto |
| Porta serial não encontrada | Cabo USB de dados, driver USB-serial, porta selecionada e conexão da placa |

---

## 10. Organização do trabalho e tecnologias utilizadas

**Hardware:** ESP32, LDRs, divisores resistivos, botões, LEDs, buzzer e OLED I²C.

**Firmware:** linguagem C, ESP-IDF, FreeRTOS, drivers de GPIO e ADC1, timers, NVS e comunicação Wi-Fi/MQTT.

**Mecanismos de sincronização:** interrupções GPIO, fila FreeRTOS de eventos, mutex, notificações diretas de tasks e Software Timer.

**Módulos principais:**

- `main.c`: integração do sistema e infraestrutura de tasks/periféricos.
- `controle.c/.h`: cadastro de tickets, tarifa, seleção, pagamento e decisão de saída.
- `comando.c/.h`: interpretação segura de comandos de texto recebidos pelo MQTT.
- `wifi`, `my_mqtt`, `oled`: componentes externos necessários à construção do projeto completo.

## 11. Documentação e referências úteis

- [Documentação oficial do ESP-IDF para ESP32](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/)
- [Instalação da extensão ESP-IDF no VS Code](https://docs.espressif.com/projects/vscode-esp-idf-extension/en/latest/installation.html)
- [Configuração de projetos na extensão ESP-IDF](https://docs.espressif.com/projects/vscode-esp-idf-extension/en/latest/configureproject.html)
- [Comandos de build e flash com `idf.py`](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/linux-macos-start-project.html)
- [Documentação do FreeRTOS](https://www.freertos.org/Documentation/)

---

## Autoria e contexto acadêmico

Desenvolvido como **projeto final da disciplina CEL080 — Software Embarcado**, da **Faculdade de Engenharia da Universidade Federal de Juiz de Fora (UFJF)**.

**Professor:** Leandro Manso.

**Integrantes:** preencher com nomes e, se desejado, links para seus perfis no GitHub.

**Nota:** este README descreve o firmware e as interfaces com base na versão final compartilhada. Os nomes de arquivos, a disponibilidade de componentes de terceiros e os valores efetivamente montados devem ser conferidos ao publicar o repositório.