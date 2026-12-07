// Anschluss des Relais an Pin 16
const int PUMPE_PIN = 16;

// Pumpe beim Start aus (HIGH)
void setup() {
 digitalWrite(PUMPE_PIN, HIGH);
pinMode(PUMPE_PIN, OUTPUT);
}

void loop() {
 // Pumpe durch LOW für 5 s einschalten
 digitalWrite(PUMPE_PIN, LOW);
delay(5000);
// Pumpe aus und 10 s Wartezeit
digitalWrite(PUMPE_PIN, HIGH);
 delay(10000);
}