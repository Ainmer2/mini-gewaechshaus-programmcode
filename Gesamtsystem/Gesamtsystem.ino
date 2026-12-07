// Bibliotheken für die Sensoren
#include <DHT.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Wire.h>
#include <BH1750.h>
// WLAN, Webserver und dauerhafte Speicherung
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
// Funktionen zum Zählen von Signalen, Schalten der Pins, Zeitmessung und Speichern
#include <driver/pulse_cnt.h>
#include <driver/gpio.h>
#include <esp_timer.h>
#include <nvs.h>
// Hilfsfunktionen für Uhrzeit, Zahlen und Listen
#include <time.h>
#include <stdlib.h>
#include <initializer_list>

// 1 - Anschlüsse und Einstellungen
const int TESTFUNKTIONEN = 0;    // 0 = realer Aufbau, 1 = Wokwi-Testbetrieb
// Pins für Bodenfeuchte, Luft- und Bodentemperatur
const int GIESOMAT = 4, DHT_PIN = 15, ERDE_PIN = 12;
// Leitungen für Daten und Takt des BH1750
const int SDA_PIN = 8, SCL_PIN = 9;
// Pins der drei Relais (LOW = an)
const int PUMPE = 16, LUEFTER = 17, LAMPE = 18;
const bool KALIBRIERT = false;    // Pumpe erst nach Kalibrierung freigeben
const float TROCKEN_HZ = 8425, NASS_HZ = 3267; // Vergleichswerte aus Literatur, Tabelle 9
// Erlaubter Bereich der Frequenz in Hz
const float MIN_HZ = 2000, MAX_HZ = 11000;
// WLAN-Name und Zugangsdaten der Webseite
const char WLAN_NAME[] = "Mini-Gewaechshaus";
const char WLAN_PASS[] = "BitteAendern2026"; // WLAN-Passwort (Platzhalter)
const char* const WEB_PASS = TESTFUNKTIONEN ? "kresse" : "BitteAendern"; // Passwort für Grenzwerte und Uhrzeit (Platzhalter)
// Grenzwerte für Bodenfeuchte (%), Temperatur (°C), Luftfeuchte (%) und Licht (lx)
float bodenEin = 35, tempEin = 26, feuchteEin = 80, lichtEin = 3000;
// Beleuchtungszeit von 6 bis 22 Uhr
const int LICHT_START = 6, LICHT_ENDE = 22;
// Abstand zwischen Messungen und Giessdauer in Millisekunden
const unsigned long MESS_MS = 2000, GIESS_MS = 3000;
// Pausen zwischen Bewässerung und zwischen Lampenschaltungen
const unsigned long PAUSE_MS = 20UL * 60000, LICHT_PAUSE_MS = 600000;
// 24 h Betriebszeit und maximale Anzahl der Bewässerungen
const unsigned long TAG_S = 86400;
const int MAX_GIESSEN = 8;

// 2 - Sensoren, Webseite und gespeicherte Zustände
// Objekte für Luftklima, Bodentemperatur und Licht
DHT dht(DHT_PIN, DHT22);
OneWire oneWire(ERDE_PIN);
DallasTemperature ds18b20(&oneWire);
BH1750 bh1750(0x23);
// Webserver und dauerhafter Speicher
WebServer server(80);
Preferences speicher;
// Zähler des ESP32 und Timer für die Pumpe
pcnt_unit_handle_t zaehler = nullptr;
esp_timer_handle_t pumpenTimer = nullptr;
// Speicherung ob Zähler, Lichtsensor und Timer funktionieren
bool pcntOK = false, bhOK = false, timerOK = false;
// Aktuelle Messwerte, NAN bei ungültigen Werten
float temperatur = NAN, luftfeuchte = NAN, erdtemperatur = NAN;
float hz = NAN, boden = NAN, lux = NAN, lampenLux = NAN, luxVorher = NAN;
// Speicherung ob Pumpe, Lüfter und Lampe an oder aus
bool pumpeAn = false, luefterAn = false, lampeAn = false;
// Variablen für laufende Vorgänge und Schaltvorgänge
bool lichtGeschaltet = false, lichtMessen = false, giessZyklus = false;
bool luefterGeschaltet = false;
// Zeitpunkte der Lüfterschaltungen und Pausen
unsigned long luefterSeit = 0, lueftungTakt = 0;
// Lichtbeginn und Ende der Dunkelphase in Mikrosekunden
int64_t lichtStartUs = 0, dunkelBisUs = 0;
// Anzahl der Messungen mit zu trockenem Boden in Folge
int trockenMessungen = 0;
// Zeitpunkte für Messungen, Lampenschaltung und Sensorneustart
unsigned long letzteMessung = 0, lichtSeit = 0, bhVersuch = 0;
// Beginn und Dauer der Bewässerungspause
unsigned long warteSeit = 0, warteDauer = 30000;
// Gespeicherte Zeiten für Frequenz, Pumpenlaufzeit und Uhrzeit
int64_t zaehlerSeit = 0, pumpenStart = 0, zeitBasis = 0, zeitSeit = 0;
// Schutz gegen gleichzeitige Änderungen der Pumpendaten
portMUX_TYPE pumpenMux = portMUX_INITIALIZER_UNLOCKED;
bool timerAktiv = false;          // Gemeinsame Variable von Timer und Hauptprogramm

// Gespeicherte Bewässerungen der letzten 24 h Betriebszeit
// Erhalt der gespeicherten Betriebszeit auch bei ausgeschaltetem ESP32
struct Protokoll {
  // Betriebszeit, Startzeiten und Anzahl der Bewässerungen
  uint32_t basis;
  uint32_t start[MAX_GIESSEN];
  uint32_t anzahl;
} protokoll = {};
// Speicherstatus und gespeicherte Betriebszeit
bool protokollOK = false;
uint32_t betriebsBasis = 0;

// 3 - Relais, Betriebszeit und Speicherung der Bewässerungen
void relais(int pin, bool an) {
  gpio_set_level((gpio_num_t)pin, an ? 0 : 1); // LOW = Relais an, HIGH = Relais aus
}
// Bewässerung im Testmodus oder nach gültiger Kalibrierung erlauben
bool freigabe() {
  return (TESTFUNKTIONEN || KALIBRIERT) && MIN_HZ > 0 &&
         MIN_HZ <= NASS_HZ && NASS_HZ < TROCKEN_HZ && TROCKEN_HZ <= MAX_HZ;
}
// Gesamte bisherige Betriebszeit
uint32_t betriebszeit() {
  return betriebsBasis + esp_timer_get_time() / 1000000ULL;
}
// Entfernung der Bewässerungen älter als 24 h Betriebszeit
void alteGiessstoesseEntfernen() {
  uint32_t jetzt = betriebszeit();
  int n = 0;
  for (uint32_t i = 0; i < protokoll.anzahl; i++) {
    if (jetzt - protokoll.start[i] < TAG_S) protokoll.start[n++] = protokoll.start[i];
  }
  protokoll.anzahl = n;
}
// Speicherung der bisherigen Bewässerungen im Flash
bool protokollSpeichern() {
  protokoll.basis = betriebszeit();
  if (!speicher.begin("einfach-giessen", false)) return false;
  bool ok = speicher.putBytes("protokoll", &protokoll, sizeof(protokoll)) == sizeof(protokoll);
  speicher.end();
  return ok;
}
// Gespeicherte Daten laden oder neu anlegen
bool protokollLaden() {
  nvs_handle_t handle;
  esp_err_t fehler = nvs_open("einfach-giessen", NVS_READONLY, &handle);
  if (fehler == ESP_ERR_NVS_NOT_FOUND) return protokollSpeichern();
  if (fehler != ESP_OK) return false;
  size_t laenge = sizeof(protokoll);
  fehler = nvs_get_blob(handle, "protokoll", &protokoll, &laenge);
  nvs_close(handle);
  // Überprüfung der Anzahl, Datengröße und Reihenfolge der Zeiten
  if (fehler != ESP_OK || laenge != sizeof(protokoll) || protokoll.anzahl > MAX_GIESSEN) return false;
  for (uint32_t i = 0; i < protokoll.anzahl; i++) {
    if (protokoll.start[i] > protokoll.basis ||
        (i && protokoll.start[i] < protokoll.start[i - 1])) return false;
  }
  betriebsBasis = protokoll.basis;
  return true;
}

// 4 - Zählen der Signale beim Wechsel auf HIGH an Pin 4
void giesomatStarten() {
  // Einstellung des eingebauten Zählers und Eingangs
  pcnt_unit_config_t u = {};
  u.low_limit = -1; u.high_limit = 30000; u.flags.accum_count = 1;
  pcnt_chan_config_t c = {};
  c.edge_gpio_num = GIESOMAT; c.level_gpio_num = -1;
  pcnt_channel_handle_t kanal = nullptr;
  pcnt_glitch_filter_config_t filter = {};
  filter.max_glitch_ns = 100; // Filter für sehr kurze störende Signale, Startwert 100 ns
  // Einrichten des Zählers und Herausfiltern von Störungen
  pcntOK = pcnt_new_unit(&u, &zaehler) == ESP_OK &&
    pcnt_new_channel(zaehler, &c, &kanal) == ESP_OK &&
    pcnt_channel_set_edge_action(kanal, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_HOLD) == ESP_OK &&
    pcnt_unit_add_watch_point(zaehler, 30000) == ESP_OK &&
    pcnt_unit_set_glitch_filter(zaehler, &filter) == ESP_OK &&
    pcnt_unit_enable(zaehler) == ESP_OK && pcnt_unit_clear_count(zaehler) == ESP_OK &&
    pcnt_unit_start(zaehler) == ESP_OK;
  zaehlerSeit = esp_timer_get_time();
}
// Berechnung der Signale pro Sekunde aus Anzahl und Messdauer
float frequenzMessen() {
  if (!pcntOK) return NAN;
  int impulse = 0;
  if (pcnt_unit_get_count(zaehler, &impulse) != ESP_OK) { pcntOK = false; return NAN; }
  int64_t jetzt = esp_timer_get_time();
  float dauer = (jetzt - zaehlerSeit) / 1000000.0;
  if (pcnt_unit_clear_count(zaehler) != ESP_OK) { pcntOK = false; return NAN; }
  zaehlerSeit = jetzt;
  return dauer > 0 && impulse >= 0 ? impulse / dauer : NAN;
}

// 5 - Sensorwerte alle 2 s erfassen und prüfen
void messen() {
  // Messung und Prüfung von Lufttemperatur und Luftfeuchte
  temperatur = dht.readTemperature();
  luftfeuchte = dht.readHumidity();
  if (!isfinite(temperatur) || temperatur < -40 || temperatur > 80) temperatur = NAN;
  if (!isfinite(luftfeuchte) || luftfeuchte < 0 || luftfeuchte > 100) luftfeuchte = NAN;
  // Bodentemperatur auslesen und nächste Messung starten
  erdtemperatur = ds18b20.getTempCByIndex(0);
  if (!isfinite(erdtemperatur) || erdtemperatur < -55 || erdtemperatur > 125) erdtemperatur = NAN;
  ds18b20.requestTemperatures();
  // Frequenz messen und bei gültiger Kalibrierung in Bodenfeuchte in % umrechnen
  hz = frequenzMessen();
  boden = freigabe() && isfinite(hz) && hz >= MIN_HZ && hz <= MAX_HZ
    ? constrain((TROCKEN_HZ - hz) * 100.0f / (TROCKEN_HZ - NASS_HZ), 0.0f, 100.0f) : NAN;
  // Helligkeit in Lux und Neustart des Sensors bei Fehlern
  lux = bhOK ? bh1750.readLightLevel() : NAN;
  if (!isfinite(lux) || lux < 0) {
    lux = NAN; bhOK = false;
    if (!pumpeAn && millis() - bhVersuch >= 10000) {
      bhVersuch = millis();
      bhOK = bh1750.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, 0x23, &Wire);
    }
  }
  // Ausgabe aller Sensordaten im Serial Monior
  Serial.printf("Luft %.1f C | rF %.0f %% | Erde %.1f C | Giesomat %.0f Hz | Boden %.0f %% | Licht %.0f lx\n",
                temperatur, luftfeuchte, erdtemperatur, hz, boden, lux);
}

// 6 - Bewässerung: 3 s an, 20 min Pause, maximal 8 mal je 24 h Betriebszeit
// Funktion zum Abschalten der Pumpe nach Ablauf des Timers
void pumpenTimerEnde(void*) {
  portENTER_CRITICAL(&pumpenMux);
  relais(PUMPE, false);
  timerAktiv = false;
  portEXIT_CRITICAL(&pumpenMux);
}
// Pumpe aus und Wartezeit für das Einsickern des Wassers
void pumpeStoppen() {
  esp_timer_stop(pumpenTimer);
  portENTER_CRITICAL(&pumpenMux);
  relais(PUMPE, false); timerAktiv = false;
  portEXIT_CRITICAL(&pumpenMux);
  pumpeAn = false; trockenMessungen = 0;
  warteSeit = millis(); warteDauer = PAUSE_MS;
}
// Prüfung ob Bewässerung erlaubt und Speicherung der neuen Bewässerung
void pumpeStarten() {
  if (!freigabe() || !timerOK || !protokollOK) return;
  alteGiessstoesseEntfernen();
  if (protokoll.anzahl >= MAX_GIESSEN) return;
  protokoll.start[protokoll.anzahl++] = betriebszeit();
  protokollOK = protokollSpeichern(); // Bewässerung vor Einschalten des Relais speichern
  if (!protokollOK) return;
  if (betriebszeit() - protokoll.start[protokoll.anzahl - 1] > 1) {
    timerOK = false; return; // Kein Pumpenstart bei zu langsamer Speicherung
  }
  // Startzeit und Timerstatus vor gleichzeitigem Zugriff schützen
  portENTER_CRITICAL(&pumpenMux);
  timerAktiv = true; pumpenStart = esp_timer_get_time();
  portEXIT_CRITICAL(&pumpenMux);
  // Timer zum Ausschalten vor dem Einschalten starten
  if (esp_timer_start_once(pumpenTimer, GIESS_MS * 1000ULL) != ESP_OK) {
    timerOK = false; pumpeStoppen(); return;
  }
  portENTER_CRITICAL(&pumpenMux);
  // Pumpenstart nur innerhalb der erlaubten Zeit
  if (timerAktiv && esp_timer_get_time() - pumpenStart < GIESS_MS * 1000LL) {
    relais(PUMPE, true); pumpeAn = true;
  }
  portEXIT_CRITICAL(&pumpenMux);
  if (!pumpeAn) { timerOK = false; pumpeStoppen(); }
}
// Zusätzliche Kontrolle der Pumpenlaufzeit
void pumpeUeberwachen() {
  if (!pumpeAn) return;
  portENTER_CRITICAL(&pumpenMux);
  bool aktiv = timerAktiv;
  portEXIT_CRITICAL(&pumpenMux);
  if (!aktiv) pumpeStoppen();
  else if (esp_timer_get_time() - pumpenStart >= (GIESS_MS + 50) * 1000LL) {
    timerOK = false; pumpeStoppen(); // Zusätzliche Abschaltung durch die Hauptschleife
  }
}
// Abbruch bei falscher Messung oder ausreichend feuchtem Boden
void bewaessern() {
  if (!isfinite(boden) || boden >= bodenEin + 20) {
    trockenMessungen = 0; giessZyklus = false;
    if (pumpeAn) pumpeStoppen();
    return;
  }
  // Prüfung ob Pumpe läuft, Fehler vorliegen oder Wartezeit abgelaufen
  if (pumpeAn || !timerOK || !protokollOK || millis() - warteSeit < warteDauer) return;
  // Bewässerung nach drei zu trockenen Messwerten in Folge
  if (boden < bodenEin) trockenMessungen++; else trockenMessungen = 0;
  if (trockenMessungen >= 3) giessZyklus = true;
  if (giessZyklus) { trockenMessungen = 0; pumpeStarten(); }
}

// 7 - Gemeinsame Steuerung beider Lüfter
void belueften() {
  // Unterschiedliche Grenzwerte für an und aus
  float tGrenze = luefterAn ? tempEin - 2 : tempEin;
  float fGrenze = luefterAn ? feuchteEin - 10 : feuchteEin;
  unsigned long jetzt = millis();
  if (jetzt - lueftungTakt >= 3600000UL) lueftungTakt = jetzt;
  // Zusätzliche Belüftung für 5 min pro Betriebsstunde
  bool intervall = lueftungTakt != 0 && jetzt - lueftungTakt < 300000UL;
  // Prüfung ob Lüftung nach Zeit, Temperatur oder Luftfeuchte nötig
  bool bedarf = intervall || (isfinite(temperatur) && temperatur >= tGrenze) ||
                             (isfinite(luftfeuchte) && luftfeuchte >= fGrenze);
  // Lüfter mindestens 2 min an und mindestens 1 min aus
  unsigned long mindest = luefterAn ? 120000UL : 60000UL;
  if (bedarf != luefterAn && (!luefterGeschaltet || jetzt - luefterSeit >= mindest)) {
    luefterAn = bedarf; luefterGeschaltet = true; luefterSeit = jetzt;
    relais(LUEFTER, luefterAn);
  }
}

// 8 - Lichtsteuerung von 6 bis 22 Uhr
// Aktuelle Stunde aus übertragener Uhrzeit und Laufzeit berechnen
int stunde() {
  if (!zeitBasis) return -1;
  time_t jetzt = zeitBasis + (esp_timer_get_time() - zeitSeit) / 1000000LL;
  struct tm ort = {};
  localtime_r(&jetzt, &ort);
  return ort.tm_hour;
}
// Lampe schalten, Zeit und vorherige Helligkeit merken
void lichtSchalten(bool an) {
  lampeAn = an; relais(LAMPE, an);
  lichtSeit = millis(); lichtGeschaltet = true;
  lampenLux = NAN; lichtMessen = an; luxVorher = lux;
  if (an) lichtStartUs = esp_timer_get_time();
}
void beleuchten() {
  // Aktuelle Stunde und Laufzeit
  int h = stunde();
  int64_t jetzt = esp_timer_get_time();
  // 6 h Dunkelphase nach 18 h durchgehender Beleuchtung
  if (lampeAn && jetzt - lichtStartUs >= 18LL * 3600000000LL)
    dunkelBisUs = jetzt + 6LL * 3600000000LL;
  if (h < LICHT_START || h >= LICHT_ENDE || !isfinite(lux) || jetzt < dunkelBisUs) {
    if (lampeAn) lichtSchalten(false); // Lampe aus bei Dunkelphase oder ungültiger Messung
    return;
  }
  // Ungefähre zusätzliche Helligkeit durch die Lampe
  if (lichtMessen) {
    lampenLux = max(0.0f, lux - luxVorher); lichtMessen = false;
  }
  // Wartezeit zwischen Schaltungen und Berechnung des Tageslichts
  if (lichtGeschaltet && millis() - lichtSeit < LICHT_PAUSE_MS) return;
  float tageslicht = lampeAn ? max(0.0f, lux - lampenLux) : lux;
  // Lampe nach Helligkeitswert an oder aus
  if (!lampeAn && tageslicht < lichtEin) lichtSchalten(true);
  else if (lampeAn && tageslicht > lichtEin + 2000) lichtSchalten(false);
}

// 9 - Webseite im eigenen WLAN
// Code der Webseite im Programmspeicher
const char SEITE[] PROGMEM = R"HTML(<!doctype html>
<html lang="de"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Mini-Gewächshaus</title>
<!-- Gestalltung der Webseite -->
<style>
body{font:16px Arial;max-width:620px;margin:20px auto;padding:0 12px;color:#234;}
h1{color:#286339}table{width:100%;border-collapse:collapse}td{padding:10px;border-bottom:1px solid #ddd}
input,button{padding:8px;margin:5px 0;max-width:95%}label{display:block}button{cursor:pointer}
</style>
<!-- Tabelle für Messwerte und Zustand der Aktoren -->
<h1>Mini-Gewächshaus</h1><table id="werte"></table>
<p id="info">Verbindug wird aufgebaut ...</p><h2>Werte einstellen</h2>
<!-- Eingabefelder für Grenzwerte, Passwort und Uhrzeit -->
<form id="form"><label>Bodenfeuchte (%): <input name="boden" type="number" min="10" max="70" step="1" required></label>
<label>Lufttemperatur (°C): <input name="temp" type="number" min="18" max="35" step="1" required></label>
<label>Luftfeuchte (%): <input name="feuchte" type="number" min="60" max="95" step="1" required></label>
<label>Helligkeit (lx): <input name="licht" type="number" min="50" max="20000" step="1" required></label>
<label>Passwort: <input name="pass" type="password" required></label>
<button>Werte übernehmen (bis Neustart)</button><button type="button" id="zeit">Uhrzeit vom Gerät übernehmen</button></form>
<p id="meldung"></p><script>
const form=document.getElementById('form'), werte=document.getElementById('werte');
const info=document.getElementById('info'), meldung=document.getElementById('meldung');
// Messwerte mit Einheit oder Fehlermeldung anzeigen
const anzeigen=(v,e)=>v===null?'Kein Messwert':v+' '+e;
// Aktuelle Sensorwerte von ESP32 holen und anzeigen
async function aktualisieren(){try{
 const d=await (await fetch('/data')).json();
 const zeilen=[['Lufttemperatur',anzeigen(d.t,'°C')],['Luftfeuchte',anzeigen(d.rf,'%')],
 ['Bodentemperatur',anzeigen(d.erde,'°C')],['Bodenfeuchte',d.kalibriert?anzeigen(d.boden,'%'):'Sensor noch nicht kalibriert'],
 ['Giesomat Frequenz',anzeigen(d.hz,'Hz')],['Helligkeit',anzeigen(d.lux,'lx')],
 ['Pumpe',d.pumpe],['Lüfter',d.luefter?'AN':'AUS'],['Lampe',d.lampe?'AN':'AUS'],['Bewässerungen pro 24 h Betriebszeit',d.anzahl]];
 werte.innerHTML=zeilen.map(z=>'<tr><td>'+z[0]+'</td><td>'+z[1]+'</td></tr>').join('');
 info.textContent=d.stunde<0?'Keine Uhrzeit eingestellt - Lampe aus':'Uhrzeit: '+d.stunde+' Uhr';
}catch(e){info.textContent='Keine Verbindung zum ESP32';}}
// Aktuelle Grenzwerte in die Eingabefelder übernehmen
fetch('/grenzen').then(r=>r.json()).then(d=>Object.keys(d).forEach(k=>form.elements[k].value=d[k]));
// Eingegebene Werte an ESP32 senden (POST)
async function senden(pfad,daten){try{let r=await fetch(pfad,{method:'POST',body:new URLSearchParams(daten)});
 meldung.textContent=await r.text();}catch(e){meldung.textContent='Keine Verbindung zum ESP32';}}
// Grenzwerte übernehmen oder Uhrzeit des Geräts senden
form.onsubmit=e=>{e.preventDefault();senden('/grenzen',new FormData(form));};
document.getElementById('zeit').onclick=()=>senden('/zeit',{pass:form.elements.pass.value,epoch:Math.floor(Date.now()/1000)});
// Anzeige alle 2 s erneuern
aktualisieren();setInterval(aktualisieren,2000);
</script></html>)HTML";
// Messwerte für die Webseite vorbereiten, null bei ungültigen Werten
String zahl(float v) { return isfinite(v) ? String(v, 1) : String("null"); }
// Messwerte und Zustand der Aktoren als JSON
void datenSenden() {
  if (protokollOK) alteGiessstoesseEntfernen();
  String status = !timerOK || !protokollOK ? "STOERUNG" : !freigabe() ? "KALIBRIERUNG" : pumpeAn ? "AN" : "AUS";
  String json = "{\"t\":" + zahl(temperatur) + ",\"rf\":" + zahl(luftfeuchte) + ",\"erde\":" + zahl(erdtemperatur);
  json += ",\"boden\":" + zahl(boden) + ",\"hz\":" + zahl(hz) + ",\"lux\":" + zahl(lux);
  json += ",\"kalibriert\":" + String(freigabe() ? "true" : "false") + ",\"pumpe\":\"" + status + "\"";
  json += ",\"luefter\":" + String(luefterAn ? "true" : "false") + ",\"lampe\":" + String(lampeAn ? "true" : "false");
  json += ",\"anzahl\":" + String(protokollOK ? protokoll.anzahl : 0) + ",\"stunde\":" + String(stunde()) + "}";
  server.send(200, "application/json", json);
}
// Passwort vor Änderungen prüfen
bool passwortOK() {
  if (server.arg("pass") == WEB_PASS) return true;
  server.send(401, "text/plain; charset=utf-8", "Falsches Passwort"); return false;
}
// Prüfung ob eingegebene Zahl ganzzahlig und im erlaubten Bereich
bool ganzeZahl(const char* name, long min, long max, long &wert) {
  String s = server.arg(name);
  if (!s.length() || s.length() > 10) return false;
  for (unsigned int i = 0; i < s.length(); i++) if (s[i] < '0' || s[i] > '9') return false;
  long long n = strtoll(s.c_str(), nullptr, 10);
  if (n < min || n > max) return false;
  wert = n; return true;
}
// Prüfung von Passwort und Grenzwerten
void grenzenSetzen() {
  if (!passwortOK()) return;
  long b, t, f, l;
  if (!ganzeZahl("boden", 10, 70, b) || !ganzeZahl("temp", 18, 35, t) ||
      !ganzeZahl("feuchte", 60, 95, f) || !ganzeZahl("licht", 50, 20000, l)) {
    server.send(400, "text/plain; charset=utf-8", "Werte außerhalb des erlaubten Bereichs"); return;
  }
  // Neue Grenzwerte übernehmen und Zähler trockener Messungen zurücksetzen
  bodenEin = b; tempEin = t; feuchteEin = f; lichtEin = l; trockenMessungen = 0; giessZyklus = false;
  server.send(200, "text/plain; charset=utf-8", "Werte bis zum Neustart übernommen");
}
// Übertragene Uhrzeit prüfen und übernehmen
void uhrSetzen() {
  if (!passwortOK()) return;
  String s = server.arg("epoch");
  bool ok = s.length() == 10;
  for (unsigned int i = 0; i < s.length(); i++) if (s[i] < '0' || s[i] > '9') ok = false;
  int64_t n = ok ? strtoll(s.c_str(), nullptr, 10) : 0;
  if (n < 1704067200LL || n >= 4102444800LL) { server.send(400, "text/plain", "Uhrzeit ungültig"); return; }
  zeitBasis = n; zeitSeit = esp_timer_get_time();
  server.send(200, "text/plain; charset=utf-8", "Uhrzeit eingestellt");
}

// 10 - Start und wiederholter Ablauf
void setup() {
  // Relais beim Start aus, Pins als Ausgänge
  for (int pin : {PUMPE, LUEFTER, LAMPE}) {
    relais(pin, false);
    pinMode(pin, OUTPUT);
    relais(pin, false);
  }
  // Start der Schnittstelle, DHT22 und DS18B20
  Serial.begin(115200);
  dht.begin();
  ds18b20.begin();
  // Bodentemperatur messen ohne das restliche Programm anzuhalten
  ds18b20.setWaitForConversion(false);
  ds18b20.requestTemperatures();
  // Verbindung zum Lichtsensor starten und Giesomat-Zähler einrichten
  Wire.begin(SDA_PIN, SCL_PIN);
  bhOK = bh1750.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, 0x23, &Wire);
  giesomatStarten();
  // Eigener Timer zum Ausschalten der Pumpe
  esp_timer_create_args_t timer = {}; timer.callback = pumpenTimerEnde; timer.name = "pumpe";
  timerOK = esp_timer_create(&timer, &pumpenTimer) == ESP_OK && pumpenTimer != nullptr;
  // Gespeicherte Bewässerungen laden und Wartezeit nach Neustart
  protokollOK = protokollLaden(); warteSeit = millis();
  if (protokollOK && protokoll.anzahl > 0) warteDauer = PAUSE_MS + GIESS_MS + 2000;
  // Mitteleuropäische Zeitzone mit Sommerzeit
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1); tzset();
  // Wokwi-Test-WLAN oder eigenes WLAN
  if (TESTFUNKTIONEN == 1) {
    WiFi.mode(WIFI_STA);
    WiFi.begin("Wokwi-GUEST", "");
  } else {
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(WLAN_NAME, WLAN_PASS)) { WiFi.mode(WIFI_OFF); Serial.println("AP-Fehler"); }
    else Serial.println(WiFi.softAPIP());
  }
  // Adressen für Webseite, Messwerte, Grenzwerte und Uhrzeit
  server.on("/", [](){ server.send_P(200, "text/html; charset=utf-8", SEITE); });
  server.on("/data", datenSenden);
  server.on("/grenzen", HTTP_GET, [](){
    String json = "{\"boden\":" + zahl(bodenEin) + ",\"temp\":" + zahl(tempEin);
    json += ",\"feuchte\":" + zahl(feuchteEin) + ",\"licht\":" + zahl(lichtEin) + "}";
    server.send(200, "application/json", json);
  });
  server.on("/grenzen", HTTP_POST, grenzenSetzen); server.on("/zeit", HTTP_POST, uhrSetzen);
  // Start des Webserver und Anzeige möglicher Fehler der Bewässerung
  server.begin();
  if (!freigabe()) Serial.println("Giesomat unkalibriert – Pumpe gesperrt.");
  if (!protokollOK || !timerOK) Serial.println("Pumpensperre: Protokoll- oder Timerfehler");
}
// Hauptschleife für Kontrolle, Webseite und Steuerung
void loop() {
  pumpeUeberwachen();
  if (!pumpeAn) server.handleClient(); // Anfragen an Webseite nur wenn Pumpe aus
  // Messwerte erfassen und Aktoren alle 2 s steuern
  if (millis() - letzteMessung >= MESS_MS) {
    letzteMessung = millis();
    messen();
    bewaessern();
    belueften();
    beleuchten();
  }
  // Kurze Pause in der Hauptschleife
  delay(5);
}