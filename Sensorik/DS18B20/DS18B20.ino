// Bibliotheken für den Temperatursensor
#include <OneWire.h>
#include <DallasTemperature.h>

// Datenleitung an Pin 12
const int oneWireBus = 12;

// Verbindung zum Sensor und Sensorobjekt
OneWire oneWire(oneWireBus);
DallasTemperature sensor(&oneWire);

// Start der Schnittstelle und des Sensors
void setup() {
  Serial.begin(115200);
  sensor.begin();
}

void loop() {
  // Temperatur messen und Wert auslesen
  sensor.requestTemperatures();
  float temperatur = sensor.getTempCByIndex(0);

  // Ausgabe der Bodentemperatur im Serial Monior
  Serial.println("----Temperature-----");
  Serial.print(temperatur);
  Serial.println("ºC");

  // Wartezeit von 5 s
  delay(5000);
}