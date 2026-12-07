// Pins für Fotowiderstand und Lampenrelais
const int LDR_PIN = 5;
const int LAMPE_PIN = 18;

// Zwei verschiedene Grenzwerte gegen ständiges An- und Ausschalten
const int SCHWELLE_DUNKEL = 1200;
const int SCHWELLE_HELL = 1800;

// Speicherung ob Lampe an oder aus
bool lampeAn = false;

void setup() {
  // Start der Schnittstelle und Einstellung auf 12 Bit
  Serial.begin(115200);
  analogReadResolution(12);
  // Lampe beim Start aus (HIGH)
  digitalWrite(LAMPE_PIN, HIGH);
  pinMode(LAMPE_PIN, OUTPUT);
}

void loop() {
  // Helligkeit als Zahlenwert auslesen
  int wert = analogRead(LDR_PIN);

  // Lampe an bei Dunkelheit, aus oberhalb des zweiten Grenzwerts
  if (!lampeAn && wert < SCHWELLE_DUNKEL) {
    lampeAn = true;
    digitalWrite(LAMPE_PIN, LOW);
  } else if (lampeAn && wert > SCHWELLE_HELL) {
    lampeAn = false;
    digitalWrite(LAMPE_PIN, HIGH);
  }

  // Anzeige von Helligkeit und Lampenzustand
  Serial.print("Helligkeit: ");
  Serial.print(wert);
  Serial.print("  Lampe: ");
  Serial.println(lampeAn ? "an" : "aus");

  // Messpause von 1 s
  delay(1000);
}