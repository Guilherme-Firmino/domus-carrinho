// =====================================================================
// DOMUS - carrinho vigia com rota, desvio de obstaculos e alarme de gas
// =====================================================================
//
// O carrinho anda para a frente, da meia-volta e repete a rota.
// Enquanto anda, um servo vira o sensor ultrassonico de um lado para o
// outro para enxergar obstaculos tambem nas diagonais. Se aparecer um
// obstaculo ele para e espera. Se o obstaculo nao sair, ele da re, olha
// para a esquerda e para a direita com o servo e vira para o lado mais
// livre. Em paralelo, vigia o gas.
//
// Interruptor liga/desliga (chave no A1) - so desliga os motores:
//   ligado     : o carrinho faz a ronda
//   desligado  : os motores param e o servo volta ao centro. O sistema de
//                gas continua funcionando inteiro: sensor, buzzer e LEDs do
//                gas (verde piscando devagar = vigiando o gas, vermelho
//                piscando = falha no sensor de gas)
//   Ao ligar a energia, o teste dos avisos roda sempre, com o interruptor
//   ligado ou desligado.
//
// Avisos para o usuario:
//   LED verde            : tudo funcionando
//   LED verde piscando devagar: interruptor desligado; so o gas e vigiado
//   LED vermelho aceso   : falha no sensor ultrassonico (sem eco); o carrinho para
//   LED vermelho piscando: falha no sensor de gas (leitura fora da faixa)
//   LED azul             : encurralado (obstaculo na frente e dos dois lados)
//   Buzzer intermitente  : gas detectado (tambem com o interruptor desligado)
//   Monitor Serial 9600  : mostra cada mudanca de estado e o valor do gas
//
// Toda a temporizacao usa millis(): nenhum delay() na logica principal.
// O loop() so chama tarefas curtas que voltam logo:
//   lerInterruptor() -> lerUltrassonico() -> lerGas() -> maquinaDeEstados()
//   -> atualizarServo() -> atualizarBuzzer() -> atualizarLeds()
//
// Chassi de 3 rodas:
//   - 2 rodas traseiras, cada uma com o seu motor (tracao diferencial)
//   - 1 roda boba (rodizio que gira livre) na frente, embaixo do sensor
//   A "frente" do carrinho e o lado da roda boba.
//
//   Para girar, uma roda traseira vai para a frente e a outra para tras.
//   O carrinho gira em torno do meio do eixo traseiro, entao a traseira
//   fica quase parada e a frente (sensor e roda boba) faz um arco. Por isso:
//   - depois de virar 90 graus o sensor fica DIST_EIXO_SENSOR cm mais perto
//     do lado para onde virou; um lado so conta como livre se tiver essa
//     folga a mais (DIST_LADO_LIVRE)
//   - sem arrastar 4 pneus de lado, o giro e mais rapido que num carrinho
//     de 4 rodas: os tempos de giro sao menores
//   - a roda boba precisa de um instante parada para se alinhar quando o
//     movimento muda (giro -> frente): ha uma PAUSA depois de cada giro
//
// No carrinho real a ponte H e TB6612FNG ou L298N. No Tinkercad e o L293D.
// =====================================================================

#include <Servo.h>   // biblioteca padrao do Arduino para servomotores


// ==========================================
// AJUSTES
// ==========================================

// Rota e movimentos (ms)
// Os tempos de giro sao um ponto de partida para 2 rodas + roda boba:
// calibre no seu piso ate o carrinho virar 180 e 90 graus.
const unsigned long TEMPO_FRENTE         = 3000;  // trecho andando para a frente
const unsigned long TEMPO_GIRO_180       = 800;   // meia-volta em torno do eixo traseiro
const unsigned long TEMPO_GIRO_90        = 400;   // virada para o lado escolhido
const unsigned long TEMPO_RE             = 400;   // re antes de olhar os lados
const unsigned long TEMPO_PAUSA          = 500;   // parado entre movimentos (a roda boba se alinha)
const unsigned long TEMPO_OLHAR          = 600;   // servo virar e o sensor medir de novo
const unsigned long TEMPO_ESPERA_OBST    = 3000;  // esperando o obstaculo sair antes de desviar
const unsigned long TEMPO_NOVA_TENTATIVA = 5000;  // encurralado: intervalo entre tentativas
const unsigned long TEMPO_INICIANDO      = 2000;  // teste dos LEDs e do buzzer ao ligar

// Servo que vira o sensor (graus)
const int SERVO_CENTRO      = 90;
const int SERVO_ESQUERDA    = 160;   // olhar para a esquerda
const int SERVO_DIREITA     = 20;    // olhar para a direita
const int VARREDURA_MIN     = 60;    // varredura enquanto anda: de 60 a 120 graus
const int VARREDURA_MAX     = 120;
const int PASSO_VARREDURA   = 5;     // graus por passo
const unsigned long INTERVALO_SERVO = 40;   // ms entre passos da varredura

// Sensor ultrassonico
const int  DIST_OBSTACULO     = 30;   // cm: obstaculo a esta distancia ou menos
const int  DIST_LIVRE         = 35;   // cm: histerese, so libera acima disto
const int  DIST_MAXIMA        = 400;  // cm: alcance do HC-SR04; acima disto = nada na frente
const unsigned long INTERVALO_ULTRASSOM = 60;  // ms entre medidas (exigencia do HC-SR04)
const int  LEITURAS_FALHA     = 15;   // leituras seguidas sem eco = sensor com falha (~1 s)
const int  LEITURAS_RECUPERA  = 3;    // leituras seguidas com eco para sair da falha

// Geometria do chassi de 3 rodas
// Distancia do meio do eixo das rodas traseiras ate a frente do sensor
// ultrassonico (cm). Medir no carrinho montado.
const int  DIST_EIXO_SENSOR   = 15;
// Ao virar 90 graus em torno do eixo traseiro, o sensor anda DIST_EIXO_SENSOR
// para o lado da virada. O lado so serve se, depois disso, ainda sobrar
// mais que DIST_LIVRE na frente.
const int  DIST_LADO_LIVRE    = DIST_LIVRE + DIST_EIXO_SENSOR;   // 50 cm

// Sensor de gas (0 a 1023)
const int  GAS_LIGA_ALARME    = 450;  // media acima disto liga o alarme
const int  GAS_DESLIGA_ALARME = 400;  // histerese: so desliga abaixo disto
const int  GAS_MIN_VALIDO     = 20;   // abaixo disto: sensor desligado ou fio solto
const int  GAS_MAX_VALIDO     = 1010; // acima disto: curto ou leitura saturada
const int  LEITURAS_FALHA_GAS = 10;   // leituras seguidas fora da faixa = falha (~2 s)
const unsigned long INTERVALO_GAS = 200; // ms entre leituras do gas

// Interruptor
const unsigned long TEMPO_DEBOUNCE = 50;  // ms com o mesmo valor para aceitar a mudanca

// Com frente() as duas rodas traseiras tem que empurrar o carrinho para o
// lado da roda boba. Se uma girar ao contrario, troque false por true.
const bool INVERTER_ESQUERDO = false;
const bool INVERTER_DIREITO  = false;


// ==========================================
// PINOS
// ==========================================

// Esquerda e direita olhando o carrinho por tras, com a roda boba na frente
#define IN1 7          // ponte H, motor da roda traseira esquerda
#define IN2 8
#define IN3 10         // ponte H, motor da roda traseira direita
#define IN4 9

#define TRIG_PIN 6     // HC-SR04
#define ECHO_PIN 5

#define PINO_SERVO    11
#define INTERRUPTOR   A1   // usado como entrada digital, com pull-up interno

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
  DESLIGADO,            // interruptor desligado: motores parados; o sistema de gas continua
  ANDANDO,              // segue para a frente; o servo varre o caminho
  PAUSA,                // parado um instante entre movimentos; a roda boba se alinha
  GIRANDO_180,          // meia-volta no fim do trecho, em torno do eixo traseiro
  ESPERANDO_OBSTACULO,  // parado, esperando o obstaculo sair
  RECUANDO,             // da re antes de olhar os lados
  OLHANDO_ESQUERDA,     // servo vira o sensor para a esquerda e mede
  OLHANDO_DIREITA,      // servo vira o sensor para a direita e mede
  VIRANDO,              // vira 90 graus para o lado mais livre, em torno do eixo traseiro
  ENCURRALADO,          // frente bloqueada e nenhum lado com folga: LED azul, tenta de novo depois
  FALHA_SENSOR          // ultrassonico sem resposta: LED vermelho, parado
};

const char* NOME_ESTADO[] = {
  "INICIANDO", "DESLIGADO", "ANDANDO", "PAUSA", "GIRANDO_180",
  "ESPERANDO_OBSTACULO", "RECUANDO", "OLHANDO_ESQUERDA", "OLHANDO_DIREITA",
  "VIRANDO", "ENCURRALADO", "FALHA_SENSOR"
};

Estado estado = INICIANDO;
Estado depoisDaPausa = GIRANDO_180;   // para onde a PAUSA vai
unsigned long inicioEstado = 0;       // millis() em que o estado atual comecou
unsigned long tempoAndado  = 0;       // tempo ja percorrido no trecho atual
unsigned long ultimoTickAndando = 0;
int  distEsquerda = 0;                // medidas feitas ao olhar os lados
int  distDireita  = 0;
bool virarParaEsquerda = false;       // lado escolhido para desviar


// ==========================================
// DADOS DOS SENSORES E ATUADORES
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

// Interruptor com debounce
bool ligado = false;
int  leituraAnterior = HIGH;
unsigned long ultimaMudanca = 0;

// Servo
Servo servoSensor;
int  anguloServo = SERVO_CENTRO;
int  anguloAlvo  = SERVO_CENTRO;
bool varrendo    = false;
int  sentidoVarredura = 1;
unsigned long ultimoPassoServo = 0;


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
  pinMode(INTERRUPTOR, INPUT_PULLUP);  // fechado = LOW = ligado

  parar();
  servoSensor.attach(PINO_SERVO);
  servoSensor.write(SERVO_CENTRO);

  Serial.begin(9600);
  Serial.println("DOMUS iniciando...");

  // Le o interruptor uma vez. O teste dos avisos roda sempre ao ligar a
  // energia, porque LEDs e buzzer servem ao gas mesmo com a ronda desligada;
  // no fim do teste o carrinho vai para ANDANDO ou DESLIGADO.
  leituraAnterior = digitalRead(INTERRUPTOR);
  ligado = (leituraAnterior == LOW);

  mudarEstado(INICIANDO);
}

void loop() {
  lerInterruptor();
  lerUltrassonico();
  lerGas();
  maquinaDeEstados();
  atualizarServo();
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

  // Acao de entrada de cada estado: motores e servo
  varrendo = false;
  switch (novo) {
    case ANDANDO:
      ultimoTickAndando = millis();
      varrendo = true;                         // servo varre enquanto anda
      frente();
      break;
    case GIRANDO_180:
      apontarServo(SERVO_CENTRO);
      girarDireita();
      break;
    case RECUANDO:
      apontarServo(SERVO_CENTRO);
      tras();
      break;
    case OLHANDO_ESQUERDA:
      apontarServo(SERVO_ESQUERDA);
      parar();
      break;
    case OLHANDO_DIREITA:
      apontarServo(SERVO_DIREITA);
      parar();
      break;
    case VIRANDO:
      apontarServo(SERVO_CENTRO);
      if (virarParaEsquerda) girarEsquerda(); else girarDireita();
      break;
    default:                                   // estados parados
      apontarServo(SERVO_CENTRO);
      parar();
      break;
  }
}

unsigned long tempoNoEstado() {
  return millis() - inicioEstado;
}

void maquinaDeEstados() {

  // O interruptor manda nos motores: desligado, o carrinho para.
  // O INICIANDO ja tem os motores parados e termina o teste antes.
  // O gas nao passa por aqui: lerGas() e o buzzer rodam sempre.
  if (!ligado && estado != DESLIGADO && estado != INICIANDO) {
    mudarEstado(DESLIGADO);
    return;
  }

  // Falha no ultrassonico: sem saber o que tem na frente, nao pode andar
  if (sensorFalhou && estado != FALHA_SENSOR &&
      estado != INICIANDO && estado != DESLIGADO) {
    mudarEstado(FALHA_SENSOR);
    return;
  }

  switch (estado) {

    case INICIANDO:
      if (tempoNoEstado() >= TEMPO_INICIANDO) {
        if (ligado) {
          tempoAndado = 0;
          mudarEstado(ANDANDO);
        } else {
          mudarEstado(DESLIGADO);             // so o gas fica vigiando
        }
      }
      break;

    case DESLIGADO:
      if (ligado) {
        mudarEstado(INICIANDO);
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
        mudarEstado(RECUANDO);
      }
      break;

    case RECUANDO:
      if (tempoNoEstado() >= TEMPO_RE) {
        mudarEstado(OLHANDO_ESQUERDA);
      }
      break;

    case OLHANDO_ESQUERDA:
      if (tempoNoEstado() >= TEMPO_OLHAR) {
        distEsquerda = distanciaFiltrada;
        Serial.print("   esquerda: ");
        Serial.print(distEsquerda);
        Serial.println(" cm");
        mudarEstado(OLHANDO_DIREITA);
      }
      break;

    case OLHANDO_DIREITA:
      if (tempoNoEstado() >= TEMPO_OLHAR) {
        distDireita = distanciaFiltrada;
        Serial.print("   direita: ");
        Serial.print(distDireita);
        Serial.println(" cm");

        // Vira para o lado mais livre. Como o giro e em torno do eixo traseiro,
        // o lado precisa da folga extra do sensor (DIST_LADO_LIVRE); se nenhum
        // tiver, encurralado.
        if (distEsquerda > DIST_LADO_LIVRE || distDireita > DIST_LADO_LIVRE) {
          virarParaEsquerda = (distEsquerda >= distDireita);
          mudarEstado(VIRANDO);
        } else {
          Serial.print("   nenhum lado acima de ");
          Serial.print(DIST_LADO_LIVRE);
          Serial.println(" cm");
          mudarEstado(ENCURRALADO);
        }
      }
      break;

    case VIRANDO:
      if (tempoNoEstado() >= TEMPO_GIRO_90) {
        tempoAndado = 0;                      // nova direcao, novo trecho
        depoisDaPausa = ANDANDO;              // para antes de seguir: uma roda
        mudarEstado(PAUSA);                   // inverte e a roda boba se alinha
      }
      break;

    case ENCURRALADO:
      if (!temObstaculo && tempoNoEstado() >= TEMPO_OLHAR) {
        tempoAndado = 0;
        mudarEstado(ANDANDO);                 // alguem tirou o obstaculo
      } else if (tempoNoEstado() >= TEMPO_NOVA_TENTATIVA) {
        mudarEstado(RECUANDO);                // olha os lados de novo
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
// INTERRUPTOR LIGA/DESLIGA
// Desliga so os motores: sensor de gas, buzzer e LEDs do gas continuam.
// Debounce: so aceita a mudanca depois de 50 ms com o mesmo valor.
// Com pull-up, um fio solto le HIGH = desligado (o carrinho fica parado).
// ==========================================

void lerInterruptor() {

  int leitura = digitalRead(INTERRUPTOR);

  if (leitura != leituraAnterior) {
    ultimaMudanca = millis();
    leituraAnterior = leitura;
  }

  if (millis() - ultimaMudanca >= TEMPO_DEBOUNCE) {
    bool novo = (leitura == LOW);
    if (novo != ligado) {
      ligado = novo;
      Serial.println(ligado ? "   interruptor LIGADO"
                            : "   interruptor DESLIGADO: motores parados, gas vigiando");
    }
  }
}


// ==========================================
// SERVO DO SENSOR
// Andando: varre de 60 a 120 graus, um passo a cada 40 ms.
// Nos outros estados: fica no angulo pedido (centro, esquerda ou direita).
// ==========================================

void apontarServo(int angulo) {
  anguloAlvo = angulo;
}

void atualizarServo() {

  unsigned long agora = millis();

  if (varrendo) {
    if (agora - ultimoPassoServo < INTERVALO_SERVO) return;
    ultimoPassoServo = agora;

    anguloAlvo += sentidoVarredura * PASSO_VARREDURA;
    if (anguloAlvo >= VARREDURA_MAX) { anguloAlvo = VARREDURA_MAX; sentidoVarredura = -1; }
    if (anguloAlvo <= VARREDURA_MIN) { anguloAlvo = VARREDURA_MIN; sentidoVarredura =  1; }
  }

  if (anguloAlvo != anguloServo) {
    anguloServo = anguloAlvo;
    servoSensor.write(anguloServo);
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
// Continua funcionando mesmo com o interruptor desligado.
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

  if (alarmeGas) {
    // Bip intermitente: 250 ms ligado, 250 ms desligado. Vale em qualquer
    // estado, com o interruptor desligado e ate durante o teste inicial.
    querSom = (millis() / 250) % 2 == 0;
  } else if (estado == INICIANDO) {
    // Bip curto no teste inicial
    unsigned long t = tempoNoEstado();
    querSom = (t >= 1200 && t < 1350);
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
  bool piscar = (millis() / 500) % 2 == 0;            // 0,5 s aceso, 0,5 s apagado

  if (estado == INICIANDO) {
    // Acende um LED por vez para mostrar que todos funcionam
    unsigned long t = tempoNoEstado();
    verde    = t < 400;
    vermelho = t >= 400 && t < 800;
    azul     = t >= 800 && t < 1200;
  } else if (estado == DESLIGADO) {
    // Motores desligados, sistema de gas ligado: so os LEDs do gas.
    // Verde piscando devagar = vigiando o gas; vermelho piscando = falha no gas.
    bool piscarDevagar = (millis() / 1000) % 2 == 0;  // 1 s aceso, 1 s apagado
    vermelho = gasFalhou && piscar;
    verde    = !gasFalhou && piscarDevagar;
  } else {
    vermelho = sensorFalhou || (gasFalhou && piscar);
    azul     = (estado == ENCURRALADO);
    verde    = !sensorFalhou && !gasFalhou && !azul;
  }

  digitalWrite(LED_VERDE,    verde    ? HIGH : LOW);
  digitalWrite(LED_VERMELHO, vermelho ? HIGH : LOW);
  digitalWrite(LED_AZUL,     azul     ? HIGH : LOW);
}


// ==========================================
// MOTORES DAS RODAS TRASEIRAS
// sentido: 1 = frente, -1 = tras, 0 = parado
// A roda boba da frente nao tem motor: so acompanha o movimento.
// Girar: uma roda para a frente e a outra para tras; o carrinho gira em
// torno do meio do eixo traseiro e a frente faz um arco.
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
