#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// ================= A PERSONNALISER =================
const char* WIFI_SSID = "Wokwi-GUEST";   // Wi-Fi virtuel de Wokwi
const char* WIFI_PASS = "";
const char* MQTT_HOST = "broker.hivemq.com";
const int   MQTT_PORT = 1883;
const char* PREFIX    = "andon_mvp_x7k2";  // GARDE TON PREFIX ACTUEL
const char* POSTE     = "poste1";
// ===================================================

// Broches
const int PIN_BTN   = 18;  // bouton d'appel
const int PIN_LED_R = 4;   // rouge = appel envoye
const int PIN_LED_Y = 5;   // jaune = pris en charge
const int PIN_LED_G = 19;  // vert  = cloture

WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

String topicAppel;
String topicStatut;

String idCourant = "";        // identifiant unique de l'appel en cours
bool appelEnCours = false;
unsigned long dernierAppui = 0;
unsigned long debutVert = 0;

void setLeds(bool r, bool y, bool g) {
  digitalWrite(PIN_LED_R, r);
  digitalWrite(PIN_LED_Y, y);
  digitalWrite(PIN_LED_G, g);
}

// Message attendu sur .../statut :
// {"id_appel":"poste1-1a2b3c4d","statut":"pris_en_charge"}
void onMessage(char* topic, byte* payload, unsigned int len) {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, len);
  if (err) {
    Serial.println("Statut ignore : JSON invalide");
    return;
  }

  String id     = doc["id_appel"] | "";
  String statut = doc["statut"]   | "";
  Serial.println("Statut recu : " + statut + " (appel " + id + ")");

  // On ignore les messages qui ne concernent pas notre appel
  if (id != idCourant) {
    Serial.println("Message ignore : autre appel");
    return;
  }

  if (statut == "pris_en_charge") {
    setLeds(false, true, false);
  } else if (statut == "cloture") {
    setLeds(false, false, true);
    debutVert = millis();
    appelEnCours = false;
  }
}

void connecterWifi() {
  Serial.print("Connexion Wi-Fi");
  WiFi.begin(WIFI_SSID, WIFI_PASS, 6);  // canal 6 = plus rapide dans Wokwi
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.println(" OK");
}

void connecterMqtt() {
  while (!mqtt.connected()) {
    Serial.print("Connexion MQTT...");
    String clientId = String(PREFIX) + "-" + POSTE;  // identifiant fixe
    if (mqtt.connect(clientId.c_str())) {
      Serial.println(" OK");
      mqtt.subscribe(topicStatut.c_str());
    } else {
      Serial.print(" echec, code=");
      Serial.println(mqtt.state());
      delay(2000);
    }
  }
}

void envoyerAppel() {
  // Identifiant unique : poste + nombre aleatoire (ex: poste1-3fa9c2d1)
  String nouvelId = String(POSTE) + "-" + String(esp_random(), HEX);

  JsonDocument doc;
  doc["id_appel"] = nouvelId;
  doc["poste"]    = POSTE;
  doc["type"]     = "panne";

  char buffer[160];
  serializeJson(doc, buffer);

  if (mqtt.publish(topicAppel.c_str(), buffer)) {
    idCourant = nouvelId;
    appelEnCours = true;
    setLeds(true, false, false);
    Serial.print("Appel envoye : ");
    Serial.println(buffer);
  } else {
    Serial.println("Echec de l'envoi de l'appel");
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN, INPUT_PULLUP);  // bouton relie a GND : appuye = LOW
  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_LED_Y, OUTPUT);
  pinMode(PIN_LED_G, OUTPUT);
  setLeds(false, false, false);

  topicAppel  = String(PREFIX) + "/" + POSTE + "/appel";
  topicStatut = String(PREFIX) + "/" + POSTE + "/statut";

  connecterWifi();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setKeepAlive(60);
  mqtt.setCallback(onMessage);
}

void loop() {
  if (!mqtt.connected()) {
    Serial.print("MQTT perdu, code = ");
    Serial.println(mqtt.state());
    connecterMqtt();
  }
  mqtt.loop();

  // Bouton avec anti-rebond (300 ms) : un seul appel actif a la fois
  if (digitalRead(PIN_BTN) == LOW && millis() - dernierAppui > 300) {
    dernierAppui = millis();
    if (!appelEnCours) envoyerAppel();
  }

  // Eteindre la LED verte apres 3 secondes
  if (debutVert > 0 && millis() - debutVert > 3000) {
    setLeds(false, false, false);
    debutVert = 0;
  }
}
