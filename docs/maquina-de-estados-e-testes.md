# DOMUS · máquina de estados e plano de testes

## Produto

O DOMUS é um carrinho vigia para casas de idosos e pessoas com deficiência visual. Ele faz uma ronda pela casa, evita obstáculos e avisa quando detecta gás. Um servo vira o sensor ultrassônico de um lado para o outro, para o carrinho enxergar também as diagonais e escolher o lado mais livre na hora de desviar. Um interruptor liga e desliga a ronda. Se algum sensor falhar, ele avisa e entra em modo seguro.

## Requisitos

| # | Requisito | Como é atendido |
|---|---|---|
| R1 | Sensor e atuador ligados por lógica de decisão | O ultrassônico decide o movimento dos motores e do servo; o sensor de gás decide o buzzer |
| R2 | Pelo menos 3 estados | 12 estados na máquina principal (diagrama abaixo) |
| R3 | Interface com o usuário | Interruptor liga/desliga, LEDs verde, vermelho e azul, buzzer e Monitor Serial |
| R4 | Tratamento de ruído | Mediana de 3 leituras no ultrassônico, média móvel de 8 no gás, histerese nos dois e debounce de 50 ms no interruptor |
| R5 | Tratamento de falhas | Ultrassônico sem eco (vermelho aceso, carrinho para), sensor de gás fora da faixa (vermelho piscando) e fio do interruptor solto (carrinho fica desligado) |
| R6 | Sem `delay()` bloqueante | Toda a temporização usa `millis()`, inclusive a varredura do servo; o `loop()` só chama tarefas curtas |
| R7 | Diferencial de produto | Alarme de gás que vigia até com o carrinho desligado, sensor que olha para os lados com o servo, modo seguro em falha e saída automática de cantos |

## Máquina de estados

```mermaid
stateDiagram-v2
    [*] --> INICIANDO: interruptor ligado
    [*] --> DESLIGADO: interruptor desligado
    INICIANDO --> ANDANDO: 2 s (teste dos LEDs e bip)

    ANDANDO --> ESPERANDO_OBSTACULO: obstáculo a 30 cm ou menos
    ANDANDO --> PAUSA: andou 3 s
    PAUSA --> GIRANDO_180: 0,5 s (depois de andar)
    GIRANDO_180 --> PAUSA: 1,2 s
    PAUSA --> ANDANDO: 0,5 s (depois de girar)

    ESPERANDO_OBSTACULO --> ANDANDO: caminho livre (acima de 35 cm)
    ESPERANDO_OBSTACULO --> RECUANDO: obstáculo continua por 3 s
    RECUANDO --> OLHANDO_ESQUERDA: 0,4 s de ré
    OLHANDO_ESQUERDA --> OLHANDO_DIREITA: servo a 160°, mede (0,6 s)
    OLHANDO_DIREITA --> VIRANDO: servo a 20°, mede; algum lado acima de 35 cm
    OLHANDO_DIREITA --> ENCURRALADO: os dois lados bloqueados
    VIRANDO --> ANDANDO: 0,6 s para o lado mais livre
    ENCURRALADO --> ANDANDO: caminho liberado
    ENCURRALADO --> RECUANDO: nova tentativa a cada 5 s

    FALHA_SENSOR --> ANDANDO: sensor voltou (3 ecos seguidos)
    DESLIGADO --> INICIANDO: interruptor ligado
    note right of FALHA_SENSOR
        Qualquer estado (menos INICIANDO e DESLIGADO)
        vai para FALHA_SENSOR após 15 leituras sem eco
    end note
    note left of DESLIGADO
        Qualquer estado vai para DESLIGADO
        quando o interruptor é desligado
    end note
```

O alarme de gás roda em paralelo, sem travar a máquina principal, e continua funcionando com o carrinho desligado:

```mermaid
stateDiagram-v2
    [*] --> GAS_NORMAL
    GAS_NORMAL --> GAS_ALARME: média acima de 450
    GAS_ALARME --> GAS_NORMAL: média abaixo de 400
    GAS_NORMAL --> GAS_FALHA: 10 leituras seguidas fora de 20 a 1010
    GAS_ALARME --> GAS_FALHA: 10 leituras seguidas fora de 20 a 1010
    GAS_FALHA --> GAS_NORMAL: leitura volta para a faixa
```

| Estado | Motores | Servo | LEDs |
|---|---|---|---|
| INICIANDO | parados | centro (90°) | verde, vermelho e azul em sequência e bip |
| DESLIGADO | parados | centro (90°) | apagados (o buzzer ainda apita se houver gás) |
| ANDANDO | frente | varre de 60° a 120° | verde |
| PAUSA | parados | centro | verde |
| GIRANDO_180 | giro no lugar | centro | verde |
| ESPERANDO_OBSTACULO | parados | centro | verde |
| RECUANDO | ré | centro | verde |
| OLHANDO_ESQUERDA | parados | 160° | verde |
| OLHANDO_DIREITA | parados | 20° | verde |
| VIRANDO | giro para o lado mais livre | centro | verde |
| ENCURRALADO | parados | centro | azul |
| FALHA_SENSOR | parados | centro | vermelho aceso |
| (paralelo) GAS_ALARME | não muda | não muda | buzzer intermitente |
| (paralelo) GAS_FALHA | não muda | não muda | vermelho piscando |

## Tratamento de ruído e de falhas

| Entrada | Ruído | Falha |
|---|---|---|
| Ultrassônico | Mede a cada 60 ms e usa a mediana das 3 últimas leituras, o que descarta um valor isolado errado. Histerese: entra em obstáculo a 30 cm e só libera acima de 35 cm. Leituras acima de 400 cm são limitadas a 400 | 15 leituras seguidas sem eco (cerca de 1 s) = sensor desconectado. O carrinho para e acende o vermelho. Volta sozinho depois de 3 ecos válidos |
| Gás | Lê a cada 200 ms e usa a média móvel das 8 últimas leituras. Histerese: liga o alarme acima de 450 e desliga abaixo de 400 | 10 leituras seguidas fora de 20 a 1010 (cerca de 2 s). Um resistor de pull-down no A0 faz o fio solto ler 0. Sem ele, o pino ficaria "flutuando" com valores aleatórios que pareceriam leituras normais |
| Interruptor | Debounce: a mudança só vale depois de 50 ms com o mesmo valor, o que ignora o "repique" dos contatos | O pino A1 usa o pull-up interno: o interruptor liga o A1 ao GND (LOW = ligado). Se o fio soltar, o pino lê HIGH e o carrinho fica desligado, nunca anda sozinho |
| Servo | O sensor só mede o lado depois de 0,6 s, tempo para o servo chegar e a mediana se renovar | — |

## Tabela de pinos

| Pino | Função |
|---|---|
| D2 | LED azul (resistor de 220 Ω) |
| D3 | LED vermelho (resistor de 220 Ω) |
| D4 | LED verde (resistor de 220 Ω) |
| D5 | ECHO do HC-SR04 |
| D6 | TRIG do HC-SR04 |
| D7 / D8 | ponte H, motor esquerdo |
| D9 / D10 | ponte H, motor direito |
| D11 | sinal do servo |
| D12 | buzzer |
| A0 | saída do sensor de gás, com resistor de pull-down para o GND |
| A1 | interruptor liga/desliga (o outro terminal no GND) |

## Plano de testes (simulação no Tinkercad)

| # | Caso | Como simular | Resultado esperado | Resultado obtido |
|---|---|---|---|---|
| T1 | Inicialização | Iniciar a simulação com o interruptor ligado | LEDs acendem em sequência, bip, depois ANDANDO | ✅ INICIANDO → ANDANDO |
| T2 | Rota normal | Sem objeto na frente | ANDANDO → PAUSA → GIRANDO_180 → PAUSA → ANDANDO, LED verde | ✅ motores a 231 RPM no mesmo sentido na ida e em sentidos opostos no giro |
| T3 | Varredura do servo | Observar o servo com o carrinho andando | Servo vai e volta entre 60° e 120° | ✅ |
| T4 | Obstáculo que sai | Objeto a 17 cm por cerca de 1 s e depois afastado | ESPERANDO_OBSTACULO e volta a ANDANDO sem desviar | ✅ |
| T5 | Histerese do obstáculo | Objeto a 34,7 cm | Não para (só entra em obstáculo a 30 cm) | ✅ seguiu andando |
| T6 | Encurralado | Objeto a 16 cm parado | RECUANDO → OLHANDO_ESQUERDA → OLHANDO_DIREITA → ENCURRALADO com LED azul | ✅ esquerda 16 cm, direita 16 cm, LED azul |
| T7 | Desvio para o lado livre | Afastar o objeto durante a ré | Mede os dois lados, VIRANDO para o mais livre, ANDANDO | ✅ esquerda 16 cm, direita 333 cm, VIRANDO → ANDANDO |
| T8 | Interruptor desligado | Mudar o interruptor para desligado com o carrinho andando | DESLIGADO, motores parados, LEDs apagados, servo no centro | ✅ motores em 0 RPM |
| T9 | Interruptor ligado | Mudar o interruptor de volta | INICIANDO e depois ANDANDO | ✅ |
| T10 | Gás detectado | Arrastar a nuvem de gás até o sensor | Média acima de 450, buzzer intermitente, rota continua | ✅ alarme em 454 (subiu até 703) |
| T11 | Histerese do gás | Afastar a nuvem | Alarme só desliga abaixo de 400 | ✅ desligou em 355 |
| T12 | Falha do ultrassônico | Remover o fio do ECHO | FALHA_SENSOR, vermelho aceso, motores parados | ✅ motores em 0 RPM |
| T13 | Falha do sensor de gás | Remover o fio de sinal do sensor de gás | Leitura 0, falha do gás, vermelho piscando, rota continua | ✅ leitura 0, motores girando |
| T14 | Recuperação do ultrassônico | Religar o fio do ECHO com o carrinho em falha | Volta a ANDANDO | ⏳ No Tinkercad não dá para religar com a simulação rodando; testar no hardware |

## Diferenças entre a simulação e o carrinho real

| Item | Tinkercad | Carrinho real |
|---|---|---|
| Ponte H | L293D | TB6612FNG (ou L298N) |
| Motores | motor de engrenagem de uso não profissional | motor DC amarelo com caixa de redução |
| Servo | micro servo | servo SG90 com o HC-SR04 preso no braço |
| Interruptor | interruptor deslizante | chave liga/desliga de 2 terminais |
| Bateria | 9 V | 2 baterias 18650 em série (7,4 V) |
| Sensor de gás | sensor de 6 pinos com resistor de carga de 4,7 kΩ no A0 | módulo MQ com pino AO; colocar um resistor de 10 kΩ do A0 para o GND |
| Limite do gás | ar limpo marca cerca de 306 | medir o ar limpo no Monitor Serial e ajustar `GAS_LIGA_ALARME` e `GAS_DESLIGA_ALARME` |

No carrinho real, o servo puxa picos de corrente ao se mexer. Se o Arduino reiniciar sozinho quando o servo vira, alimente o servo pelo 5V de um regulador separado (com o GND em comum) ou coloque um capacitor de 100 µF a 470 µF entre o 5V e o GND perto do servo.
