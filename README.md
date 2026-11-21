# DOMUS · carrinho

Código do carrinho do projeto DOMUS, um robô de monitoramento feito com Arduino para a feira de ciências.

O carrinho tem 2 motores e faz uma rota simples: anda para a frente, gira 180° e volta, repetindo sem parar. Ele também avisa o que está acontecendo com LEDs e um buzzer:

| Aviso | Quando acontece |
|---|---|
| LED verde | tudo funcionando |
| LED vermelho | falha: o sensor ultrassônico parou de responder (fio solto ou sensor com defeito). O carrinho para até o sensor voltar |
| LED azul | encurralado: tem obstáculo na frente e, depois de dar ré e girar 90° quatro vezes, não achou saída. Ele tenta de novo a cada 5 s |
| Buzzer | apita enquanto o sensor de gás detectar gás |

Se um obstáculo aparecer a menos de 30 cm, o carrinho para e espera 3 s. Se continuar lá, ele tenta achar outro caminho.

O projeto ainda está em evolução e desenvolvimento.

## Peças

- Arduino Uno
- Ponte H TB6612FNG ou L298N
- 2 motores de engrenagem (motor DC amarelo com caixa de redução) com rodas
- Sensor ultrassônico HC-SR04
- Sensor de gás (módulo MQ)
- 3 LEDs (verde, vermelho e azul) com resistores de 220 Ω
- Buzzer
- 2 baterias 18650 em série (7,4 V) para os motores
- Chave liga/desliga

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
| D12 | + do buzzer |
| A0 | AO do sensor de gás |
| 5V | VCC do HC-SR04, do sensor de gás e da ponte H |
| GND | GND comum (Arduino, ponte H, sensores, − dos LEDs, − do buzzer e − das baterias) |

**TB6612FNG:** VM nas baterias (pela chave), VCC no 5V, STBY, PWMA e PWMB no 5V, motores em AO e BO.

**L298N:** 12V nas baterias (pela chave), GND nas baterias e no GND do Arduino, jumpers de ENA e ENB encaixados, motores em OUT1/OUT2 e OUT3/OUT4.

## Ajustes

No topo do `domus_carrinho.ino`:

| Constante | O que muda |
|---|---|
| `TEMPO_FRENTE` | quanto tempo ele anda em cada trecho (ms) |
| `TEMPO_GIRO_180` | tempo de giro para dar meia-volta (ms); ajuste até ele virar 180° no seu piso |
| `TEMPO_GIRO_90` | tempo de giro de 90° usado para sair de um canto (ms) |
| `DISTANCIA_OBSTACULO` | distância em cm em que ele considera obstáculo |
| `LEITURAS_FALHA` | quantas leituras sem eco seguidas acendem o LED vermelho |
| `LIMITE_GAS` | valor do sensor de gás (0 a 1023) a partir do qual o buzzer apita |
| `INVERTER_ESQUERDO` / `INVERTER_DIREITO` | inverte um motor que esteja girando ao contrário |

O Monitor Serial (9600) mostra cada etapa da rota, os avisos e o valor do sensor de gás a cada 2 s. Use esse valor para ajustar o `LIMITE_GAS`: deixe um pouco acima do valor em ar limpo.

## Como gravar

1. Abra a pasta `domus_carrinho` na Arduino IDE.
2. Escolha a placa **Arduino Uno** e a porta.
3. Clique em Carregar, com as rodas suspensas. Ao ligar, os 3 LEDs acendem em sequência e o buzzer dá um bip, para testar os avisos.

## Simulação

O circuito completo também está montado no Tinkercad, com fios coloridos por função: vermelho 5V, preto GND, laranja bateria, amarelo comandos dos motores, verde motores, azul sensor ultrassônico, roxo LEDs e buzzer, turquesa sensor de gás. No Tinkercad a ponte H é o chip L293D, ligado nos mesmos pinos do Arduino, e os motores são o "Motor de engrenagem de uso não profissional", que gira a cerca de 230 RPM na simulação.
