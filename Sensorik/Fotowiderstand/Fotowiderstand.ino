// Anschluss des Spannungsteilers an Pin 5
const int fotowiderstand_pin = 5;
// Grenzwert für hell und dunkel
const int schwelle = 1500;

// Start der Schnittstelle und Einstellung auf 12 Bit
void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
}

void loop() {
  // Spannung auslesen und als Zahl speichern
  int wert = analogRead(fotowiderstand_pin);

  // Ausgabe des Messwert
  Serial.print("Helligkeit: ");
  Serial.print(wert);

  // Vergleich mit dem Grenzwert
  if (wert < schwelle) {
    Serial.println("  -> dunkel");
  } else {
    Serial.println("  -> hell");
  }

  // Messpause von 1 s
  delay(1000);
}