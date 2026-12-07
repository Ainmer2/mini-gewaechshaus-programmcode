// Signalausgang an Pin 4
const int sensorPin = 4;

// Frequenzen für trockenen und nassen Boden (0 % und 100 %)
const long frequenzTrocken = 8425;
const long frequenzNass = 3267;

// Zähler für eingehende Signale
volatile unsigned long signale = 0;

// Zähler um 1 erhöhen bei Wechsel von LOW auf HIGH
void IRAM_ATTR signaleZaehlen() {
  signale++;
}

// Start der Schnittstelle und Einstellung des Eingangs
void setup() {
  Serial.begin(115200);
  pinMode(sensorPin, INPUT);
  // Aufruf der Zählfunktion bei Wechsel auf HIGH
  attachInterrupt(digitalPinToInterrupt(sensorPin), signaleZaehlen, RISING);
}

void loop() {
  // Signale für 100 ms zählen
  signale = 0;
  delay(100);

  // Berechnung der Signale pro Sekunde (Hz)
  unsigned long anzahl = signale;
  long frequenz = anzahl * 10;

  // Umrechnung der Frequenz in Bodenfeuchte in %
  float feuchte = (float)(frequenzTrocken - frequenz) / (frequenzTrocken - frequenzNass) * 100.0;

  // Werte zwischen 0 und 100 %
  if (feuchte < 0.0) feuchte = 0.0;
  if (feuchte > 100.0) feuchte = 100.0;

  // Anzeige von Frequenz und Bodenfeuchte
  Serial.println("---- Bodenfeuchte ----");

  Serial.print("Frequenz: ");
  Serial.print(frequenz);
  Serial.println(" Hz");

  Serial.print("Feuchte: ");
  Serial.print(feuchte, 2);
  Serial.println(" %");

  // Wartezeit bis zur nächste Messung
  delay(900);
}