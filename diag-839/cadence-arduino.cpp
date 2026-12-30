// Cadence de setFast() selon la vitesse du bus interne (arduino-steami-lib#839). Demarre seul, environ 75 s.
#include <STeaMi.h>
#include <SteamiAccelerometer.h>
#include <SteamiButtons.h>
#include <SteamiDistance.h>
#include <SteamiScreen.h>
#include <algorithm>

SteamiScreen ecran;
SteamiButtons boutons;
SteamiDistance distance;
SteamiAccelerometer accelerometre;
static uint16_t ecarts[400];

// quoi 0 : distance et boutons, comme ressort et position-temps ; 1 : avec l'accelerometre et un
// dessin toutes les 10 mesures, comme instrument-air.
static void serie(uint32_t vitesse, int quoi) {
    Steami.wire().setClock(vitesse);
    const bool regle = distance.setFast();
    distance.read();
    distance.read();
    int n = 0, vues = 0, tard = 0;
    uint32_t somme = 0, autres = 0;
    const uint32_t debut = millis();
    uint32_t avant = micros();
    while (millis() - debut < 8000 && n < 400) {
        const int mm = distance.read();
        const uint32_t t = micros();
        const uint32_t d = t - avant;
        avant = t;
        ecarts[n++] = d / 100;
        somme += d;
        vues += mm > 0;
        tard += d > 57000;  // une mesure et demie : une mesure manquee
        boutons.wasPressed(SteamiButton::A);
        if (quoi) {
            accelerometre.y();
            if (n % 10 == 0) {
                ecran.clear();
                ecran.title("Cadence");
                ecran.show();
            }
        }
        autres += micros() - t;
    }
    std::sort(ecarts, ecarts + n);
    const uint32_t m = somme / n;
    Serial.printf("CADENCE %lu Hz %s regle %d : %d mesures, moyenne %lu.%02lu ms, mediane %u.%u, min %u.%u, max %u.%u, "
                  "manquees %d, avec distance %d, reste du tour %lu us\r\n",
                  (unsigned long)vitesse, quoi ? "ecran+accelero" : "boutons", regle, n,
                  (unsigned long)(m / 1000), (unsigned long)(m % 1000 / 10), ecarts[n / 2] / 10, ecarts[n / 2] % 10,
                  ecarts[0] / 10, ecarts[0] % 10, ecarts[n - 1] / 10, ecarts[n - 1] % 10, tard, vues,
                  (unsigned long)(autres / n));
}

void setup() {
    Serial.begin(115200);
    delay(3000);
    Serial.println("\r\nESSAI CADENCE ARDUINO");
    ecran.clear();
    ecran.show();
    for (int tour = 0; tour < 2; tour++)
        for (uint32_t v : {100000u, 400000u})
            for (int quoi = 0; quoi < 2; quoi++) serie(v, quoi);
    Serial.println("FIN ESSAI CADENCE");
}

void loop() {}
