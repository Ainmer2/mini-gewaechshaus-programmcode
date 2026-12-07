// Signalausgang an Pin 4
const int sensorPin = 4;

// Zähler für empfangene Signale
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

  // Umrechnug der Signalanzahl in Hz
  unsigned long anzahl = signale;
  unsigned long frequenz = anzahl * 10;

  // Anzeige der Frequenz zum Bestimmen der Vergleichswerte
  Serial.print("Frequenz: ");
  Serial.print(frequenz);
  Serial.println(" Hz");

  // Wartezeit bis zur nächsten Messung
  delay(900);
}