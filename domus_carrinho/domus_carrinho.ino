// DOMUS - carrinho com 2 motores, rota simples e avisos
// Rota: anda para a frente, gira 180 graus e volta, repetindo sem parar.
//
// LED verde    : tudo funcionando
// LED vermelho : falha - o sensor ultrassonico parou de responder (fio solto, sensor ruim)
// LED azul     : encurralado - tem obstaculo em todas as direcoes
// Buzzer       : apita enquanto o sensor de gas detectar gas
//
// Funciona com ponte H TB6612FNG (PWMA/PWMB/STBY no 5V) ou L298N (jumpers ENA/ENB).
// No Tinkercad a ponte H e o chip L293D.

// ==========================================
// AJUSTES RAPIDOS
// ==========================================

const unsigned long TEMPO_FRENTE   = 3000;  // ms andando para a frente em cada trecho
const unsigned long TEMPO_GIRO_180 = 1200;  // ms girando para dar meia-volta
const unsigned long TEMPO_GIRO_90  = 600;   // ms girando 90 graus (usado para sair de um canto)
const unsigned long TEMPO_RE       = 400;   // ms de re antes de tentar sair
const unsigned long PAUSA          = 500;   // ms parado entre um movimento e outro

const int DISTANCIA_OBSTACULO = 30;               // cm: abaixo disso tem obstaculo
const int LEITURAS_CONFIRMAR  = 2;                // leituras seguidas para confirmar obstaculo
const unsigned long TEMPO_ESPERA_OBSTACULO = 3000; // ms esperando o obstaculo sair antes de desviar
const unsigned long TEMPO_NOVA_TENTATIVA   = 5000; // ms entre tentativas quando esta encurralado

// O sensor responde 0 quando nao recebe o eco. Muitas leituras 0 seguidas = falha.
// Em lugares muito abertos (mais de 4 m sem parede) aumente este numero.
const int LEITURAS_FALHA = 15;  // cerca de 1 segundo

// Valor do sensor de gas (0 a 1023) a partir do qual o buzzer apita.
// No Tinkercad o ar limpo marca cerca de 350. No carrinho real, veja o valor
// normal no Monitor Serial e coloque um pouco acima.
const int LIMITE_GAS = 450;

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

// Avisos
#define LED_AZUL      2
#define LED_VERMELHO  3
#define LED_VERDE     4
#define BUZZER        12
#define SENSOR_GAS    A0

// ==========================================
// ESTADO DO CARRINHO
// ==========================================

#define ESTADO_OK          0
#define ESTADO_FALHA       1
#define ESTADO_ENCURRALADO 2

int estado = ESTADO_OK;
int leiturasSemResposta = 0;

void setup() {

  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  parar();

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  pinMode(LED_VERDE, OUTPUT);
  pinMode(LED_VERMELHO, OUTPUT);
  pinMode(LED_AZUL, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  Serial.begin(9600);
  Serial.println("DOMUS iniciando...");

  // Teste rapido dos avisos: acende cada LED e da um bip
  digitalWrite(LED_VERDE, HIGH);    delay(300);
  digitalWrite(LED_VERMELHO, HIGH); delay(300);
  digitalWrite(LED_AZUL, HIGH);     delay(300);
  tone(BUZZER, 1000, 150);
  delay(600);

  mostrarEstado(ESTADO_OK);
  delay(1000);
}

void loop() {

  Serial.println(">> Indo para a frente");
  andarFrente(TEMPO_FRENTE);
  esperar(PAUSA);

  Serial.println(">> Meia-volta");
  girarDireita();
  esperar(TEMPO_GIRO_180);
  parar();
  esperar(PAUSA);
}

// ==========================================
// LEDS DE ESTADO
// ==========================================

void mostrarEstado(int novoEstado) {

  estado = novoEstado;

  digitalWrite(LED_VERDE,    estado == ESTADO_OK          ? HIGH : LOW);
  digitalWrite(LED_VERMELHO, estado == ESTADO_FALHA       ? HIGH : LOW);
  digitalWrite(LED_AZUL,     estado == ESTADO_ENCURRALADO ? HIGH : LOW);
}

// ==========================================
// ANDAR PARA A FRENTE COM SEGURANCA
// So conta o tempo enquanto esta andando.
// ==========================================

void andarFrente(unsigned long tempo) {

  unsigned long andou   = 0;
  unsigned long antes   = millis();
  unsigned long inicioObstaculo = 0;
  int  leiturasPerto    = 0;
  bool esperando        = false;
  bool parado           = false;

  frente();

  while (andou < tempo) {

    long distancia = lerDistancia();
    unsigned long agora = millis();

    // Falha no sensor: fica parado com o LED vermelho ate ele voltar
    if (estado == ESTADO_FALHA) {
      if (!parado) {
        parar();
        parado = true;
      }
      antes = agora;
      esperar(200);
      continue;
    }

    if (parado) {
      parado = false;
      if (!esperando) frente();
    }

    if (distancia > 0 && distancia <= DISTANCIA_OBSTACULO) {
      leiturasPerto++;
    } else {
      leiturasPerto = 0;
    }

    if (leiturasPerto >= LEITURAS_CONFIRMAR) {

      if (!esperando) {
        parar();
        esperando = true;
        inicioObstaculo = agora;
        Serial.print(">> Obstaculo a ");
        Serial.print(distancia);
        Serial.println(" cm: esperando");

      } else if (agora - inicioObstaculo >= TEMPO_ESPERA_OBSTACULO) {
        // O obstaculo nao saiu: tenta achar outro caminho
        if (!tentarSair()) {
          ficarEncurralado();
        }
        esperando = false;
        leiturasPerto = 0;
        frente();
        agora = millis();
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
    esperar(60);  // o HC-SR04 precisa de 60 ms entre medidas
  }

  parar();
}

// ==========================================
// SAIR DE UM CANTO
// Da re e gira 90 graus ate 4 vezes procurando caminho livre.
// ==========================================

bool tentarSair() {

  Serial.println(">> Tentando sair");

  tras();
  esperar(TEMPO_RE);
  parar();
  esperar(200);

  for (int i = 0; i < 4; i++) {

    girarDireita();
    esperar(TEMPO_GIRO_90);
    parar();
    esperar(300);

    if (caminhoLivre()) {
      Serial.println(">> Achou caminho livre");
      return true;
    }
  }

  return false;
}

void ficarEncurralado() {

  Serial.println(">> ENCURRALADO: obstaculo em todas as direcoes");
  mostrarEstado(ESTADO_ENCURRALADO);
  parar();

  // Fica parado com o LED azul e tenta de novo de tempos em tempos
  while (true) {
    esperar(TEMPO_NOVA_TENTATIVA);
    if (caminhoLivre() || tentarSair()) {
      break;
    }
  }

  Serial.println(">> Saiu do canto");
  mostrarEstado(ESTADO_OK);
}

bool caminhoLivre() {

  long a = lerDistancia();
  esperar(60);
  long b = lerDistancia();

  // 0 = nada perto (sem eco)
  bool livreA = (a == 0 || a > DISTANCIA_OBSTACULO);
  bool livreB = (b == 0 || b > DISTANCIA_OBSTACULO);

  return livreA && livreB;
}

// ==========================================
// SENSOR ULTRASSONICO
// ==========================================

long lerDistancia() {

  long distancia = medirDistancia();

  if (distancia == 0) {
    leiturasSemResposta++;
    if (leiturasSemResposta >= LEITURAS_FALHA && estado != ESTADO_FALHA) {
      Serial.println(">> FALHA: sensor ultrassonico sem resposta");
      mostrarEstado(ESTADO_FALHA);
    }
  } else {
    leiturasSemResposta = 0;
    if (estado == ESTADO_FALHA) {
      Serial.println(">> Sensor voltou a responder");
      mostrarEstado(ESTADO_OK);
    }
  }

  return distancia;
}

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
// SENSOR DE GAS E BUZZER
// Roda o tempo todo dentro de esperar(), sem travar o carrinho.
// ==========================================

void atualizarAlarmeGas() {

  static unsigned long ultimaLeitura = 0;
  static unsigned long ultimoBip     = 0;
  static unsigned long ultimoAviso   = 0;
  static bool temGas     = false;
  static bool somLigado  = false;

  unsigned long agora = millis();

  if (agora - ultimaLeitura >= 200) {
    ultimaLeitura = agora;

    int valor = analogRead(SENSOR_GAS);
    bool gasAgora = valor > LIMITE_GAS;

    if (gasAgora != temGas) {
      temGas = gasAgora;
      Serial.print(temGas ? ">> GAS DETECTADO: " : ">> Gas normalizado: ");
      Serial.println(valor);
      if (!temGas) {
        noTone(BUZZER);
        somLigado = false;
      }
    }

    // Mostra o valor de vez em quando para ajudar a ajustar o LIMITE_GAS
    if (agora - ultimoAviso >= 2000) {
      ultimoAviso = agora;
      Serial.print("Gas: ");
      Serial.println(valor);
    }
  }

  // Bip intermitente enquanto tiver gas
  if (temGas && agora - ultimoBip >= 250) {
    ultimoBip = agora;
    somLigado = !somLigado;
    if (somLigado) {
      tone(BUZZER, 1000);
    } else {
      noTone(BUZZER);
    }
  }
}

// Espera sem deixar de vigiar o gas
void esperar(unsigned long ms) {

  unsigned long inicio = millis();

  while (millis() - inicio < ms) {
    atualizarAlarmeGas();
    delay(10);
  }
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
