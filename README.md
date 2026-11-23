# DOMUS · carrinho

Código do carrinho do projeto DOMUS, um robô vigia feito com Arduino para casas de idosos e pessoas com deficiência visual.

O carrinho faz uma ronda: anda para a frente, dá meia-volta e repete. Enquanto anda, um servo vira o sensor ultrassônico de um lado para o outro para enxergar também as diagonais. Se aparecer um obstáculo, ele para e espera. Se o obstáculo não sair, ele dá ré, olha para a esquerda e para a direita com o servo e vira para o lado mais livre. Ao mesmo tempo, vigia o gás do ambiente. Um interruptor liga e desliga a ronda.

O firmware é uma máquina de estados com temporização por `millis()`, sem `delay()` na lógica principal. Os estados, o tratamento de ruído e de falhas e o plano de testes estão em [docs/maquina-de-estados-e-testes.md](docs/maquina-de-estados-e-testes.md).

O projeto ainda está em evolução e desenvolvimento.

## Avisos para o usuário

| Aviso | Significado |
|---|---|
| LEDs em sequência e um bip ao ligar | teste dos avisos |
| Tudo apagado e carrinho parado | interruptor desligado. O alarme de gás continua vigiando |
| LED verde | tudo funcionando |
| LED vermelho aceso | o sensor ultrassônico parou de responder (fio solto ou sensor com defeito). O carrinho para até o sensor voltar |
| LED vermelho piscando | o sensor de gás está com leitura fora da faixa (fio solto ou sem alimentação). O carrinho continua a ronda |
| LED azul | encurralado: olhou para os dois lados com o servo e os dois estavam bloqueados. Tenta de novo a cada 5 s |
| Buzzer intermitente | gás detectado |
| Monitor Serial (9600) | mostra cada mudança de estado e o valor do gás a cada 2 s |

## Peças

- Arduino Uno
- Ponte H TB6612FNG ou L298N
- 2 motores de engrenagem (motor DC amarelo com caixa de redução) com rodas
- Sensor ultrassônico HC-SR04
- Servo SG90 (vira o sensor ultrassônico)
- Sensor de gás (módulo MQ) e resistor de 10 kΩ de pull-down
- 3 LEDs (verde, vermelho e azul) com resistores de 220 Ω
- Buzzer
- 2 baterias 18650 em série (7,4 V) para os motores
- Chave liga/desliga para a ronda (no A1)
- Chave liga/desliga das baterias

## Ligações

| Arduino | Ligado em |
|---|---|
| D7 / D8 | ponte H, motor esquerdo (AIN1/AIN2 ou IN1/IN2) |
| D10 / D9 | ponte H, motor direito (BIN1/BIN2 ou IN3/IN4) |
| D6 | TRIG do HC-SR04 |
| D5 | ECHO do HC-SR04 |
| D4 | LED verde (pelo resistor de 220 Ω) |
| D3 | LED vermelho (pelo resistor de 220 Ω) |
| D2 | LED azul (pelo resistor de 220 Ω) |
| D11 | sinal do servo (fio laranja ou amarelo) |
| D12 | + do buzzer |
| A0 | AO do sensor de gás, e um resistor de 10 kΩ do A0 para o GND |
| A1 | um terminal da chave da ronda; o outro terminal vai no GND |
| 5V | VCC do HC-SR04, do sensor de gás, do servo e da ponte H |
| GND | GND comum (Arduino, ponte H, sensores, − dos LEDs, − do buzzer e − das baterias) |

O resistor do A0 para o GND (pull-down) é o que permite detectar o fio do sensor de gás solto: sem ele, o pino fica "flutuando" e lê valores aleatórios que parecem normais.

A chave da ronda usa o pull-up interno do A1: fechada, liga o A1 ao GND e o carrinho anda. Se o fio soltar, o pino lê HIGH e o carrinho fica desligado, nunca sai andando sozinho.

O servo puxa picos de corrente. Se o Arduino reiniciar quando o servo vira, coloque um capacitor de 100 µF a 470 µF entre o 5V e o GND perto do servo, ou alimente o servo por um regulador de 5 V separado com o GND em comum.

**TB6612FNG:** VM nas baterias (pela chave), VCC no 5V, STBY, PWMA e PWMB no 5V, motores em AO e BO.

**L298N:** 12V nas baterias (pela chave), GND nas baterias e no GND do Arduino, jumpers de ENA e ENB encaixados, motores em OUT1/OUT2 e OUT3/OUT4.

## Ajustes

No topo do `domus_carrinho.ino`:

| Constante | O que muda |
|---|---|
| `TEMPO_FRENTE` | tempo de cada trecho para a frente (ms) |
| `TEMPO_GIRO_180` | tempo da meia-volta (ms); ajuste até virar 180° no seu piso |
| `TEMPO_GIRO_90` | tempo da virada para o lado mais livre (ms) |
| `SERVO_ESQUERDA` / `SERVO_DIREITA` | ângulos do servo para olhar cada lado; troque se o servo olhar para o lado errado |
| `VARREDURA_MIN` / `VARREDURA_MAX` | faixa de ângulos da varredura enquanto anda |
| `TEMPO_ESPERA_OBST` | quanto tempo ele espera o obstáculo sair antes de desviar (ms) |
| `DIST_OBSTACULO` / `DIST_LIVRE` | distância que conta como obstáculo e distância para liberar (histerese, em cm) |
| `LEITURAS_FALHA` | leituras seguidas sem eco que acendem o vermelho |
| `GAS_LIGA_ALARME` / `GAS_DESLIGA_ALARME` | valores do gás (0 a 1023) que ligam e desligam o alarme |
| `INVERTER_ESQUERDO` / `INVERTER_DIREITO` | invertem um motor que esteja girando ao contrário |

Para calibrar o gás, veja no Monitor Serial o valor em ar limpo e coloque `GAS_LIGA_ALARME` um pouco acima dele e `GAS_DESLIGA_ALARME` entre os dois.

## Como gravar

1. Abra a pasta `domus_carrinho` na Arduino IDE.
2. Escolha a placa **Arduino Uno** e a porta.
3. Clique em Carregar, com as rodas suspensas.

## Simulação

O circuito completo está montado no Tinkercad, com fios coloridos por função: vermelho 5V, preto GND, laranja bateria, amarelo comandos dos motores, verde motores, azul sensor ultrassônico, roxo LEDs e buzzer, turquesa sensor de gás, rosa sinal do servo, marrom interruptor. No Tinkercad a ponte H é o chip L293D, ligado nos mesmos pinos do Arduino, e os motores são o "Motor de engrenagem de uso não profissional".
