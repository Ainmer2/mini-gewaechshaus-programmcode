// Bibliothek für DHT22
#include "DHTesp.h"

// Datenleitung an Pin 15
const int DHT_PIN = 15;

// Objekt für den Sensor
DHTesp dhtSensor;

// Start der serielle Schnittstelle und des Sensors
void setup() {
  Serial.begin(115200);
  dhtSensor.setup(DHT_PIN, DHTesp::DHT22);
}

void loop() {
  // Auslesen von Temperatur und Luftfeuchte
  TempAndHumidity messwerte = dhtSensor.getTempAndHumidity();
  // Anzeige der Werte mit Einheiten
  Serial.println("Temperatur: " + String(messwerte.temperature, 2) + " °C");
  Serial.println("Luftfeuchtigkeit: " + String(messwerte.humidity, 1) + " %");
  Serial.println("---");
  // Messpause von 2 s
  delay(2000);
}