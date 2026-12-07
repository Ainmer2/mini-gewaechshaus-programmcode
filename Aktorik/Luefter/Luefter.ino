// Pins für Lüfterrelais und Taster
const int RELAY_PIN = 4;
const int BUTTON_PIN = 5;

// Speicherung ob Lüfter an oder aus
bool fanOn = false;

void setup() {
  // Start der Schnittstelle für die Anzeige
  Serial.begin(115200);

  // Relais beim Start aus
  digitalWrite(RELAY_PIN, HIGH);
  pinMode(RELAY_PIN, OUTPUT);

  // Interner Widerstand für Taster (Pull-up)
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // Anzeige des Startzustands
  Serial.println("System bereit");
  Serial.println("Luefter AUS");
}

void loop() {
  // Prüfen ob Taster gedrückt (LOW)
  if (digitalRead(BUTTON_PIN) == LOW) {
    // Kurze Wartezeit gegen mehrfaches Erkennen eines Tastendrucks
    delay(50);

    if (digitalRead(BUTTON_PIN) == LOW) {
      // Wechsel zwischen an und aus
      fanOn = !fanOn;

      // Relais an bei LOW
      digitalWrite(RELAY_PIN,
                   fanOn ? LOW : HIGH);

      // Anzeige ob Lüfter an oder aus
      Serial.println(fanOn ? "Luefter EIN"
                           : "Luefter AUS");

      // Warten auf Loslassen des Taster
      while (digitalRead(BUTTON_PIN) == LOW) {
        delay(10);
      }

      // Erneute kurze Wartezeit gegen Störungen durch Taster
      delay(50);
    }
  }
}