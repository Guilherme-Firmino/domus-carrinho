# DOMUS · carrinho

Código do carrinho do projeto DOMUS, um robô de monitoramento feito com Arduino para a feira de ciências.

Nesta versão o carrinho tem 2 motores e faz uma rota simples: anda para a frente, gira 180° e volta, repetindo sem parar. Se o sensor ultrassônico detectar algo a menos de 30 cm, ele para e espera o caminho liberar antes de continuar.

O projeto ainda está em evolução e desenvolvimento.

## Peças

- Arduino Uno
- Ponte H TB6612FNG ou L298N
- 2 motores DC com rodas
- Sensor ultrassônico HC-SR04
- 2 baterias 18650 em série (7,4 V) para os motores
- Chave liga/desliga

## Ligações

| Arduino | Ligado em |
|---|---|
| D7 / D8 | ponte H, motor esquerdo (AIN1/AIN2 ou IN1/IN2) |
| D10 / D9 | ponte H, motor direito (BIN1/BIN2 ou IN3/IN4) |
| D6 | TRIG do HC-SR04 |
| D5 | ECHO do HC-SR04 |
| 5V | VCC do HC-SR04 e da ponte H |
| GND | GND comum (Arduino, ponte H, sensor e − das baterias) |

**TB6612FNG:** VM nas baterias (pela chave), VCC no 5V, STBY, PWMA e PWMB no 5V, motores em AO e BO.

**L298N:** 12V nas baterias (pela chave), GND nas baterias e no GND do Arduino, jumpers de ENA e ENB encaixados, motores em OUT1/OUT2 e OUT3/OUT4.

## Ajustes

No topo do `domus_carrinho.ino`:

| Constante | O que muda |
|---|---|
| `TEMPO_FRENTE` | quanto tempo ele anda em cada trecho (ms) |
| `TEMPO_GIRO_180` | tempo de giro para dar meia-volta (ms); ajuste até ele virar exatamente 180° no seu piso |
| `DISTANCIA_OBSTACULO` | distância em cm em que ele para |
| `INVERTER_ESQUERDO` / `INVERTER_DIREITO` | inverte um motor que esteja girando ao contrário |

## Como gravar

1. Abra a pasta `domus_carrinho` na Arduino IDE.
2. Escolha a placa **Arduino Uno** e a porta.
3. Clique em Carregar, com as rodas suspensas.

O Monitor Serial (9600) mostra cada etapa da rota e quando ele para por causa de um obstáculo.
