# ** aGeofissura - Fissurômetro (Versão 2)**
**Documentação Técnica — Hardware, Ligações Elétricas e Montagem Física do Resistor Shunt**  
Data: 18 de dezembro de 2026

# **1. Visão Geral do Projeto**
O projeto **Geofissura** consiste em um fissurômetro eletrônico baseado em ESP32 projetado para monitorar continuamente o deslocamento e abertura de fissuras estruturais ou geológicas.  
O sistema integra um encoder linear acionado por cabo de aço dotado de saída industrial em corrente (4–20 mA), permitindo resolução micrométrica de posicionamento em longas distâncias, além de um módulo sensor de vibração digital para registrar perturbações mecânicas dinâmicas e vibrações anômalas no ponto monitorado.

# **2. Lista de Hardware Utilizado**
| **Componente** | **Especificação / Modelo** | **Função no Projeto** |
| :- | :- | :- |
| Microcontrolador | ESP32 WROOM-32D (USB-C) + placa de expansão com bornes verdes | Leitura analógica (ADC), leitura digital e processamento dos dados. |
| Encoder Linear (Sensor de Deslocamento) | RE38-20MA-1M (saída 4–20 mA, curso 1000 mm, precisão 0,01 mm, alimentação 24 V DC) | Medição da abertura/deslocamento da fissura através do cabo de aço. |
| Resistor Shunt | 150 Ω (código de cores: Marrom, Verde, Marrom, Dourado) | Conversão do sinal de corrente 4–20 mA em tensão segura (0,6 V a 3,0 V) para o ADC do ESP32. |
| Sensor de Vibração | Módulo azul Var1.5 (pinos -, Dout, +) | Detecção digital de eventos de vibração. |
| Fonte de Alimentação Externa | 24 V DC | Alimentação exclusiva do encoder RE38-20MA-1M. |
| Alimentação do ESP32 | Porta USB-C (5 V) | Alimentação da placa ESP32 e geração dos 3,3 V para o sensor de vibração. |

# **3. Conversão de Sinal 4–20 mA (Resistor Shunt de 150 Ω)**
O conversor analógico-digital (ADC) do microcontrolador ESP32 opera por leitura de tensão na faixa recomendada de 0 a 3,3 V. Sensores industriais como o RE38-20MA-1M operam em malha de corrente ativa (4 a 20 mA), exigindo uma etapa de conversão de impedância.
Para compatibilizar os níveis lógicos de sinal sem risco de saturação ou sobretensão nas portas do ESP32, um resistor de precisão de 150 Ω é instalado entre o condutor de sinal analógico (fio amarelo) e a referência de terra comum (0 V / GND).
Aplicando a Lei de Ohm (V = I × R):
  - **Mínimo (4 mA / cabo recolhido — 0 mm):** V = 0,004 A × 150 Ω = 0,6 V
  - **Meio do curso (12 mA — 500 mm):** V = 0,012 A × 150 Ω = 1,8 V
  - **Máximo (20 mA / cabo estendido — 1000 mm):** V = 0,020 A × 150 Ω = 3,0 V

A faixa resultante de **0,6 V a 3,0 V** permanece estritamente contida dentro do teto operacional de 3,3 V do canal analógico do ESP32, garantindo proteção ao microcontrolador, ampla imunidade a ruídos eletromagnéticos e linearidade no processo de conversão analógica.

# **4. Mapeamento Completo de Ligações e Pinos**

## **4.1. Encoder Linear RE38-20MA-1M + Resistor Shunt (Lado Superior da Placa)**
| **Origem** | **Cor do Fio** | **Destino / Nó de Ligação** | **Observação** |
| :- | :- | :- | :- |
| Encoder (+24V) | Vermelho | +24V da Fonte Externa | Não conectar ao ESP32 nem ao resistor. |
| Encoder (0V) | Preto | **Terminal 1 (Referência)** do resistor de 150 Ω + 0V da Fonte 24 V + GND do ESP32 | Terra comum obrigatório. **NÃO encostar no Terminal 2.** |
| Encoder (OUT 4–20 mA) | Amarelo | **Terminal 2 (Sinal)** do resistor de 150 Ω + Pino D34 (ADC) do ESP32 | Sinal convertido em tensão (~0,6 V a 3,0 V). **NÃO encostar no Terminal 1.** |

## **4.2. ATENÇÃO — Diferença Explícita entre os Dois Terminais do Resistor de 150 Ω na Montagem Física**
O resistor de 150 Ω **não tem polaridade**, portanto você pode escolher livremente qual das duas "pernas" será o Terminal 1 e qual será o Terminal 2. Porém, na montagem física (em bornes, protoboard ou solda), **os dois lados do resistor são nós elétricos completamente diferentes e NUNCA podem se encostar**.

| **Lado do Resistor** | **Nome do Nó** | **O que conectar aqui** | **O que NÃO conectar aqui** |
| :- | :- | :- | :- |
| **Terminal 1** | **Referência (Terra / 0V)** | 0V (Fonte 24 V) + Fio **Preto** (Encoder) + **GND** do ESP32 | Fio amarelo, pino D34 ou +24V. |
| **Terminal 2** | **Sinal (Leitura ADC)** | Fio **Amarelo** (OUT 4–20 mA do Encoder) + Pino **D34** do ESP32 | Fio preto, 0V, GND ou +24V. |

**Resumo visual em uma linha (verificação rápida antes de ligar):**
  - **Terminal 1 (Referência):** 0V (24V) + Preto + GND do ESP32
  - **Terminal 2 (Sinal):** Amarelo (OUT 4–20 mA) + Pino D34 (fisicamente isolado do Terminal 1)

## **4.3. Sensor de Vibração — Módulo Azul Var1.5 (Lado Inferior da Placa)**
| **Pino do Sensor** | **Cor do Fio** | **Destino no ESP32** | **Observação** |
| :- | :- | :- | :- |
| + (VCC) | Alimentação positiva | 3V3 (lado inferior) | Garante saída lógica segura em 3,3 V. |
| - (GND) | Negativo / Terra | GND (lado inferior, ao lado do 3V3) | Interligado internamente ao GND do lado superior. |
| Dout (Sinal Digital) | Roxo | Pino D4 | Entrada digital para detecção de vibração (ou interrupção). |

## **4.4. Alimentação**
  - **ESP32:** Alimentado primariamente por conexão USB-C (5 V), fornecendo o barramento interno regulado de 3,3 V.
  - **Encoder RE38-20MA-1M:** Alimentado exclusivamente pela fonte externa de 24 V DC para sustentar o loop de corrente.
  - **Referência de Terra (GND Comum):** O terminal 0 V da fonte industrial de 24 V DC deve estar estritamente equalizado ao barramento GND do ESP32 (no Terminal 1 do resistor), unificando a malha de leitura do sinal analógico.

# **5. Procedimento de Verificação e Segurança**
1.  **Inspeção física do resistor:** antes de energizar, confirme visualmente e com multímetro (continuidade) que o **Terminal 1 (Referência)** e o **Terminal 2 (Sinal)** não estão em curto entre si.
2.  **Teste preliminar de saída de tensão:** mantenha o condutor do pino D34 desconectado. Energize a fonte de alimentação de 24 V DC e posicione o multímetro na escala de tensão contínua (DC Volts) entre o Terminal 2 (amarelo) e o Terminal 1 (preto/0V).
3.  **Validação de excursão da escala:** verifique a leitura de aproximadamente 0,6 V com o cabo em repouso (totalmente recolhido). Tracione o cabo gradualmente até 1000 mm e observe o aumento proporcional até cerca de 3,0 V.
4.  **Equipotencialização e integridade térmica:** confirme que o 0 V da fonte de 24 V e o GND do ESP32 compartilham o mesmo potencial (0 V) e que o resistor de 150 Ω não apresenta aquecimento.
5.  **Conformidade do nível lógico:** assegure que o módulo de vibração esteja alimentado em 3V3 (nunca 5 V) para proteger o pino D4 do ESP32.

# **6. Próximos Passos**
  - Desenvolver e compilar o código de leitura analógica do pino D34 no ESP32 e interrupção externa no pino D4.
  - Efetuar testes de repetibilidade, calibração de escala e validação de ponto zero antes da instalação em campo.

# **7. Código de Exemplo (ESP32 - Arduino IDE / PlatformIO)**
O código utiliza as bibliotecas:
  - **\<Arduino.h\>:** API base do framework Arduino/ESP32 (pinMode, millis, micros, interrupções).
  - **\<esp\_adc\_cal.h\>:** Caracterização e calibração do ADC do ESP32 utilizando eFuse/Vref para leituras precisas em milivolts.
  - **\<math.h\>:** Funções matemáticas padrão em ponto flutuante.

```cpp
/*
 * ============================================================================
 * PROJETO: Geofissura - Fissurômetro (Versão 2)
 * ARQUIVO: geofissura_fissurometro.ino
 * PLATAFORMA: ESP32 WROOM-32D (Arduino IDE / PlatformIO)
 *
 * DESCRIÇÃO:
 *   Lê o deslocamento/abertura de fissura via encoder linear RE38-20MA-1M
 *   (saída 4-20 mA convertida em 0,6 V - 3,0 V por resistor shunt de 150 Ω
 *   no pino ADC D34) e detecta eventos de vibração via módulo Var1.5
 *   (saída digital no pino D4 com interrupção externa e debounce).
 *
 * RESUMO DOS TERMINAIS DO RESISTOR (150 Ω):
 *   - Terminal 1 (Referência): 0V (24V) + Preto (encoder) + GND ESP32
 *   - Terminal 2 (Sinal):      Amarelo (OUT 4-20 mA) + Pino D34 ESP32
 * ============================================================================
 */

#include <Arduino.h>
#include <esp_adc_cal.h>
#include <math.h>

// 1. Definições de pinos e parâmetros elétricos
constexpr int PIN_ENCODER_ADC   = 34;     // D34 (ADC1_CH6 - somente entrada)
constexpr int PIN_VIBRACAO_DOUT = 4;      // D4  (entrada digital + interrupção)

constexpr float SHUNT_OHMS      = 150.0f; // Resistor shunt de 150 Ω
constexpr float CORRENTE_MIN_MA = 4.0f;   // 0 mm (cabo recolhido)
constexpr float CORRENTE_MAX_MA = 20.0f;  // 1000 mm (curso total)
constexpr float CURSO_MAX_MM    = 1000.0f;

// Parâmetros do ADC do ESP32
constexpr adc1_channel_t ADC_CANAL     = ADC1_CHANNEL_6;
constexpr adc_bits_width_t ADC_LARGURA = ADC_WIDTH_BIT_12;
constexpr adc_atten_t ADC_ATENUACAO    = ADC_ATTEN_DB_11;
constexpr uint32_t VREF_PADRAO_MV      = 1100;

// Amostragem, filtragem e temporização
constexpr int AMOSTRAS_ADC             = 64;
constexpr float EMA_ALPHA              = 0.15f;
constexpr unsigned long INTERVALO_LOG_MS = 500;
constexpr unsigned long DEBOUNCE_VIB_MS  = 50;

// 2. Estado global e variáveis compartilhadas com ISR
esp_adc_cal_characteristics_t adc_chars;
bool adc_calibrado = false;

float offset_mm = 0.0f;
float deslocamento_filtrado_mm = 0.0f;
bool filtro_inicializado = false;

volatile uint32_t contador_pulsos_vib = 0;
volatile uint32_t ultimo_pulso_us = 0;
volatile bool flag_evento_vib = false;

unsigned long ultimo_log_ms = 0;
uint32_t ultimo_contador_registrado = 0;

// 3. Rotina de Interrupção (ISR) — Sensor de vibração
void IRAM_ATTR isrVibracao() {
  uint32_t agora_us = micros();
  if ((agora_us - ultimo_pulso_us) >= (DEBOUNCE_VIB_MS * 1000UL)) {
    contador_pulsos_vib++;
    ultimo_pulso_us = agora_us;
    flag_evento_vib = true;
  }
}

// 4. Funções auxiliares de leitura e conversão
void configurarADC() {
  adc1_config_width(ADC_LARGURA);
  adc1_config_channel_atten(ADC_CANAL, ADC_ATENUACAO);

  esp_adc_cal_value_t tipo_cal = esp_adc_cal_characterize(
      ADC_UNIT_1,
      ADC_ATENUACAO,
      ADC_LARGURA,
      VREF_PADRAO_MV,
      &adc_chars
  );
  adc_calibrado = (tipo_cal == ESP_ADC_CAL_VAL_EFUSE_TP ||
                   tipo_cal == ESP_ADC_CAL_VAL_EFUSE_VREF ||
                   tipo_cal == ESP_ADC_CAL_VAL_DEFAULT_VREF);
}

float lerTensaoShuntVolts() {
  uint64_t soma_raw = 0;
  for (int i = 0; i < AMOSTRAS_ADC; i++) {
    soma_raw += adc1_get_raw(ADC_CANAL);
  }
  uint32_t raw_medio = static_cast<uint32_t>(soma_raw / AMOSTRAS_ADC);

  uint32_t mv = esp_adc_cal_raw_to_voltage(raw_medio, &adc_chars);
  return static_cast<float>(mv) / 1000.0f;
}

float correnteParaMm(float corrente_ma) {
  float frac = (corrente_ma - CORRENTE_MIN_MA) / (CORRENTE_MAX_MA - CORRENTE_MIN_MA);
  float mm = frac * CURSO_MAX_MM;
  if (mm < 0.0f) mm = 0.0f;
  if (mm > CURSO_MAX_MM) mm = CURSO_MAX_MM;
  return mm;
}

void processarComandosSeriais(float deslocamento_bruto_mm) {
  while (Serial.available() > 0) {
    char cmd = static_cast<char>(Serial.read());
    if (cmd == 'z' || cmd == 'Z') {
      offset_mm = deslocamento_bruto_mm;
      Serial.printf("[CAL] Zero ajustado! Offset atual: %.2f mm\n", offset_mm);
    } else if (cmd == 'r' || cmd == 'R') {
      offset_mm = 0.0f;
      Serial.println("[CAL] Offset resetado para 0.00 mm.");
    }
  }
}

// 5. Setup e Loop principal
void setup() {
  Serial.begin(115200);
  delay(300);

  configurarADC();

  pinMode(PIN_VIBRACAO_DOUT, INPUT);
  attachInterrupt(digitalPinToInterrupt(PIN_VIBRACAO_DOUT), isrVibracao, CHANGE);

  Serial.println("====================================================");
  Serial.println("Geofissura - Fissurometro iniciado (v2)");
  Serial.printf("Calibracao ADC ativa: %s | Shunt: %.1f ohm\n",
                adc_calibrado ? "SIM" : "PADRAO", SHUNT_OHMS);
  Serial.println("Comandos seriais: [Z] zerar fissura | [R] resetar zero");
  Serial.println("====================================================");
}

void loop() {
  float tensao_v = lerTensaoShuntVolts();
  float corrente_ma = (tensao_v / SHUNT_OHMS) * 1000.0f;
  float deslocamento_bruto_mm = correnteParaMm(corrente_ma);

  processarComandosSeriais(deslocamento_bruto_mm);

  float deslocamento_relativo_mm = deslocamento_bruto_mm - offset_mm;
  if (!filtro_inicializado) {
    deslocamento_filtrado_mm = deslocamento_relativo_mm;
    filtro_inicializado = true;
  } else {
    deslocamento_filtrado_mm =
        (EMA_ALPHA * deslocamento_relativo_mm) +
        ((1.0f - EMA_ALPHA) * deslocamento_filtrado_mm);
  }

  noInterrupts();
  uint32_t pulsos_atuais = contador_pulsos_vib;
  bool houve_evento = flag_evento_vib;
  flag_evento_vib = false;
  interrupts();

  uint32_t novos_pulsos = pulsos_atuais - ultimo_contador_registrado;
  ultimo_contador_registrado = pulsos_atuais;

  unsigned long agora_ms = millis();
  if (houve_evento || (agora_ms - ultimo_log_ms >= INTERVALO_LOG_MS)) {
    ultimo_log_ms = agora_ms;

    const char* status_loop = "OK";
    if (corrente_ma < 3.5f) status_loop = "ABERTO/BAIXO";
    else if (corrente_ma > 21.5f) status_loop = "ALTO/SATURADO";

    Serial.printf("t=%lu ms | V=%.3f V | I=%.2f mA (%s) | Fissura=%.2f mm | Vib_total=%lu (+%lu)\n",
                  agora_ms,
                  tensao_v,
                  corrente_ma,
                  status_loop,
                  deslocamento_filtrado_mm,
                  static_cast<unsigned long>(pulsos_atuais),
                  static_cast<unsigned long>(novos_pulsos));
  }
}
```

## **Notas de Teste de Bancada**
  - **Polaridade da vibração (D4):** o código usa CHANGE para não perder o primeiro disparo do módulo Var1.5; se o pino ficar oscilando em repouso, troque para RISING ou FALLING e ajuste DEBOUNCE\_VIB\_MS.
  - **Faixa de 4–20 mA:** se com o cabo recolhido a leitura ficar ligeiramente fora de 0,60 V, use o comando Z no monitor serial para definir o zero da fissura.