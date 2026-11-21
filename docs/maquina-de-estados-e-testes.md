# DOMUS · máquina de estados e plano de testes

## Produto

O DOMUS é um carrinho vigia para casas de idosos e pessoas com deficiência visual. Ele faz uma ronda pela casa, evita obstáculos e avisa quando detecta gás. Se algum sensor falhar, ele avisa e entra em modo seguro.

## Requisitos

| # | Requisito | Como é atendido |
|---|---|---|
| R1 | Sensor e atuador ligados por lógica de decisão | O ultrassônico decide o movimento dos motores; o sensor de gás decide o buzzer |
| R2 | Pelo menos 3 estados | 10 estados na máquina principal (diagrama abaixo) |
| R3 | Interface com o usuário | LEDs verde, vermelho e azul, buzzer e Monitor Serial |
| R4 | Tratamento de ruído | Mediana de 3 leituras no ultrassônico, média móvel de 8 no gás e histerese nos dois |
| R5 | Tratamento de falhas | Ultrassônico sem eco (vermelho aceso, carrinho para) e sensor de gás fora da faixa (vermelho piscando) |
| R6 | Sem `delay()` bloqueante | Toda a temporização usa `millis()`; o `loop()` só chama tarefas curtas |
| R7 | Diferencial de produto | Alarme de gás, modo seguro em falha e saída automática de cantos |

## Máquina de estados

```mermaid
stateDiagram-v2
    [*] --> INICIANDO
    INICIANDO --> ANDANDO: 2 s (teste dos LEDs e bip)

    ANDANDO --> ESPERANDO_OBSTACULO: obstáculo a 30 cm ou menos
    ANDANDO --> PAUSA: andou 3 s
    PAUSA --> GIRANDO_180: 0,5 s (depois de andar)
    GIRANDO_180 --> PAUSA: 1,2 s
    PAUSA --> ANDANDO: 0,5 s (depois de girar)

    ESPERANDO_OBSTACULO --> ANDANDO: caminho livre (acima de 35 cm)
    ESPERANDO_OBSTACULO --> RECUANDO: obstáculo continua por 3 s
    RECUANDO --> GIRANDO_90: 0,4 s de ré
    GIRANDO_90 --> VERIFICANDO: 0,6 s
    VERIFICANDO --> ANDANDO: caminho livre
    VERIFICANDO --> GIRANDO_90: bloqueado e menos de 4 tentativas
    VERIFICANDO --> ENCURRALADO: bloqueado após 4 tentativas
    ENCURRALADO --> ANDANDO: caminho liberado
    ENCURRALADO --> RECUANDO: nova tentativa a cada 5 s

    FALHA_SENSOR --> ANDANDO: sensor voltou (3 ecos seguidos)
    note right of FALHA_SENSOR
        Qualquer estado (menos INICIANDO) vai para
        FALHA_SENSOR após 15 leituras sem eco
    end note
```

O alarme de gás roda em paralelo, sem travar a máquina principal:

```mermaid
stateDiagram-v2
    [*] --> GAS_NORMAL
    GAS_NORMAL --> GAS_ALARME: média acima de 450
    GAS_ALARME --> GAS_NORMAL: média abaixo de 400
    GAS_NORMAL --> GAS_FALHA: 10 leituras seguidas fora de 20 a 1010
    GAS_ALARME --> GAS_FALHA: 10 leituras seguidas fora de 20 a 1010
    GAS_FALHA --> GAS_NORMAL: leitura volta para a faixa
```

| Estado | Motores | LEDs |
|---|---|---|
| INICIANDO | parados | verde, vermelho e azul em sequência e bip |
| ANDANDO | frente | verde |
| PAUSA | parados | verde |
| GIRANDO_180 | giro no lugar | verde |
| ESPERANDO_OBSTACULO | parados | verde |
| RECUANDO | ré | verde |
| GIRANDO_90 | giro no lugar | verde |
| VERIFICANDO | parados | verde |
| ENCURRALADO | parados | azul |
| FALHA_SENSOR | parados | vermelho aceso |
| (paralelo) GAS_ALARME | não muda | buzzer intermitente |
| (paralelo) GAS_FALHA | não muda | vermelho piscando |

## Tratamento de ruído e de falhas

| Sensor | Ruído | Falha |
|---|---|---|
| Ultrassônico | Mede a cada 60 ms e usa a mediana das 3 últimas leituras, o que descarta um valor isolado errado. Histerese: entra em obstáculo a 30 cm e só libera acima de 35 cm. Leituras acima de 400 cm são limitadas a 400 | 15 leituras seguidas sem eco (cerca de 1 s) = sensor desconectado. O carrinho para e acende o vermelho. Volta sozinho depois de 3 ecos válidos |
| Gás | Lê a cada 200 ms e usa a média móvel das 8 últimas leituras. Histerese: liga o alarme acima de 450 e desliga abaixo de 400 | 10 leituras seguidas fora de 20 a 1010 (cerca de 2 s). Um resistor de pull-down no A0 faz o fio solto ler 0. Sem ele, o pino ficaria "flutuando" com valores aleatórios que pareceriam leituras normais |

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
| D12 | buzzer |
| A0 | saída do sensor de gás, com resistor de pull-down para o GND |

## Plano de testes (simulação no Tinkercad)

| # | Caso | Como simular | Resultado esperado | Resultado obtido |
|---|---|---|---|---|
| T1 | Inicialização | Iniciar a simulação | LEDs acendem em sequência, bip, depois ANDANDO | ✅ INICIANDO → ANDANDO |
| T2 | Rota normal | Sem objeto na frente | ANDANDO → PAUSA → GIRANDO_180 → PAUSA → ANDANDO, LED verde | ✅ motores a 231 RPM no mesmo sentido na ida e em sentidos opostos no giro |
| T3 | Obstáculo que sai | Objeto a 17 cm por cerca de 1 s e depois afastado | ESPERANDO_OBSTACULO e volta a ANDANDO sem desviar | ✅ |
| T4 | Histerese do obstáculo | Objeto a 34,7 cm | Não para (só entra em obstáculo a 30 cm) | ✅ seguiu andando |
| T5 | Encurralado | Objeto a 22 cm parado | RECUANDO, 4 × GIRANDO_90/VERIFICANDO, ENCURRALADO com LED azul | ✅ |
| T6 | Saída do canto | Afastar o objeto com o carrinho encurralado | Volta a ANDANDO e ao LED verde | ✅ |
| T7 | Gás detectado | Arrastar a nuvem de gás até o sensor | Média acima de 450, buzzer intermitente, rota continua | ✅ alarme em 454 (subiu até 703) |
| T8 | Histerese do gás | Afastar a nuvem | Alarme só desliga abaixo de 400 | ✅ desligou em 355 |
| T9 | Falha do ultrassônico | Remover o fio do ECHO | FALHA_SENSOR, vermelho aceso, motores parados | ✅ motores em 0 RPM |
| T10 | Falha do sensor de gás | Remover o fio de sinal do sensor de gás | Leitura 0, falha do gás, vermelho piscando, rota continua | ✅ leitura 0, motores girando |
| T11 | Recuperação do ultrassônico | Religar o fio do ECHO com o carrinho em falha | Volta a ANDANDO | ⏳ No Tinkercad não dá para religar com a simulação rodando; testar no hardware |

## Diferenças entre a simulação e o carrinho real

| Item | Tinkercad | Carrinho real |
|---|---|---|
| Ponte H | L293D | TB6612FNG (ou L298N) |
| Motores | motor de engrenagem de uso não profissional | motor DC amarelo com caixa de redução |
| Bateria | 9 V | 2 baterias 18650 em série (7,4 V) |
| Sensor de gás | sensor de 6 pinos com resistor de carga de 4,7 kΩ no A0 | módulo MQ com pino AO; colocar um resistor de 10 kΩ do A0 para o GND |
| Limite do gás | ar limpo marca cerca de 306 | medir o ar limpo no Monitor Serial e ajustar `GAS_LIGA_ALARME` e `GAS_DESLIGA_ALARME` |
