// =====================================================================
// DOMUS - carrinho vigia com rota, desvio de obstaculos e alarme de gas
// Documentação do código: comentários explicativos de cada módulo, variável e função.
// Apenas comentários foram acrescentados; instruções e valores originais foram preservados.
// Protótipo didático: as leituras analógicas e os LEDs não certificam a segurança do ambiente.
// O alarme de gás não substitui um detector certificado; não é uma medição de concentração em ppm.
// =====================================================================
//
// O carrinho anda para a frente, olha os lados, da meia-volta para o
// lado com espaco e repete a rota.
// Enquanto anda, um servo vira o sensor ultrassonico de um lado para o
// outro para enxergar obstaculos tambem nas diagonais. Se aparecer um
// obstaculo ele para e espera. Se o obstaculo nao sair, ele da re, olha
// para a esquerda e para a direita com o servo e vira para o lado mais
// livre. Se nenhum lado tiver folga para seguir, da meia-volta e volta
// pelo caminho por onde veio. Em paralelo, vigia o gas.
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
//   LED azul             : encurralado (frente e lados bloqueados e a
//                          meia-volta ja falhou 2 vezes sem conseguir andar)
//   Buzzer intermitente  : gas detectado (tambem com o interruptor desligado)
//   Monitor Serial 9600  : mostra cada mudanca de estado e o valor do gas
//
// Nota: pulseIn() pode bloquear por até 25 ms e há pequenos delayMicroseconds() no disparo.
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

// Biblioteca utilizada para comandar o ângulo do servomotor.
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
const unsigned long TEMPO_OLHAR          = 700;   // servo virar e o sensor medir de novo
const unsigned long TEMPO_SERVO_ASSENTAR = 250;   // ms para o servo chegar e parar de tremer
const unsigned long TEMPO_ANDOU_DE_VERDADE = 1000; // andou isso livre: zera as meias-voltas
const unsigned long TEMPO_ESPERA_OBST    = 3000;  // esperando o obstaculo sair antes de desviar
const unsigned long TEMPO_NOVA_TENTATIVA = 5000;  // encurralado: intervalo entre tentativas
const unsigned long TEMPO_INICIANDO      = 2000;  // teste dos LEDs e do buzzer ao ligar

// Servo que vira o sensor (graus)
const int SERVO_CENTRO      = 90;  // Posição central do sensor: 90 graus.
const int SERVO_ESQUERDA    = 160;   // olhar para a esquerda
const int SERVO_DIREITA     = 20;    // olhar para a direita
const int VARREDURA_MIN     = 60;    // varredura enquanto anda: de 60 a 120 graus
const int VARREDURA_MAX     = 120;  // Limite superior da varredura automática.
const int PASSO_VARREDURA   = 5;     // graus por passo
const unsigned long INTERVALO_SERVO = 40;   // ms entre passos da varredura

// Sensor ultrassonico
const int  DIST_OBSTACULO     = 30;   // cm: obstaculo a esta distancia ou menos
const int  DIST_LIVRE         = 35;   // cm: histerese, so libera acima disto
const int  DIST_MAXIMA        = 400;  // cm: alcance do HC-SR04; acima disto = nada na frente
const int  DIST_MINIMA        = 3;    // cm: abaixo disto e ruido (o HC-SR04 nao mede < 2 cm)
const int  TAM_FILTRO         = 5;    // mediana de 5: ignora ate 2 leituras erradas em 5
const unsigned long INTERVALO_ULTRASSOM = 60;  // ms entre medidas (exigencia do HC-SR04)
// Nota: ausência de eco também pode ocorrer em espaço aberto; a flag indica o critério do código, não um diagnóstico conclusivo.
const int  LEITURAS_FALHA     = 15;   // leituras seguidas sem eco = sensor com falha (~1 s)
const int  LEITURAS_RECUPERA  = 3;    // leituras seguidas com eco para sair da falha

// Diagnostico: mostra no Monitor Serial, a cada 0,5 s, a distancia que o
// sensor esta medindo e o angulo do servo. Serve para descobrir se ele esta
// "vendo" o chao ou a roda boba. Depois de resolver, troque para false.
const bool MOSTRAR_DISTANCIA  = true;  // Ativa a exibição periódica das distâncias no Monitor Serial.
const unsigned long INTERVALO_MOSTRAR = 500;  // Intervalo de 500 ms entre mensagens de diagnóstico.

// Geometria do chassi de 3 rodas
// Distancia do meio do eixo das rodas traseiras ate a frente do sensor
// ultrassonico (cm). Medir no carrinho montado.
const int  DIST_EIXO_SENSOR   = 15;  // Distância estimada entre o eixo traseiro e o sensor, em centímetros.
// Ao virar 90 graus em torno do eixo traseiro, o sensor anda DIST_EIXO_SENSOR
// para o lado da virada. O lado so serve se, depois disso, ainda sobrar
// mais que DIST_LIVRE na frente.
const int  DIST_LADO_LIVRE    = DIST_LIVRE + DIST_EIXO_SENSOR;   // 50 cm
// Na meia-volta a frente do carrinho faz um arco para o lado do giro.
// O lado so serve para girar se tiver pelo menos esta folga.
const int  DIST_GIRO_LIVRE    = DIST_EIXO_SENSOR + 10;           // 25 cm
const int  MAX_MEIAS_VOLTAS   = 2;    // meias-voltas seguidas sem andar antes de desistir

// Sensor de gas (0 a 1023)
// Os limites são valores brutos do conversor analógico; não representam limites de exposição.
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
const bool INVERTER_ESQUERDO = false;  // Mantém o sentido lógico original do motor esquerdo quando false.
const bool INVERTER_DIREITO  = false;  // Mantém o sentido lógico original do motor direito quando false.


// ==========================================
// PINOS
// ==========================================

// Esquerda e direita olhando o carrinho por tras, com a roda boba na frente
// Primeira entrada de direção do motor esquerdo.
#define IN1 7          // ponte H, motor da roda traseira esquerda
#define IN2 8  // Segunda entrada de direção do motor esquerdo.
// Primeira entrada de direção do motor direito.
#define IN3 10         // ponte H, motor da roda traseira direita
#define IN4 9  // Segunda entrada de direção do motor direito.

// Pino que envia o pulso de disparo do ultrassom.
#define TRIG_PIN 6     // HC-SR04
#define ECHO_PIN 5  // Pino que recebe o pulso de retorno do ultrassom.

#define PINO_SERVO    11  // Pino de sinal do servomotor responsável pelo sensor.
#define INTERRUPTOR   A1   // usado como entrada digital, com pull-up interno

#define LED_AZUL      2  // Saída do LED que indica estado encurralado.
#define LED_VERMELHO  3  // Saída do LED que sinaliza falhas.
#define LED_VERDE     4  // Saída do LED que indica operação sem falhas sinalizadas.
#define BUZZER        12  // Saída utilizada para produzir o aviso sonoro.
#define SENSOR_GAS    A0  // Entrada analógica do módulo de gás.


// ==========================================
// MAQUINA DE ESTADOS DO CARRINHO
// ==========================================

enum Estado {  // Enumeração: representa cada etapa do comportamento do carrinho por um valor inteiro.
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
// Nota: ENCURRALADO pode ocorrer também quando não há folga para girar, antes de atingir duas tentativas.
  ENCURRALADO,          // frente bloqueada e nenhum lado com folga: LED azul, tenta de novo depois
  FALHA_SENSOR          // ultrassonico sem resposta: LED vermelho, parado
};

const char* NOME_ESTADO[] = {  // Vetor de textos na mesma ordem do enum Estado, usado no Monitor Serial.
  "INICIANDO", "DESLIGADO", "ANDANDO", "PAUSA", "GIRANDO_180",
  "ESPERANDO_OBSTACULO", "RECUANDO", "OLHANDO_ESQUERDA", "OLHANDO_DIREITA",
  "VIRANDO", "ENCURRALADO", "FALHA_SENSOR"
};

Estado estado = INICIANDO;  // Estado inicial do programa antes do setup.
Estado depoisDaPausa = GIRANDO_180;   // para onde a PAUSA vai
unsigned long inicioEstado = 0;       // millis() em que o estado atual comecou
unsigned long tempoAndado  = 0;       // tempo ja percorrido no trecho atual
unsigned long ultimoTickAndando = 0;  // Horário da última atualização do tempo de deslocamento.
int  distEsquerda = 0;                // medidas feitas ao olhar os lados
int  distDireita  = 0;  // Armazena a distância medida à direita, em centímetros.
bool virarParaEsquerda = false;       // lado escolhido para virar ou dar meia-volta
bool olharParaMeiaVolta = false;      // olhando os lados antes da meia-volta da rota
int  meiasVoltasSemAndar = 0;         // meias-voltas seguidas sem conseguir andar


// ==========================================
// DADOS DOS SENSORES E ATUADORES
// ==========================================

// Ultrassonico: filtro de mediana de 5 leituras
int  bufferDist[TAM_FILTRO] = {DIST_MAXIMA, DIST_MAXIMA, DIST_MAXIMA, DIST_MAXIMA, DIST_MAXIMA};  // Vetor circular iniciado com a distância máxima em todas as posições.
int  posBuffer = 0;  // Índice da próxima posição do vetor de distâncias.
int  distanciaFiltrada = DIST_MAXIMA;  // Distância calculada pelo filtro; começa no valor máximo.
bool temObstaculo = false;  // Indica se a lógica de detecção considera que existe obstáculo.
int  ultimaLeitura = DIST_MAXIMA;     // leitura anterior, para confirmar obstaculo
bool filtroNovo = false;              // proxima leitura enche o filtro inteiro
unsigned long ignorarLeiturasAte = 0; // espera o servo parar antes de medir
int  leiturasFrescas = 0;             // leituras desde o ultimo reinicio do filtro
int  anguloObstaculo = 90;            // angulo do servo quando viu o obstaculo
int  semEcoSeguidas = 0;  // Contador de medições consecutivas sem retorno de eco.
int  comEcoSeguidas = 0;  // Contador de medições consecutivas com retorno de eco.
bool sensorFalhou = false;  // Indica a falha de ultrassom reconhecida pelo programa.
unsigned long ultimaMedida = 0;  // Instante da última tentativa de medição do ultrassom.

// Gas: media movel de 8 leituras
const int N_MEDIA_GAS = 8;  // Quantidade de amostras usadas para calcular a média móvel.
int  bufferGas[N_MEDIA_GAS];  // Vetor que armazena as oito amostras de gás.
int  posGas = 0;  // Índice circular da próxima amostra a substituir.
long somaGas = 0;  // Soma das amostras, mantida para evitar somar o vetor inteiro a cada leitura.
bool bufferGasCheio = false;  // Indica se o vetor já foi inicializado com a primeira leitura válida.
int  mediaGas = 0;  // Resultado inteiro da média móvel das amostras analógicas.
int  foraDaFaixaSeguidas = 0;  // Contador de amostras consecutivas fora da faixa aceita.
bool gasFalhou = false;  // Indica falha identificada na leitura do sensor de gás.
bool alarmeGas = false;  // Indica se o aviso sonoro de gás deve ser acionado.
unsigned long ultimaLeituraGas = 0;  // Instante da última leitura analógica realizada.
unsigned long ultimoAvisoGas = 0;  // Instante da última mensagem periódica de gás no Serial.

// Interruptor com debounce
bool ligado = false;  // Estado lógico confirmado do interruptor da ronda.
int  leituraAnterior = HIGH;  // Última leitura digital bruta do interruptor.
unsigned long ultimaMudanca = 0;  // Instante da última mudança do sinal bruto para o debounce.

// Servo
Servo servoSensor;  // Objeto Servo que controla o servomotor pela biblioteca.
int  anguloServo = SERVO_CENTRO;  // Ângulo enviado mais recentemente ao servo; não é uma medição física da posição.
int  anguloAlvo  = SERVO_CENTRO;  // Ângulo que o programa deseja enviar ao servo.
bool varrendo    = false;  // Habilita ou desabilita o movimento de varredura.
int  sentidoVarredura = 1;  // Define a direção da varredura: 1 aumenta o ângulo e -1 diminui.
unsigned long ultimoPassoServo = 0;  // Instante da última mudança de ângulo na varredura.


// setup(): executada uma única vez a cada inicialização da placa. Configura os pinos, os componentes e o estado inicial.
void setup() {

  pinMode(IN1, OUTPUT);  // Configura a primeira entrada da ponte H esquerda como saída.
  pinMode(IN2, OUTPUT);  // Configura a segunda entrada da ponte H esquerda como saída.
  pinMode(IN3, OUTPUT);  // Configura a primeira entrada da ponte H direita como saída.
  pinMode(IN4, OUTPUT);  // Configura a segunda entrada da ponte H direita como saída.
  pinMode(TRIG_PIN, OUTPUT);  // Configura o disparo do ultrassom como saída digital.
  pinMode(ECHO_PIN, INPUT);  // Configura a recepção do eco como entrada digital.
  pinMode(LED_VERDE, OUTPUT);  // Configura o LED verde como saída.
  pinMode(LED_VERMELHO, OUTPUT);  // Configura o LED vermelho como saída.
  pinMode(LED_AZUL, OUTPUT);  // Configura o LED azul como saída.
  pinMode(BUZZER, OUTPUT);  // Configura o buzzer como saída.
  pinMode(INTERRUPTOR, INPUT_PULLUP);  // fechado = LOW = ligado

  parar();  // Coloca as duas rodas motorizadas em estado de parada.
  servoSensor.attach(PINO_SERVO);  // Associa o objeto Servo ao pino de sinal definido.
  servoSensor.write(SERVO_CENTRO);  // Solicita a posição central do servomotor.

  Serial.begin(9600);  // Inicializa a comunicação serial a 9600 bits por segundo.
  Serial.println("DOMUS iniciando...");  // Informa que o programa iniciou.

  // Le o interruptor uma vez. O teste dos avisos roda sempre ao ligar a
  // energia, porque LEDs e buzzer servem ao gas mesmo com a ronda desligada;
  // no fim do teste o carrinho vai para ANDANDO ou DESLIGADO.
  leituraAnterior = digitalRead(INTERRUPTOR);  // Lê o estado inicial da chave física.
  ligado = (leituraAnterior == LOW);  // Com INPUT_PULLUP, LOW representa a chave fechada e a ronda ligada.

  mudarEstado(INICIANDO);  // Entra no estado de teste inicial dos indicadores.
}

// loop(): executada continuamente. Cada tarefa cuida de uma parte do sistema, na ordem abaixo.
void loop() {
  lerInterruptor();  // Atualiza o estado confirmado da chave.
  lerUltrassonico();  // Mede a distância e atualiza os indicadores de obstáculo e falha.
  lerGas();  // Atualiza a média das amostras de gás e a flag de alarme.
  maquinaDeEstados();  // Decide se o estado atual precisa mudar.
  atualizarServo();  // Envia ao servo o ângulo necessário ou executa a varredura.
  atualizarBuzzer();  // Atualiza a saída sonora de acordo com o alarme e o teste inicial.
  atualizarLeds();  // Atualiza as três saídas luminosas.
}


// ==========================================
// TRANSICOES
// ==========================================

// Recebe int (e nao Estado) porque o compilador do Tinkercad declara as
// funcoes no topo do arquivo, antes de o tipo Estado existir.
// mudarEstado(novo): aplica verificações de transição, registra o estado e executa suas ações de entrada.
void mudarEstado(int novo) {

  // A decisão usa as flags disponíveis, não uma confirmação física de que o caminho está livre.
  // Nunca liga os motores para a frente as cegas: com o ultrassonico em
  // falha ou com obstaculo na frente, vai direto para o estado parado certo
  if (novo == ANDANDO && sensorFalhou) {  // Impede a entrada em ANDANDO quando já existe falha registrada.
    novo = FALHA_SENSOR;  // Substitui o destino pelo estado de falha.
  } else if (novo == ANDANDO && temObstaculo) {  // Se não há falha, verifica se já existe obstáculo registrado.
    novo = ESPERANDO_OBSTACULO;  // Substitui o destino pelo estado de espera.
    anguloObstaculo = anguloAlvo;        // viu o obstaculo para onde aponta agora
  }

  estado = (Estado)novo;  // Converte o inteiro recebido para o tipo Estado e registra a transição.
  inicioEstado = millis();  // Reinicia a contagem de tempo do novo estado.

  Serial.print(">> ");  // Imprime o marcador de mudança de estado.
  Serial.println(NOME_ESTADO[novo]);  // Mostra o nome correspondente ao novo estado.

  // Acao de entrada de cada estado: motores e servo
  varrendo = false;  // Desativa a varredura por padrão; ANDANDO a reativa.
  switch (novo) {  // Executa as ações imediatas de entrada no estado escolhido.
    case ANDANDO:  // Executa o tratamento do estado ANDANDO.
      ultimoTickAndando = millis();  // Inicializa a referência temporal da contagem de deslocamento.
      varrendo = true;                         // servo varre enquanto anda
      frente();  // Solicita movimento para a frente nos dois motores.
      break;  // Encerra este caso do switch, sem executar o próximo.
    case GIRANDO_180:  // Executa o tratamento do estado GIRANDO_180.
      apontarServo(SERVO_CENTRO);  // Centraliza o sensor durante a meia-volta.
      if (virarParaEsquerda) girarEsquerda(); else girarDireita();  // Seleciona o sentido da rotação segundo a flag calculada.
      break;  // Encerra este caso do switch, sem executar o próximo.
    case ESPERANDO_OBSTACULO:  // Executa o tratamento do estado ESPERANDO_OBSTACULO.
      // Continua olhando para onde viu o obstaculo. Se voltasse ao centro,
      // uma parede na diagonal sumiria, ele voltaria a andar e iria batendo
      apontarServo(anguloObstaculo);  // Mantém o sensor apontado para o ângulo registrado do obstáculo.
      parar();  // Interrompe o movimento enquanto aguarda.
      break;  // Encerra este caso do switch, sem executar o próximo.
    case RECUANDO:  // Executa o tratamento do estado RECUANDO.
      olharParaMeiaVolta = false;            // esta desviando de obstaculo
      apontarServo(SERVO_CENTRO);  // Centraliza o sensor durante o recuo.
      tras();  // Solicita o movimento de ré.
      break;  // Encerra este caso do switch, sem executar o próximo.
    case PAUSA:  // Executa o tratamento do estado PAUSA.
      // O carrinho acabou de mudar de direcao: o que o filtro tinha e velho
      apontarServo(SERVO_CENTRO);  // Solicita novamente o alinhamento central.
      reiniciarFiltro(TEMPO_SERVO_ASSENTAR);  // Reinicia o filtro e aguarda o assentamento do servo.
      parar();  // Mantém as rodas paradas durante a pausa.
      break;  // Encerra este caso do switch, sem executar o próximo.
    case OLHANDO_ESQUERDA:  // Executa o tratamento do estado OLHANDO_ESQUERDA.
      apontarServo(SERVO_ESQUERDA);  // Solicita que o sensor aponte para a esquerda.
      parar();  // Para as rodas durante a leitura lateral.
      break;  // Encerra este caso do switch, sem executar o próximo.
    case OLHANDO_DIREITA:  // Executa o tratamento do estado OLHANDO_DIREITA.
      apontarServo(SERVO_DIREITA);  // Solicita que o sensor aponte para a direita.
      parar();  // Mantém as rodas paradas durante a leitura lateral.
      break;  // Encerra este caso do switch, sem executar o próximo.
    case VIRANDO:  // Executa o tratamento do estado VIRANDO.
      apontarServo(SERVO_CENTRO);  // Solicita o alinhamento central para iniciar a virada.
      if (virarParaEsquerda) girarEsquerda(); else girarDireita();  // Aciona a rotação no sentido selecionado.
      break;  // Encerra este caso do switch, sem executar o próximo.
    default:                                   // estados parados
      apontarServo(SERVO_CENTRO);  // Nos demais estados, centraliza o sensor.
      parar();  // Mantém os motores parados.
      break;  // Encerra este caso do switch, sem executar o próximo.
  }
}

// tempoNoEstado(): retorna um unsigned long com o tempo decorrido no estado atual.
unsigned long tempoNoEstado() {
  return millis() - inicioEstado;  // Retorna o tempo decorrido em milissegundos desde a transição.
}

// Olhando um lado: espera o servo virar e pelo menos 3 medidas novas.
// Se o sensor so devolver ruido, nao fica preso: depois de 2 s segue.
// ladoMedido(): retorna true quando o critério temporal e o de amostras (ou o prazo máximo) foram atendidos.
bool ladoMedido() {
  if (tempoNoEstado() < TEMPO_OLHAR) return false;  // Ainda não terminou o tempo mínimo para a leitura lateral.
  return leiturasFrescas >= 3 || tempoNoEstado() >= 2000;  // Aceita três amostras novas ou encerra a espera ao atingir dois segundos.
}

// maquinaDeEstados(): concentra as regras de transição entre os estados; é chamada a cada ciclo do loop.
void maquinaDeEstados() {

  // O interruptor manda nos motores: desligado, o carrinho para.
  // O INICIANDO ja tem os motores parados e termina o teste antes.
  // O gas nao passa por aqui: lerGas() e o buzzer rodam sempre.
  if (!ligado && estado != DESLIGADO && estado != INICIANDO) {  // Se a chave está desligada fora dos estados de repouso inicial, prioriza a parada.
    mudarEstado(DESLIGADO);  // Muda para o estado que mantém os motores parados.
    return;  // Encerra esta execução para não processar outro estado na mesma chamada.
  }

  // Falha no ultrassonico: sem saber o que tem na frente, nao pode andar
  if (sensorFalhou && estado != FALHA_SENSOR &&
      estado != INICIANDO && estado != DESLIGADO) {
    mudarEstado(FALHA_SENSOR);  // Entra no estado de falha quando o ultrassom está marcado como indisponível.
    return;  // Não executa as demais decisões nesta chamada.
  }

  switch (estado) {  // Processa somente o caso que corresponde ao estado atual.

    case INICIANDO:  // Executa o tratamento do estado INICIANDO.
      if (tempoNoEstado() >= TEMPO_INICIANDO) {  // Verifica se a duração do teste inicial foi atingida.
        if (ligado) {  // Consulta a posição confirmada do interruptor.
          tempoAndado = 0;  // Zera o tempo de deslocamento antes de iniciar a ronda.
          mudarEstado(ANDANDO);  // Solicita o estado de avanço, sujeito às verificações de mudarEstado.
        } else {
          mudarEstado(DESLIGADO);             // so o gas fica vigiando
        }
      }
      break;  // Encerra este caso do switch, sem executar o próximo.

    case DESLIGADO:  // Executa o tratamento do estado DESLIGADO.
      if (ligado) {  // Verifica se a chave voltou à posição ligada.
        mudarEstado(INICIANDO);  // Repete o teste inicial antes de retomar a ronda.
      }
      break;  // Encerra este caso do switch, sem executar o próximo.

    case ANDANDO: {  // Bloco de avanço; permite declarar variáveis locais neste caso.
      unsigned long agora = millis();  // Captura o instante atual para contabilizar o movimento.
      tempoAndado += agora - ultimoTickAndando;   // so conta enquanto anda
      ultimoTickAndando = agora;  // Atualiza a referência para a próxima iteração.

      // A contagem é baseada no tempo em ANDANDO, não em um sensor de deslocamento.
      // Andou um bom trecho sem obstaculo: o caminho estava livre de verdade
      if (tempoNoEstado() >= TEMPO_ANDOU_DE_VERDADE) {  // Verifica se o estado de avanço durou o intervalo definido.
        meiasVoltasSemAndar = 0;  // Zera o contador de meias-voltas sem avanço registrado.
      }

      if (temObstaculo) {  // Verifica a flag de obstáculo produzida pelo ultrassom.
        Serial.print("   obstaculo a ");  // Inicia a mensagem de diagnóstico de obstáculo.
        Serial.print(distanciaFiltrada);  // Imprime a distância filtrada disponível.
        Serial.println(" cm");  // Exibe a unidade e encerra a linha serial.
        mudarEstado(ESPERANDO_OBSTACULO);  // Interrompe o avanço e entra na espera do obstáculo.
      } else if (tempoAndado >= TEMPO_FRENTE) {  // Se não há obstáculo, verifica se o trecho de ronda terminou.
        // Fim do trecho: antes da meia-volta, olha os lados para girar
        // para o lado com espaco (girando as cegas ele raspava na parede)
        tempoAndado = 0;  // Reinicia a contagem do trecho.
        olharParaMeiaVolta = true;  // Marca que a próxima leitura lateral é para a meia-volta da ronda.
        depoisDaPausa = OLHANDO_ESQUERDA;  // Programa a leitura esquerda como próximo estado após a pausa.
        mudarEstado(PAUSA);  // Entra na pausa antes de medir os lados.
      }
      break;  // Encerra este caso do switch, sem executar o próximo.
    }

    case PAUSA:  // Executa o tratamento do estado PAUSA.
      if (tempoNoEstado() >= TEMPO_PAUSA) {  // Espera o intervalo definido para a pausa.
        mudarEstado(depoisDaPausa);  // Executa a transição previamente programada.
      }
      break;  // Encerra este caso do switch, sem executar o próximo.

    case GIRANDO_180:  // Executa o tratamento do estado GIRANDO_180.
      if (tempoNoEstado() >= TEMPO_GIRO_180) {  // Compara o tempo de rotação com o tempo nominal da meia-volta.
        tempoAndado = 0;                      // nova direcao, novo trecho
        depoisDaPausa = ANDANDO;  // Define o avanço como próximo estado depois da pausa.
        mudarEstado(PAUSA);  // Interrompe a rotação e entra em pausa.
      }
      break;  // Encerra este caso do switch, sem executar o próximo.

    case ESPERANDO_OBSTACULO:  // Executa o tratamento do estado ESPERANDO_OBSTACULO.
      if (!temObstaculo) {  // Verifica se a flag de obstáculo foi desativada.
        mudarEstado(ANDANDO);                 // continua o trecho de onde parou
      } else if (tempoNoEstado() >= TEMPO_ESPERA_OBST) {  // Se ainda existe obstáculo, verifica se o tempo de espera acabou.
        mudarEstado(RECUANDO);  // Entra no estado de recuo.
      }
      break;  // Encerra este caso do switch, sem executar o próximo.

    case RECUANDO:  // Executa o tratamento do estado RECUANDO.
      if (tempoNoEstado() >= TEMPO_RE) {  // Verifica se o tempo nominal do recuo terminou.
        mudarEstado(OLHANDO_ESQUERDA);  // Para o movimento e passa a medir a esquerda.
      }
      break;  // Encerra este caso do switch, sem executar o próximo.

    case OLHANDO_ESQUERDA:  // Executa o tratamento do estado OLHANDO_ESQUERDA.
      if (ladoMedido()) {  // Aguarda as condições de conclusão da leitura lateral.
        distEsquerda = distanciaFiltrada;  // Salva a distância filtrada como medida esquerda.
        Serial.print("   esquerda: ");  // Identifica a medida esquerda no Monitor Serial.
        Serial.print(distEsquerda);  // Exibe o valor armazenado.
        Serial.println(" cm");  // Acrescenta a unidade de medida e finaliza a linha.
        mudarEstado(OLHANDO_DIREITA);  // Passa à etapa de leitura direita.
      }
      break;  // Encerra este caso do switch, sem executar o próximo.

    case OLHANDO_DIREITA:  // Executa o tratamento do estado OLHANDO_DIREITA.
      if (ladoMedido()) {  // Verifica se a leitura direita já pode ser utilizada.
        distDireita = distanciaFiltrada;  // Armazena a distância filtrada como medida direita.
        Serial.print("   direita: ");  // Identifica a medida direita no Monitor Serial.
        Serial.print(distDireita);  // Exibe o valor armazenado.
        Serial.println(" cm");  // Acrescenta a unidade de medida e finaliza a linha.

        virarParaEsquerda = (distEsquerda >= distDireita);  // Compara os lados; em caso de empate, escolhe a esquerda.
        int maior = virarParaEsquerda ? distEsquerda : distDireita;  // Operador ternário: guarda a distância do lado escolhido.

        if (olharParaMeiaVolta) {  // Distingue a meia-volta da ronda de um desvio por obstáculo.
          // Meia-volta da rota: gira para o lado com mais espaco. Se nenhum
          // lado tiver folga para o arco da frente, segue em frente mais um
          // trecho (a frente esta livre, foi por isso que chegou aqui).
          olharParaMeiaVolta = false;  // Consome a marcação de meia-volta programada.
          if (maior > DIST_GIRO_LIVRE) {  // Compara a maior distância com a folga definida para o giro.
            mudarEstado(GIRANDO_180);  // Inicia a meia-volta nominal.
          } else {
            Serial.println("   sem espaco para a meia-volta: segue em frente");  // Registra que a folga prevista para a meia-volta não foi encontrada.
            depoisDaPausa = ANDANDO;            // a PAUSA centraliza o servo
            mudarEstado(PAUSA);  // Entra em pausa antes de solicitar avanço.
          }
        } else if (maior > DIST_LADO_LIVRE) {  // No desvio, testa se a maior distância supera a folga lateral definida.
          // Desvio: vira 90 graus para o lado mais livre. Como o giro e em
          // torno do eixo traseiro, o lado precisa da folga extra do sensor.
          mudarEstado(VIRANDO);  // Entra no estado de virada nominal de 90 graus.
        } else if (maior > DIST_GIRO_LIVRE && meiasVoltasSemAndar < MAX_MEIAS_VOLTAS) {  // Testa a folga para girar e o limite de tentativas de meia-volta.
          // A região traseira é presumida livre; o código não mede obstáculos atrás do chassi.
          // Nenhum lado da para seguir, mas atras esta livre: foi por la que
          // ele veio. Da meia-volta em vez de se dar por encurralado.
          meiasVoltasSemAndar++;  // Incrementa o contador de meias-voltas sem avanço registrado.
          Serial.println("   lados sem folga para seguir: meia-volta");  // Informa no Serial a decisão de executar uma meia-volta.
          mudarEstado(GIRANDO_180);  // Entra no estado de giro de 180 graus nominal.
        } else {
          Serial.print("   nenhum lado acima de ");  // Inicia a mensagem de ausência de folga.
          Serial.print(maior > DIST_GIRO_LIVRE ? DIST_LADO_LIVRE : DIST_GIRO_LIVRE);  // Exibe o limite associado à decisão tomada pelo programa.
          Serial.println(" cm");  // Exibe a unidade em centímetros.
          mudarEstado(ENCURRALADO);  // Entra no estado encurralado.
        }
      }
      break;  // Encerra este caso do switch, sem executar o próximo.

    case VIRANDO:  // Executa o tratamento do estado VIRANDO.
      if (tempoNoEstado() >= TEMPO_GIRO_90) {  // Verifica se o tempo nominal da virada terminou.
        tempoAndado = 0;                      // nova direcao, novo trecho
        depoisDaPausa = ANDANDO;              // para antes de seguir: uma roda
        mudarEstado(PAUSA);                   // inverte e a roda boba se alinha
      }
      break;  // Encerra este caso do switch, sem executar o próximo.

    case ENCURRALADO:  // Executa o tratamento do estado ENCURRALADO.
      // So sai sozinho se a frente ficar bem livre (alguem tirou o
      // obstaculo); 36 cm nao basta, senao anda, para e volta aqui em loop
      if (!temObstaculo && distanciaFiltrada > DIST_LADO_LIVRE &&  // Verifica se a flag está livre e a distância supera a folga lateral.
          tempoNoEstado() >= TEMPO_OLHAR) {  // Também exige que o tempo mínimo de observação tenha passado.
        tempoAndado = 0;  // Zera o tempo do trecho anterior.
        meiasVoltasSemAndar = 0;  // Zera o contador de tentativas de meia-volta.
        mudarEstado(ANDANDO);  // Solicita o retorno ao estado de avanço.
      } else if (tempoNoEstado() >= TEMPO_NOVA_TENTATIVA) {  // Caso não tenha saído do estado, verifica o intervalo entre tentativas.
        meiasVoltasSemAndar = 0;              // pode tentar meia-volta de novo
        mudarEstado(RECUANDO);                // olha os lados de novo
      }
      break;  // Encerra este caso do switch, sem executar o próximo.

    case FALHA_SENSOR:  // Executa o tratamento do estado FALHA_SENSOR.
      if (!sensorFalhou) {  // Verifica se o indicador de falha foi desativado.
        Serial.println("   sensor ultrassonico voltou a responder");  // Registra a recuperação reconhecida pelo programa.
        mudarEstado(ANDANDO);  // Solicita o avanço, passando pelas verificações da transição.
      }
      break;  // Encerra este caso do switch, sem executar o próximo.
  }
}


// ==========================================
// INTERRUPTOR LIGA/DESLIGA
// Desliga so os motores: sensor de gas, buzzer e LEDs do gas continuam.
// Debounce: so aceita a mudanca depois de 50 ms com o mesmo valor.
// Com pull-up, um fio solto le HIGH = desligado (o carrinho fica parado).
// ==========================================

// lerInterruptor(): implementa debounce por software, evitando mudanças provocadas por oscilações rápidas do contato.
void lerInterruptor() {

  int leitura = digitalRead(INTERRUPTOR);  // Lê HIGH ou LOW no pino da chave.

  if (leitura != leituraAnterior) {  // Compara o sinal atual com o sinal bruto anterior.
    ultimaMudanca = millis();  // Registra o instante em que o sinal mudou.
    leituraAnterior = leitura;  // Salva a leitura para a próxima comparação.
  }

  if (millis() - ultimaMudanca >= TEMPO_DEBOUNCE) {  // Aceita a leitura somente quando permanece estável pelo tempo definido.
    bool novo = (leitura == LOW);  // Converte a entrada ativa em LOW em um booleano de ligado.
    if (novo != ligado) {  // Verifica se ocorreu alteração no estado confirmado da chave.
      ligado = novo;  // Atualiza o estado lógico global da ronda.
      Serial.println(ligado ? "   interruptor LIGADO"  // Escolhe a mensagem serial de acordo com o estado confirmado.
                            : "   interruptor DESLIGADO: motores parados, gas vigiando");
    }
  }
}


// ==========================================
// SERVO DO SENSOR
// Andando: varre de 60 a 120 graus, um passo a cada 40 ms.
// Nos outros estados: fica no angulo pedido (centro, esquerda ou direita).
// ==========================================

// Ao mudar o angulo, as medidas antigas sao de outra direcao: reinicia o
// filtro e espera o servo chegar antes de medir.
// apontarServo(angulo): registra uma posição desejada; atualizarServo() envia o comando ao componente.
void apontarServo(int angulo) {
  if (angulo != anguloAlvo) {  // Verifica se foi solicitado um ângulo diferente do alvo atual.
    reiniciarFiltro(TEMPO_SERVO_ASSENTAR);  // Descarta as leituras anteriores e agenda o próximo período válido.
  }
  anguloAlvo = angulo;  // Armazena a posição solicitada para o servo.
}

// atualizarServo(): controla a varredura e só envia um comando quando há mudança do ângulo.
void atualizarServo() {

  unsigned long agora = millis();  // Obtém a referência de tempo atual da varredura.

  if (varrendo) {  // Só modifica automaticamente o ângulo quando a varredura está ativa.
    if (agora - ultimoPassoServo < INTERVALO_SERVO) return;  // Sai da função se ainda não chegou o instante do próximo passo.
    ultimoPassoServo = agora;  // Atualiza o instante do passo de varredura.

    anguloAlvo += sentidoVarredura * PASSO_VARREDURA;  // Soma ou subtrai o incremento angular, conforme a direção.
    if (anguloAlvo >= VARREDURA_MAX) { anguloAlvo = VARREDURA_MAX; sentidoVarredura = -1; }  // Ao atingir o limite superior, fixa o ângulo e inverte a direção.
    if (anguloAlvo <= VARREDURA_MIN) { anguloAlvo = VARREDURA_MIN; sentidoVarredura =  1; }  // Ao atingir o limite inferior, fixa o ângulo e volta a aumentar.
  }

  if (anguloAlvo != anguloServo) {  // Verifica se o ângulo desejado difere do último enviado.
    anguloServo = anguloAlvo;  // Atualiza o registro do ângulo comandado.
    servoSensor.write(anguloServo);  // Envia a nova posição ao servo.
  }
}


// ==========================================
// SENSOR ULTRASSONICO
// Mede a cada 60 ms, descarta ruido e filtra com mediana de 5.
// Obstaculo: entra com 2 leituras seguidas perto (rapido, e pega uma parede
// que so aparece num pedaco da varredura) e sai so quando a mediana passa
// de DIST_LIVRE (histerese).
// ==========================================

// Esquece as medidas antigas (o sensor passou a apontar para outro lugar).
// Ignora as medidas por 'espera' ms e a primeira depois disso enche o filtro.
// reiniciarFiltro(espera): prepara o filtro para uma nova direção, sem bloquear o loop com delay().
void reiniciarFiltro(unsigned long espera) {
  filtroNovo = true;  // Marca que a próxima amostra deverá inicializar todo o filtro.
  leiturasFrescas = 0;  // Zera o contador de amostras coletadas desde o reinício.
  ignorarLeiturasAte = millis() + espera;  // Calcula o instante a partir do qual as medições serão aceitas.
}

// lerUltrassonico(): controla a frequência das medições, avalia a ausência de eco, filtra as amostras e atualiza as flags.
void lerUltrassonico() {

  unsigned long agora = millis();  // Obtém o instante atual para as verificações de intervalo.
  if (agora - ultimaMedida < INTERVALO_ULTRASSOM) return;  // Evita medir antes do intervalo previsto para o ultrassom.
  if ((long)(agora - ignorarLeiturasAte) < 0) return;   // servo ainda virando
  ultimaMedida = agora;  // Registra o início desta tentativa de medição.

  long cm = medirDistancia();  // Executa o disparo e obtém a distância calculada em centímetros.

  // O código interpreta zero como ausência de eco; não distingue todas as suas possíveis causas.
  // Deteccao de falha: muitas leituras seguidas sem eco
  if (cm == 0) {  // Zero representa ausência de eco dentro do tempo limite.
    semEcoSeguidas++;  // Incrementa a sequência de tentativas sem eco.
    comEcoSeguidas = 0;  // Interrompe a sequência de tentativas com eco.
    if (semEcoSeguidas >= LEITURAS_FALHA && !sensorFalhou) {  // Verifica se o limite de ausência de eco foi atingido pela primeira vez.
      sensorFalhou = true;  // Ativa a flag de falha do ultrassom.
      Serial.println("   FALHA: sensor ultrassonico sem resposta");  // Emite uma mensagem de diagnóstico da falha.
    }
    cm = DIST_MAXIMA;          // sem eco tambem significa "nada perto"
  } else {
    semEcoSeguidas = 0;  // Uma leitura com eco interrompe a sequência sem eco.
    comEcoSeguidas++;  // Incrementa o contador de retornos de eco.
    if (sensorFalhou && comEcoSeguidas >= LEITURAS_RECUPERA) {  // Verifica se a quantidade de retornos exigida para recuperação foi atingida.
      sensorFalhou = false;  // Desativa a flag de falha do ultrassom.
    }
  }

  // Valor fora da faixa do sensor e limitado ao alcance maximo
  if (cm > DIST_MAXIMA) cm = DIST_MAXIMA;  // Limita o valor utilizado ao alcance máximo configurado.

  // Essa interpretação de valores muito baixos é uma hipótese do programa, não uma garantia.
  // Leitura de 1 a 2 cm e ruido eletrico dos motores, nao obstaculo:
  // descarta e espera a proxima medida (nao entra no filtro)
  if (cm < DIST_MINIMA) return;  // Descarta valores inferiores à distância mínima adotada pelo programa.

  // Filtro de mediana: descarta uma leitura isolada errada
  leiturasFrescas++;  // Incrementa a quantidade de amostras aceitas desde o reinício.

  if (filtroNovo) {  // Verifica se o filtro precisa ser inicializado na nova direção.
    // Primeira medida na direcao nova: enche o filtro com ela
    filtroNovo = false;  // Marca que a inicialização do filtro foi concluída.
    for (int i = 0; i < TAM_FILTRO; i++) bufferDist[i] = cm;  // Preenche as cinco posições do vetor com a primeira amostra aceita.
    distanciaFiltrada = cm;  // Usa a nova amostra diretamente como distância filtrada inicial.
    temObstaculo = temObstaculo ? (cm <= DIST_LIVRE) : (cm <= DIST_OBSTACULO);  // Aplica limiares diferentes conforme a presença anterior de obstáculo.
  } else {
    bufferDist[posBuffer] = cm;  // Substitui a amostra na posição atual do vetor circular.
    posBuffer = (posBuffer + 1) % TAM_FILTRO;  // Avança o índice e retorna a zero ao chegar ao tamanho do vetor.
    distanciaFiltrada = medianaBuffer();  // Calcula a mediana do vetor atualizado.

    // A mediana de 5 sozinha nao serve para entrar em obstaculo: com o servo
    // varrendo, uma parede na diagonal aparece em so 2 ou 3 leituras e a
    // mediana jogava fora. Duas leituras seguidas perto ja confirmam.
    if (!temObstaculo && cm <= DIST_OBSTACULO && ultimaLeitura <= DIST_OBSTACULO) {  // Confirma obstáculo com duas leituras consecutivas abaixo do limiar ou iguais a ele.
      temObstaculo = true;  // Ativa a flag de obstáculo.
    } else if (temObstaculo && distanciaFiltrada > DIST_LIVRE) {  // Se já há obstáculo, verifica se a mediana ultrapassou o limiar de liberação.
      temObstaculo = false;  // Desativa a flag de obstáculo.
    }
  }
  if (temObstaculo && estado == ANDANDO) {  // Durante o avanço, registra a direção associada ao obstáculo detectado.
    anguloObstaculo = anguloServo;       // para onde olhar enquanto espera
  }
  ultimaLeitura = cm;  // Guarda a amostra atual para a comparação na próxima leitura.

  // Diagnostico: medida bruta, filtrada e angulo do servo
  static unsigned long ultimoMostrar = 0;  // Variável estática: mantém o instante do último diagnóstico entre chamadas.
  if (MOSTRAR_DISTANCIA && agora - ultimoMostrar >= INTERVALO_MOSTRAR) {  // Verifica se o diagnóstico está habilitado e se o intervalo terminou.
    ultimoMostrar = agora;  // Atualiza a referência de tempo da mensagem.
    Serial.print("   dist: ");  // Inicia a mensagem de distância.
    Serial.print(cm);  // Imprime a amostra usada nesta medição.
    Serial.print(" cm (filtrada ");  // Identifica o próximo valor como distância filtrada.
    Serial.print(distanciaFiltrada);  // Imprime o resultado do filtro.
    Serial.print(" cm) servo ");  // Identifica o próximo valor como ângulo do servo.
    Serial.print(anguloServo);  // Exibe o último ângulo comandado.
    Serial.println(temObstaculo ? " graus  OBSTACULO" : " graus");  // Acrescenta a unidade angular e o indicador de obstáculo, quando ativo.
  }
}

// Disparo do HC-SR04. pulseIn espera no maximo 25 ms (cerca de 4 m).
// medirDistancia(): retorna uma distância inteira em centímetros, ou zero quando não recebe eco.
long medirDistancia() {

  digitalWrite(TRIG_PIN, LOW);  // Coloca a saída de disparo em nível baixo.
  delayMicroseconds(2);  // Mantém o nível baixo por dois microssegundos.
  digitalWrite(TRIG_PIN, HIGH);  // Inicia o pulso de disparo.
  delayMicroseconds(10);  // Mantém o pulso alto durante dez microssegundos.
  digitalWrite(TRIG_PIN, LOW);  // Encerra o pulso de disparo.

  long duracao = pulseIn(ECHO_PIN, HIGH, 25000);  // Mede o tempo em microssegundos do pulso de eco, com limite de 25 ms.
  if (duracao == 0) return 0;              // sem eco

  return (duracao * 0.0343) / 2;  // Converte o tempo em distância usando a velocidade aproximada do som e divide por dois (ida e volta).
}

// Mediana das ultimas TAM_FILTRO leituras (ordena uma copia)
// medianaBuffer(): ordena uma cópia das amostras por inserção e devolve o valor central.
int medianaBuffer() {
  int v[TAM_FILTRO];  // Cria um vetor local para ordenar as amostras sem modificar o original.
  for (int i = 0; i < TAM_FILTRO; i++) v[i] = bufferDist[i];  // Copia todas as amostras para o vetor temporário.
  for (int i = 1; i < TAM_FILTRO; i++) {  // Percorre o vetor para aplicar a ordenação por inserção.
    int x = v[i];  // Armazena o elemento que será inserido na posição ordenada.
    int j = i - 1;  // Começa a comparação pela posição imediatamente anterior.
    while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; }  // Desloca elementos maiores que x uma posição para a direita.
    v[j + 1] = x;  // Insere x na posição adequada da parte ordenada.
  }
  return v[TAM_FILTRO / 2];  // Retorna o elemento central do vetor ordenado (mediana).
}


// ==========================================
// SENSOR DE GAS
// Le a cada 200 ms, faz media movel de 8 leituras, aplica histerese
// e detecta leitura fora da faixa (sensor desligado ou em curto).
// Continua funcionando mesmo com o interruptor desligado.
// ==========================================

// lerGas(): processa amostras analógicas em intervalos regulares e atualiza a média, a falha e o alarme lógico.
void lerGas() {

  unsigned long agora = millis();  // Obtém a referência de tempo da tarefa de leitura analógica.
  if (agora - ultimaLeituraGas < INTERVALO_GAS) return;  // Encerra a chamada se o intervalo de amostragem ainda não passou.
  ultimaLeituraGas = agora;  // Registra o instante da nova amostra.

  // O comentário original pressupõe um resistor externo; sua presença não é verificada pelo código.
  // O A0 tem um resistor de pull-down: se o fio do sensor soltar ou o sensor
  // ficar sem alimentacao, a leitura cai para perto de 0 e vira falha.
  int bruto = analogRead(SENSOR_GAS);  // Obtém a leitura analógica bruta do módulo; não é uma concentração em ppm.

  // Valores fora da faixa não provam fio solto ou curto; também podem representar saturação.
  // Falha: leitura fora da faixa por varias vezes seguidas
  if (bruto < GAS_MIN_VALIDO || bruto > GAS_MAX_VALIDO) {  // Verifica se a amostra está fora da faixa aceita pelo programa.
    foraDaFaixaSeguidas++;  // Incrementa a quantidade de amostras consecutivas fora da faixa.
    if (foraDaFaixaSeguidas >= LEITURAS_FALHA_GAS && !gasFalhou) {  // Verifica se o limite de amostras inválidas foi atingido sem falha já ativa.
      gasFalhou = true;  // Ativa a flag de falha do sensor de gás.
      alarmeGas = false;                    // leitura nao e confiavel
      Serial.print("   FALHA: sensor de gas fora da faixa, fio solto? (");  // Inicia a mensagem de diagnóstico de leitura fora da faixa.
      Serial.print(bruto);  // Exibe a amostra que gerou o diagnóstico.
      Serial.println(")");  // Fecha a mensagem e finaliza a linha serial.
    }
    return;                                 // nao entra na media
  }

  foraDaFaixaSeguidas = 0;  // Uma amostra aceita interrompe a sequência de valores fora da faixa.
  if (gasFalhou) {  // Verifica se havia uma falha sinalizada anteriormente.
    gasFalhou = false;  // Limpa a flag de falha após uma amostra dentro da faixa.
    Serial.println("   sensor de gas voltou ao normal");  // Informa a recuperação reconhecida pelo programa.
  }

  // Media movel
  if (!bufferGasCheio && posGas == 0) {  // Inicializa o filtro na primeira amostra aceita.
    for (int i = 0; i < N_MEDIA_GAS; i++) bufferGas[i] = bruto;  // Preenche as oito posições com a mesma amostra inicial.
    somaGas = (long)bruto * N_MEDIA_GAS;  // Calcula a soma inicial usando o tipo long.
    bufferGasCheio = true;  // Marca o vetor como inicializado.
  }
  somaGas -= bufferGas[posGas];  // Remove da soma o valor antigo que será substituído.
  bufferGas[posGas] = bruto;  // Sobrescreve a posição atual com a nova amostra.
  somaGas += bruto;  // Adiciona a nova amostra à soma acumulada.
  posGas = (posGas + 1) % N_MEDIA_GAS;  // Avança o índice circular usando o resto da divisão.
  mediaGas = somaGas / N_MEDIA_GAS;  // Divide a soma pela quantidade de amostras para calcular a média inteira.

  // Histerese: limiares distintos evitam alternância rápida perto de um único valor.
  // Histerese do alarme
  if (!alarmeGas && mediaGas > GAS_LIGA_ALARME) {  // Aciona o alarme lógico se a média superar o limite superior e ele estiver desligado.
    alarmeGas = true;  // Ativa a flag do alarme.
    Serial.print("   GAS DETECTADO: ");  // Exibe a identificação do evento no Serial.
    Serial.println(mediaGas);  // Exibe a média que acionou a flag.
  } else if (alarmeGas && mediaGas < GAS_DESLIGA_ALARME) {  // Se o alarme está ativo, testa o limiar inferior para desligá-lo.
    alarmeGas = false;  // Desativa a flag do alarme.
    Serial.print("   gas normalizado: ");  // Registra que a média voltou abaixo do limiar de desligamento.
    Serial.println(mediaGas);  // Exibe a média atual.
  }

  // Valor a cada 2 s, para calibrar o limite
  if (agora - ultimoAvisoGas >= 2000) {  // Verifica se passaram dois segundos desde a última mensagem periódica.
    ultimoAvisoGas = agora;  // Atualiza a referência temporal do diagnóstico.
    Serial.print("   Gas: ");  // Identifica o valor de gás no Monitor Serial.
    Serial.println(mediaGas);  // Exibe a média das amostras analógicas.
  }
}


// ==========================================
// INTERFACE: BUZZER E LEDS
// ==========================================

// atualizarBuzzer(): controla o tom de acordo com o alarme de gás e o teste inicial, sem repetir comandos desnecessários.
void atualizarBuzzer() {

  static bool somLigado = false;  // Variável estática que registra se o tom já está sendo produzido.
  bool querSom = false;  // Começa cada chamada com a saída sonora desejada desligada.

  if (alarmeGas) {  // O aviso de gás tem prioridade sobre o som do teste inicial.
    // Bip intermitente: 250 ms ligado, 250 ms desligado. Vale em qualquer
    // estado, com o interruptor desligado e ate durante o teste inicial.
    querSom = (millis() / 250) % 2 == 0;  // Alterna a saída desejada a cada 250 ms usando o relógio do Arduino.
  } else if (estado == INICIANDO) {  // Sem alarme, verifica se está ocorrendo o teste inicial.
    // Bip curto no teste inicial
    unsigned long t = tempoNoEstado();  // Obtém o tempo decorrido no estado inicial.
    querSom = (t >= 1200 && t < 1350);  // Solicita o bip somente na janela de 1200 a 1350 ms.
  }

  if (querSom && !somLigado) {  // Se deve haver som e ele ainda não foi iniciado, aciona o buzzer.
    tone(BUZZER, 1000);  // Solicita um tom de 1000 Hz.
    somLigado = true;  // Registra que o tom está ligado.
  } else if (!querSom && somLigado) {  // Se não deve haver som, mas o tom está ativo, encerra-o.
    noTone(BUZZER);  // Interrompe o tom no pino do buzzer.
    somLigado = false;  // Registra que a saída sonora foi desligada.
  }
}

// atualizarLeds(): calcula quais LEDs devem estar ligados em cada estado e aplica os níveis digitais.
void atualizarLeds() {

  bool verde = false, vermelho = false, azul = false;  // Inicializa as três saídas luminosas desejadas como apagadas.
  bool piscar = (millis() / 500) % 2 == 0;            // 0,5 s aceso, 0,5 s apagado

  if (estado == INICIANDO) {  // Durante o teste inicial, usa uma sequência temporizada de LEDs.
    // Acende um LED por vez para mostrar que todos funcionam
    unsigned long t = tempoNoEstado();  // Obtém os milissegundos decorridos desde o início do teste.
    verde    = t < 400;  // Acende o verde durante os primeiros 400 ms.
    vermelho = t >= 400 && t < 800;  // Acende o vermelho entre 400 e 800 ms.
    azul     = t >= 800 && t < 1200;  // Acende o azul entre 800 e 1200 ms.
  } else if (estado == DESLIGADO) {  // Com a ronda desativada, sinaliza apenas o estado lógico do sistema de gás.
    // Motores desligados, sistema de gas ligado: so os LEDs do gas.
    // Verde piscando devagar = vigiando o gas; vermelho piscando = falha no gas.
    bool piscarDevagar = (millis() / 1000) % 2 == 0;  // 1 s aceso, 1 s apagado
    vermelho = gasFalhou && piscar;  // Faz o vermelho piscar quando a flag de falha de gás está ativa.
    verde    = !gasFalhou && piscarDevagar;  // Faz o verde piscar lentamente quando não há falha de gás registrada.
  } else {
    // Os indicadores expressam flags do software, não garantem ausência de gás ou risco.
    vermelho = sensorFalhou || (gasFalhou && piscar);  // Vermelho fixo na falha de ultrassom ou intermitente na falha de gás.
    azul     = (estado == ENCURRALADO);  // Acende o azul somente no estado ENCURRALADO, fora do teste inicial.
    verde    = !sensorFalhou && !gasFalhou && !azul;  // Acende o verde quando não há flags de falha nem estado encurralado.
  }

  digitalWrite(LED_VERDE,    verde    ? HIGH : LOW);  // Converte a variável booleana do verde em HIGH ou LOW no pino.
  digitalWrite(LED_VERMELHO, vermelho ? HIGH : LOW);  // Converte a variável booleana do vermelho em HIGH ou LOW no pino.
  digitalWrite(LED_AZUL,     azul     ? HIGH : LOW);  // Converte a variável booleana do azul em HIGH ou LOW no pino.
}


// ==========================================
// MOTORES DAS RODAS TRASEIRAS
// sentido: 1 = frente, -1 = tras, 0 = parado
// A roda boba da frente nao tem motor: so acompanha o movimento.
// Girar: uma roda para a frente e a outra para tras; o carrinho gira em
// torno do meio do eixo traseiro e a frente faz um arco.
// ==========================================

// motorEsquerdo(sentido): converte o sentido lógico em dois sinais digitais da ponte H.
void motorEsquerdo(int sentido) {
  if (INVERTER_ESQUERDO) sentido = -sentido;  // Inverte o sentido lógico quando a constante correspondente está ativa.
  digitalWrite(IN1, sentido > 0 ? HIGH : LOW);  // Ativa IN1 apenas para um sentido positivo.
  digitalWrite(IN2, sentido < 0 ? HIGH : LOW);  // Ativa IN2 apenas para um sentido negativo; zero deixa ambas as entradas em LOW.
}

// motorDireito(sentido): converte o sentido lógico em dois sinais digitais da ponte H.
void motorDireito(int sentido) {
  if (INVERTER_DIREITO) sentido = -sentido;  // Inverte o sentido lógico conforme a configuração do motor direito.
  digitalWrite(IN3, sentido > 0 ? HIGH : LOW);  // Ativa IN3 apenas para um sentido positivo.
  digitalWrite(IN4, sentido < 0 ? HIGH : LOW);  // Ativa IN4 apenas para um sentido negativo; zero deixa ambas as entradas em LOW.
}

// mover(esquerdo, direito): reúne o comando das duas rodas, permitindo avanço, recuo, giro e parada.
void mover(int esquerdo, int direito) {
  motorEsquerdo(esquerdo);  // Aplica o sentido solicitado ao motor esquerdo.
  motorDireito(direito);  // Aplica o sentido solicitado ao motor direito.
}

void frente()        { mover( 1,  1); }  // Solicita avanço nas duas rodas.
void tras()          { mover(-1, -1); }  // Solicita ré nas duas rodas.
void girarDireita()  { mover( 1, -1); }  // Solicita avanço à esquerda e ré à direita para girar à direita.
void girarEsquerda() { mover(-1,  1); }  // Solicita ré à esquerda e avanço à direita para girar à esquerda.
void parar()         { mover( 0,  0); }  // Solicita sentido zero nos dois motores, colocando as entradas em LOW.
