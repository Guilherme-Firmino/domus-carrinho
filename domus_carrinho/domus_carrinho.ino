// DOMUS - carrinho com 2 motores fazendo uma rota simples
// Rota: anda para a frente, gira 180 graus e volta, repetindo sem parar.
// Se o sensor ultrassonico detectar algo perto, ele para e espera o caminho liberar.
// Funciona com ponte H TB6612FNG (PWMA/PWMB/STBY no 5V) ou L298N (jumpers ENA/ENB).

// ==========================================
// AJUSTES RAPIDOS
// ==========================================

const unsigned long TEMPO_FRENTE   = 3000;  // ms andando para a frente em cada trecho
const unsigned long TEMPO_GIRO_180 = 1200;  // ms girando para dar meia-volta
const unsigned long PAUSA          = 500;   // ms parado entre um movimento e outro

const int  DISTANCIA_OBSTACULO = 30;  // cm: abaixo disso ele para
const int  LEITURAS_CONFIRMAR  = 2;   // leituras seguidas para confirmar obstaculo

// Se um motor girar ao contrario, troque false por true
const bool INVERTER_ESQUERDO = false;
const bool INVERTER_DIREITO  = false;

// ==========================================
// PINOS
// ==========================================

// Ponte H
#define IN1 7   // motor esquerdo
#define IN2 8
#define IN3 10  // motor direito
#define IN4 9

// Sensor ultrassonico HC-SR04
#define TRIG_PIN 6
#define ECHO_PIN 5

void setup() {

  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  parar();

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  Serial.begin(9600);
  Serial.println("DOMUS iniciando...");

  delay(2000);
}

void loop() {

  Serial.println(">> Indo para a frente");
  andarFrente(TEMPO_FRENTE);
  delay(PAUSA);

  Serial.println(">> Meia-volta");
  girarDireita();
  delay(TEMPO_GIRO_180);
  parar();
  delay(PAUSA);
}

// ==========================================
// ANDAR PARA A FRENTE COM SEGURANCA
// So conta o tempo enquanto esta andando: se parar por
// causa de um obstaculo, completa o trecho depois.
// ==========================================

void andarFrente(unsigned long tempo) {

  unsigned long andou  = 0;
  unsigned long antes  = millis();
  int  leiturasPerto   = 0;
  bool esperando       = false;

  frente();

  while (andou < tempo) {

    long distancia = medirDistancia();

    if (distancia > 0 && distancia <= DISTANCIA_OBSTACULO) {
      leiturasPerto++;
    } else {
      leiturasPerto = 0;
    }

    unsigned long agora = millis();

    if (leiturasPerto >= LEITURAS_CONFIRMAR) {
      if (!esperando) {
        parar();
        esperando = true;
        Serial.print(">> Obstaculo a ");
        Serial.print(distancia);
        Serial.println(" cm: esperando");
      }
    } else {
      if (esperando) {
        frente();
        esperando = false;
        Serial.println(">> Caminho livre");
      } else {
        andou += agora - antes;
      }
    }

    antes = agora;
    delay(60);  // o HC-SR04 precisa de 60 ms entre medidas
  }

  parar();
}

// ==========================================
// MEDIR DISTANCIA
// ==========================================

long medirDistancia() {

  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);

  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);

  digitalWrite(TRIG_PIN, LOW);

  long duracao = pulseIn(ECHO_PIN, HIGH, 30000);

  // Sem resposta
  if (duracao == 0) {
    return 0;
  }

  return (duracao * 0.0343) / 2;
}

// ==========================================
// MOTORES
// sentido: 1 = frente, -1 = tras, 0 = parado
// ==========================================

void motorEsquerdo(int sentido) {

  if (INVERTER_ESQUERDO) sentido = -sentido;

  digitalWrite(IN1, sentido > 0 ? HIGH : LOW);
  digitalWrite(IN2, sentido < 0 ? HIGH : LOW);
}

void motorDireito(int sentido) {

  if (INVERTER_DIREITO) sentido = -sentido;

  digitalWrite(IN3, sentido > 0 ? HIGH : LOW);
  digitalWrite(IN4, sentido < 0 ? HIGH : LOW);
}

void mover(int esquerdo, int direito) {
  motorEsquerdo(esquerdo);
  motorDireito(direito);
}

void frente()        { mover( 1,  1); }
void tras()          { mover(-1, -1); }
void girarDireita()  { mover( 1, -1); }
void girarEsquerda() { mover(-1,  1); }
void parar()         { mover( 0,  0); }
