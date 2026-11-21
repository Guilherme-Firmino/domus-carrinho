// =====================================================================
// DOMUS - carrinho vigia com rota, desvio de obstaculos e alarme de gas
// =====================================================================
//
// O carrinho anda para a frente, da meia-volta e repete a rota.
// Se aparecer um obstaculo ele para, espera e, se o obstaculo nao sair,
// da re e gira procurando outro caminho. Em paralelo, vigia o gas.
//
// Avisos para o usuario:
//   LED verde            : tudo funcionando
//   LED vermelho aceso   : falha no sensor ultrassonico (sem eco); o carrinho para
//   LED vermelho piscando: falha no sensor de gas (leitura fora da faixa)
//   LED azul             : encurralado (obstaculo em todas as direcoes)
//   Buzzer intermitente  : gas detectado
//   Monitor Serial 9600  : mostra cada mudanca de estado e o valor do gas
//
// Toda a temporizacao usa millis(): nenhum delay() na logica principal.
// O loop() so chama tarefas curtas que voltam logo:
//   lerUltrassonico() -> lerGas() -> maquinaDeEstados() -> buzzer -> LEDs
//
// No carrinho real a ponte H e TB6612FNG ou L298N. No Tinkercad e o L293D.
// =====================================================================


// ==========================================
// AJUSTES
// ==========================================

// Rota e movimentos (ms)
const unsigned long TEMPO_FRENTE        = 3000;  // trecho andando para a frente
const unsigned long TEMPO_GIRO_180      = 1200;  // meia-volta
const unsigned long TEMPO_GIRO_90       = 600;   // giro usado para procurar saida
const unsigned long TEMPO_RE            = 400;   // re antes de procurar saida
const unsigned long TEMPO_PAUSA         = 500;   // parado entre movimentos
const unsigned long TEMPO_VERIFICAR     = 400;   // parado, esperando leituras novas antes de decidir
const unsigned long TEMPO_ESPERA_OBST   = 3000;  // esperando o obstaculo sair antes de desviar
const unsigned long TEMPO_NOVA_TENTATIVA = 5000; // encurralado: intervalo entre tentativas
const unsigned long TEMPO_INICIANDO     = 2000;  // teste dos LEDs e do buzzer ao ligar

// Sensor ultrassonico
const int  DIST_OBSTACULO     = 30;   // cm: obstaculo a esta distancia ou menos
const int  DIST_LIVRE         = 35;   // cm: histerese, so libera acima disto
const int  DIST_MAXIMA        = 400;  // cm: alcance do HC-SR04; acima disto = nada na frente
const unsigned long INTERVALO_ULTRASSOM = 60;  // ms entre medidas (exigencia do HC-SR04)
const int  LEITURAS_FALHA     = 15;   // leituras seguidas sem eco = sensor com falha (~1 s)
const int  LEITURAS_RECUPERA  = 3;    // leituras seguidas com eco para sair da falha
const int  MAX_TENTATIVAS     = 4;    // giros de 90 graus antes de declarar encurralado

// Sensor de gas (0 a 1023)
const int  GAS_LIGA_ALARME    = 450;  // media acima disto liga o alarme
const int  GAS_DESLIGA_ALARME = 400;  // histerese: so desliga abaixo disto
const int  GAS_MIN_VALIDO     = 20;   // abaixo disto: sensor desligado ou fio solto
const int  GAS_MAX_VALIDO     = 1010; // acima disto: curto ou leitura saturada
const int  LEITURAS_FALHA_GAS = 10;   // leituras seguidas fora da faixa = falha (~2 s)
const unsigned long INTERVALO_GAS = 200; // ms entre leituras do gas

// Se um motor girar ao contrario, troque false por true
const bool INVERTER_ESQUERDO = false;
const bool INVERTER_DIREITO  = false;


// ==========================================
// PINOS
// ==========================================

#define IN1 7          // ponte H, motor esquerdo
#define IN2 8
#define IN3 10         // ponte H, motor direito
#define IN4 9

#define TRIG_PIN 6     // HC-SR04
#define ECHO_PIN 5

#define LED_AZUL      2
#define LED_VERMELHO  3
#define LED_VERDE     4
#define BUZZER        12
#define SENSOR_GAS    A0


// ==========================================
// MAQUINA DE ESTADOS DO CARRINHO
// ==========================================

enum Estado {
  INICIANDO,            // testa LEDs e buzzer
  ANDANDO,              // segue para a frente na rota
  PAUSA,                // parado um instante entre movimentos
  GIRANDO_180,          // meia-volta no fim do trecho
  ESPERANDO_OBSTACULO,  // parado, esperando o obstaculo sair
  RECUANDO,             // da re antes de procurar outro caminho
  GIRANDO_90,           // gira 90 graus procurando saida
  VERIFICANDO,          // parado, confere se o caminho ficou livre
  ENCURRALADO,          // sem saida: LED azul, tenta de novo depois
  FALHA_SENSOR          // ultrassonico sem resposta: LED vermelho, parado
};

const char* NOME_ESTADO[] = {
  "INICIANDO", "ANDANDO", "PAUSA", "GIRANDO_180", "ESPERANDO_OBSTACULO",
  "RECUANDO", "GIRANDO_90", "VERIFICANDO", "ENCURRALADO", "FALHA_SENSOR"
};

Estado estado = INICIANDO;
Estado depoisDaPausa = GIRANDO_180;   // para onde a PAUSA vai
unsigned long inicioEstado = 0;       // millis() em que o estado atual comecou
unsigned long tempoAndado  = 0;       // tempo ja percorrido no trecho atual
unsigned long ultimoTickAndando = 0;
int tentativas = 0;                   // giros de 90 graus ja feitos


// ==========================================
// DADOS DOS SENSORES
// ==========================================

// Ultrassonico: filtro de mediana de 3 leituras
int  bufferDist[3] = {DIST_MAXIMA, DIST_MAXIMA, DIST_MAXIMA};
int  posBuffer = 0;
int  distanciaFiltrada = DIST_MAXIMA;
bool temObstaculo = false;
int  semEcoSeguidas = 0;
int  comEcoSeguidas = 0;
bool sensorFalhou = false;
unsigned long ultimaMedida = 0;

// Gas: media movel de 8 leituras
const int N_MEDIA_GAS = 8;
int  bufferGas[N_MEDIA_GAS];
int  posGas = 0;
long somaGas = 0;
bool bufferGasCheio = false;
int  mediaGas = 0;
int  foraDaFaixaSeguidas = 0;
bool gasFalhou = false;
bool alarmeGas = false;
unsigned long ultimaLeituraGas = 0;
unsigned long ultimoAvisoGas = 0;


void setup() {

  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(LED_VERDE, OUTPUT);
  pinMode(LED_VERMELHO, OUTPUT);
  pinMode(LED_AZUL, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  parar();
  Serial.begin(9600);
  Serial.println("DOMUS iniciando...");

  mudarEstado(INICIANDO);
}

void loop() {
  lerUltrassonico();
  lerGas();
  maquinaDeEstados();
  atualizarBuzzer();
  atualizarLeds();
}


// ==========================================
// TRANSICOES
// ==========================================

// Recebe int (e nao Estado) porque o compilador do Tinkercad declara as
// funcoes no topo do arquivo, antes de o tipo Estado existir.
void mudarEstado(int novo) {

  estado = (Estado)novo;
  inicioEstado = millis();

  Serial.print(">> ");
  Serial.println(NOME_ESTADO[novo]);

  // Acao de entrada de cada estado: decide o que os motores fazem
  switch (novo) {
    case ANDANDO:
      ultimoTickAndando = millis();
      frente();
      break;
    case GIRANDO_180:
    case GIRANDO_90:
      girarDireita();
      break;
    case RECUANDO:
      tras();
      break;
    default:
      parar();
      break;
  }
}

unsigned long tempoNoEstado() {
  return millis() - inicioEstado;
}

void maquinaDeEstados() {

  // Falha no ultrassonico vale em qualquer estado (menos no teste inicial):
  // sem saber o que tem na frente, o carrinho nao pode andar.
  if (sensorFalhou && estado != FALHA_SENSOR && estado != INICIANDO) {
    mudarEstado(FALHA_SENSOR);
    return;
  }

  switch (estado) {

    case INICIANDO:
      if (tempoNoEstado() >= TEMPO_INICIANDO) {
        tempoAndado = 0;
        mudarEstado(ANDANDO);
      }
      break;

    case ANDANDO: {
      unsigned long agora = millis();
      tempoAndado += agora - ultimoTickAndando;   // so conta enquanto anda
      ultimoTickAndando = agora;

      if (temObstaculo) {
        Serial.print("   obstaculo a ");
        Serial.print(distanciaFiltrada);
        Serial.println(" cm");
        mudarEstado(ESPERANDO_OBSTACULO);
      } else if (tempoAndado >= TEMPO_FRENTE) {
        tempoAndado = 0;
        depoisDaPausa = GIRANDO_180;
        mudarEstado(PAUSA);
      }
      break;
    }

    case PAUSA:
      if (tempoNoEstado() >= TEMPO_PAUSA) {
        mudarEstado(depoisDaPausa);
      }
      break;

    case GIRANDO_180:
      if (tempoNoEstado() >= TEMPO_GIRO_180) {
        depoisDaPausa = ANDANDO;
        mudarEstado(PAUSA);
      }
      break;

    case ESPERANDO_OBSTACULO:
      if (!temObstaculo) {
        mudarEstado(ANDANDO);                 // continua o trecho de onde parou
      } else if (tempoNoEstado() >= TEMPO_ESPERA_OBST) {
        tentativas = 0;
        mudarEstado(RECUANDO);
      }
      break;

    case RECUANDO:
      if (tempoNoEstado() >= TEMPO_RE) {
        mudarEstado(GIRANDO_90);
      }
      break;

    case GIRANDO_90:
      if (tempoNoEstado() >= TEMPO_GIRO_90) {
        mudarEstado(VERIFICANDO);
      }
      break;

    case VERIFICANDO:
      // Espera algumas leituras novas antes de decidir
      if (tempoNoEstado() >= TEMPO_VERIFICAR) {
        if (!temObstaculo) {
          tempoAndado = 0;                    // nova direcao, novo trecho
          mudarEstado(ANDANDO);
        } else {
          tentativas++;
          if (tentativas < MAX_TENTATIVAS) {
            mudarEstado(GIRANDO_90);
          } else {
            mudarEstado(ENCURRALADO);
          }
        }
      }
      break;

    case ENCURRALADO:
      if (!temObstaculo) {
        tempoAndado = 0;
        mudarEstado(ANDANDO);                 // alguem tirou o obstaculo
      } else if (tempoNoEstado() >= TEMPO_NOVA_TENTATIVA) {
        tentativas = 0;
        mudarEstado(RECUANDO);                // tenta de novo
      }
      break;

    case FALHA_SENSOR:
      if (!sensorFalhou) {
        Serial.println("   sensor ultrassonico voltou a responder");
        mudarEstado(ANDANDO);
      }
      break;
  }
}


// ==========================================
// SENSOR ULTRASSONICO
// Mede a cada 60 ms, filtra com mediana de 3 e aplica histerese.
// ==========================================

void lerUltrassonico() {

  unsigned long agora = millis();
  if (agora - ultimaMedida < INTERVALO_ULTRASSOM) return;
  ultimaMedida = agora;

  long cm = medirDistancia();

  // Deteccao de falha: muitas leituras seguidas sem eco
  if (cm == 0) {
    semEcoSeguidas++;
    comEcoSeguidas = 0;
    if (semEcoSeguidas >= LEITURAS_FALHA && !sensorFalhou) {
      sensorFalhou = true;
      Serial.println("   FALHA: sensor ultrassonico sem resposta");
    }
    cm = DIST_MAXIMA;          // sem eco tambem significa "nada perto"
  } else {
    semEcoSeguidas = 0;
    comEcoSeguidas++;
    if (sensorFalhou && comEcoSeguidas >= LEITURAS_RECUPERA) {
      sensorFalhou = false;
    }
  }

  // Valor fora da faixa do sensor e limitado ao alcance maximo
  if (cm > DIST_MAXIMA) cm = DIST_MAXIMA;

  // Filtro de mediana: descarta uma leitura isolada errada
  bufferDist[posBuffer] = cm;
  posBuffer = (posBuffer + 1) % 3;
  distanciaFiltrada = mediana3(bufferDist[0], bufferDist[1], bufferDist[2]);

  // Histerese: entra em "obstaculo" a 30 cm e so sai acima de 35 cm
  if (!temObstaculo && distanciaFiltrada <= DIST_OBSTACULO) {
    temObstaculo = true;
  } else if (temObstaculo && distanciaFiltrada > DIST_LIVRE) {
    temObstaculo = false;
  }
}

// Disparo do HC-SR04. pulseIn espera no maximo 25 ms (cerca de 4 m).
long medirDistancia() {

  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duracao = pulseIn(ECHO_PIN, HIGH, 25000);
  if (duracao == 0) return 0;              // sem eco

  return (duracao * 0.0343) / 2;
}

int mediana3(int a, int b, int c) {
  if ((a <= b && b <= c) || (c <= b && b <= a)) return b;
  if ((b <= a && a <= c) || (c <= a && a <= b)) return a;
  return c;
}


// ==========================================
// SENSOR DE GAS
// Le a cada 200 ms, faz media movel de 8 leituras, aplica histerese
// e detecta leitura fora da faixa (sensor desligado ou em curto).
// ==========================================

void lerGas() {

  unsigned long agora = millis();
  if (agora - ultimaLeituraGas < INTERVALO_GAS) return;
  ultimaLeituraGas = agora;

  // O A0 tem um resistor de pull-down: se o fio do sensor soltar ou o sensor
  // ficar sem alimentacao, a leitura cai para perto de 0 e vira falha.
  int bruto = analogRead(SENSOR_GAS);

  // Falha: leitura fora da faixa por varias vezes seguidas
  if (bruto < GAS_MIN_VALIDO || bruto > GAS_MAX_VALIDO) {
    foraDaFaixaSeguidas++;
    if (foraDaFaixaSeguidas >= LEITURAS_FALHA_GAS && !gasFalhou) {
      gasFalhou = true;
      alarmeGas = false;                    // leitura nao e confiavel
      Serial.print("   FALHA: sensor de gas fora da faixa, fio solto? (");
      Serial.print(bruto);
      Serial.println(")");
    }
    return;                                 // nao entra na media
  }

  foraDaFaixaSeguidas = 0;
  if (gasFalhou) {
    gasFalhou = false;
    Serial.println("   sensor de gas voltou ao normal");
  }

  // Media movel
  if (!bufferGasCheio && posGas == 0) {
    for (int i = 0; i < N_MEDIA_GAS; i++) bufferGas[i] = bruto;
    somaGas = (long)bruto * N_MEDIA_GAS;
    bufferGasCheio = true;
  }
  somaGas -= bufferGas[posGas];
  bufferGas[posGas] = bruto;
  somaGas += bruto;
  posGas = (posGas + 1) % N_MEDIA_GAS;
  mediaGas = somaGas / N_MEDIA_GAS;

  // Histerese do alarme
  if (!alarmeGas && mediaGas > GAS_LIGA_ALARME) {
    alarmeGas = true;
    Serial.print("   GAS DETECTADO: ");
    Serial.println(mediaGas);
  } else if (alarmeGas && mediaGas < GAS_DESLIGA_ALARME) {
    alarmeGas = false;
    Serial.print("   gas normalizado: ");
    Serial.println(mediaGas);
  }

  // Valor a cada 2 s, para calibrar o limite
  if (agora - ultimoAvisoGas >= 2000) {
    ultimoAvisoGas = agora;
    Serial.print("   Gas: ");
    Serial.println(mediaGas);
  }
}


// ==========================================
// INTERFACE: BUZZER E LEDS
// ==========================================

void atualizarBuzzer() {

  static bool somLigado = false;
  bool querSom = false;

  if (estado == INICIANDO) {
    // Bip curto no teste inicial
    unsigned long t = tempoNoEstado();
    querSom = (t >= 1200 && t < 1350);
  } else if (alarmeGas) {
    // Bip intermitente: 250 ms ligado, 250 ms desligado
    querSom = (millis() / 250) % 2 == 0;
  }

  if (querSom && !somLigado) {
    tone(BUZZER, 1000);
    somLigado = true;
  } else if (!querSom && somLigado) {
    noTone(BUZZER);
    somLigado = false;
  }
}

void atualizarLeds() {

  bool verde = false, vermelho = false, azul = false;

  if (estado == INICIANDO) {
    // Acende um LED por vez para mostrar que todos funcionam
    unsigned long t = tempoNoEstado();
    verde    = t < 400;
    vermelho = t >= 400 && t < 800;
    azul     = t >= 800 && t < 1200;
  } else {
    bool piscar = (millis() / 500) % 2 == 0;

    vermelho = sensorFalhou || (gasFalhou && piscar);
    azul     = (estado == ENCURRALADO);
    verde    = !sensorFalhou && !gasFalhou && !azul;
  }

  digitalWrite(LED_VERDE,    verde    ? HIGH : LOW);
  digitalWrite(LED_VERMELHO, vermelho ? HIGH : LOW);
  digitalWrite(LED_AZUL,     azul     ? HIGH : LOW);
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
void parar()         { mover( 0,  0); }
