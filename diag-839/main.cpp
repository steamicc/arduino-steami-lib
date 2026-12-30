// Diagnostic du bus I2C interne (arduino-steami-lib#839). Rien n'est ecrit dans la jauge,
// la zone de configuration ni le DAPLink. Commandes serie (115200) :
//   s : bus au repos, WB55 muet, 10 s : date chaque front vu sur SDA/SCL
//   g : presence de la jauge (0x55) toutes les 20 ms pendant 10 s
//   m : une serie de 5 s de lectures VL53L1X + expandeur
//   b : series jusqu'au blocage (4 min au plus), puis autopsie sans redemarrage
//   e : 10 series, lectures seulement LOIN des bascules de la jauge (plus de 50 ms)
//   d : 10 series, lectures seulement AUTOUR des bascules de la jauge (moins de 50 ms)
//   f : 4 min de lectures par la bibliotheque (SteamiI2cDevice), avec la correction ; aucune autopsie
//   h : 4 min comme f, en lisant aussi la tension de la jauge (0x55), avec la correction
//   k : comme h mais par Wire, sans la correction ; s'arrete au blocage, puis autopsie
//   v : change la vitesse 400 kHz <-> 100 kHz
#include <STeaMi.h>

static const uint32_t SCL_BIT = 1u << 8, SDA_BIT = 1u << 9;  // PB8, PB9
static uint32_t vitesse = 400000;
static SteamiVL53L1X* tof = nullptr;

static bool sda() { return GPIOB->IDR & SDA_BIT; }
static bool scl() { return GPIOB->IDR & SCL_BIT; }

static void lignes(const char* quoi) {
    int d = 0, c = 0;
    for (int i = 0; i < 300; i++) { d += sda(); c += scl(); delayMicroseconds(10); }
    Serial.printf("  %-34s SDA %d/300  SCL %d/300  ISR=%08lx\r\n", quoi, d, c,
                  (unsigned long)I2C1->ISR);
}

static void relacher() {  // broches en entree, sans tirage : le WB55 ne tient plus rien
    Steami.wire().end();
    pinMode(I2C_INT_SCL, INPUT);
    pinMode(I2C_INT_SDA, INPUT);
}

static void reprendre() {
    Steami.wire().begin();
    Steami.wire().setClock(vitesse);
}

static bool present(uint8_t a) {
    Steami.wire().beginTransmission(a);
    return Steami.wire().endTransmission() == 0;
}

static void presents() {
    const uint8_t puces[] = {0x1E, 0x20, 0x29, 0x3B, 0x55, 0x6B, 0x76};
    Serial.print("  repondent :");
    for (uint8_t a : puces) if (present(a)) Serial.printf(" 0x%02X", a);
    Serial.println();
}

static void silence() {
    Serial.println("SILENCE 10 s");
    Serial.flush();
    relacher();
    delay(5);
    // EXTI 8 et 9 en simple verrou (aucune interruption) : retient aussi les impulsions
    // plus courtes que la boucle.
    const uint32_t cr = SYSCFG->EXTICR[2];
    SYSCFG->EXTICR[2] = (cr & ~0xFFu) | 0x11u;  // port B
    EXTI->FTSR1 |= SCL_BIT | SDA_BIT;
    EXTI->PR1 = SCL_BIT | SDA_BIT;
    struct Front { uint32_t t; uint8_t etat, courts; };
    static Front f[400];
    size_t n = 0;
    uint32_t total = 0, basSda = 0, basScl = 0, tours = 0;
    uint32_t avant = GPIOB->IDR & (SCL_BIT | SDA_BIT);
    const uint32_t debut = micros();
    while (micros() - debut < 10000000u) {
        const uint32_t v = GPIOB->IDR & (SCL_BIT | SDA_BIT);
        const uint32_t p = EXTI->PR1 & (SCL_BIT | SDA_BIT);
        if (p) EXTI->PR1 = p;
        tours++;
        if (!(v & SDA_BIT)) basSda++;
        if (!(v & SCL_BIT)) basScl++;
        if (v != avant || p) {
            total++;
            if (n < 400) f[n++] = {micros() - debut, (uint8_t)(v >> 8), (uint8_t)(p >> 8)};
            avant = v;
        }
    }
    EXTI->FTSR1 &= ~(SCL_BIT | SDA_BIT);
    SYSCFG->EXTICR[2] = cr;
    Serial.printf("  tours %lu, evenements %lu, SDA basse %lu, SCL basse %lu\r\n",
                  (unsigned long)tours, (unsigned long)total, (unsigned long)basSda,
                  (unsigned long)basScl);
    for (size_t i = 0; i < n; i++)
        Serial.printf("  t=%8lu us SCL=%d SDA=%d descentes%s%s\r\n", (unsigned long)f[i].t,
                      f[i].etat & 1, (f[i].etat >> 1) & 1, (f[i].courts & 1) ? " SCL" : "",
                      (f[i].courts & 2) ? " SDA" : "");
    reprendre();
    Serial.println("FIN SILENCE");
}

static void jauge() {
    Serial.println("JAUGE 10 s (changements seulement)");
    int avant = -1;
    uint32_t oui = 0, non = 0;
    const uint32_t debut = millis();
    while (millis() - debut < 10000) {
        const uint32_t t0 = micros();
        const int r = present(0x55);
        const uint32_t dt = micros() - t0;
        r ? oui++ : non++;
        if (r != avant || dt > 5000)
            Serial.printf("  t=%5lu ms jauge %s (%lu us)\r\n", (unsigned long)(millis() - debut),
                          r ? "repond" : "muette", (unsigned long)dt);
        avant = r;
        delay(20);
    }
    Serial.printf("FIN JAUGE repond %lu, muette %lu\r\n", (unsigned long)oui, (unsigned long)non);
}

static bool lire(uint8_t a, const uint8_t* reg, size_t nr, size_t n) {
    TwoWire& w = Steami.wire();
    w.beginTransmission(a);
    w.write(reg, nr);
    if (w.endTransmission(false) != 0) return false;
    const bool ok = w.requestFrom(a, n) == n;
    while (w.available()) w.read();
    return ok;
}

// Cycle de la jauge, releve par calibrer() : allumages a gAllume + k * gPeriode, extinctions
// gDuree plus tard. En microsecondes.
static uint32_t gAllume = 0;
static float gPeriode = 0, gDuree = 0;

static bool calibrer() {
    uint32_t on[24], off[24];
    int nOn = 0, nOff = 0, ko = 0;
    bool avant = present(0x55);
    const uint32_t debut = millis();
    while (millis() - debut < 6000) {
        delay(3);
        const uint32_t t0 = micros();
        const bool r = present(0x55);
        if (micros() - t0 > 5000) ko++;
        if (r && !avant && nOn < 24) on[nOn++] = t0;
        if (!r && avant && nOn > 0 && nOff < 24) off[nOff++] = t0;
        avant = r;
    }
    if (nOn < 4 || nOff < nOn - 1) {
        Serial.printf("  calibrage impossible : %d allumages, %d extinctions, %d lents\r\n", nOn, nOff,
                      ko);
        return false;
    }
    gPeriode = (on[nOn - 1] - on[0]) / (float)(nOn - 1);
    float somme = 0;
    for (int i = 0; i < nOn - 1; i++) somme += off[i] - on[i];
    gDuree = somme / (nOn - 1);
    gAllume = on[nOn - 1];
    Serial.printf("  jauge : periode %lu us, allumee %lu us, lents %d\r\n", (unsigned long)gPeriode,
                  (unsigned long)gDuree, ko);
    return true;
}

// Distance a la bascule prevue la plus proche, en ms, et phase dans le cycle.
static float distanceBascule(float* phaseMs = nullptr) {
    const float ph = fmodf((float)(micros() - gAllume), gPeriode);
    if (phaseMs) *phaseMs = ph / 1000;
    const float a = min(ph, gPeriode - ph), b = fabsf(ph - gDuree);
    return min(a, b) / 1000;
}

// Vrai si le bus est bloque (dix echecs de suite et SDA ou SCL basse).
// mode 0 : tout le temps ; 1 : loin des bascules ; 2 : autour des bascules.
static bool serie(int mode = 0) {
    const uint8_t mesure[2] = {0x00, 0x89}, gpio[1] = {0x09};
    uint32_t n = 0, ko = 0, suite = 0;
    const uint32_t debut = millis();
    while (millis() - debut < 5000) {
        if (mode) {
            const float d = distanceBascule();
            if (mode == 1 ? d < 50 : d > 50) continue;
        }
        for (int q = 0; q < 2; q++) {
            float phase = 0;
            if (mode) distanceBascule(&phase);
            const uint32_t t0 = micros();
            const bool ok = q ? lire(0x20, gpio, 1, 1) : lire(0x29, mesure, 2, 17);
            const uint32_t dt = micros() - t0;
            n++;
            suite = ok ? 0 : suite + 1;
            if (!ok) ko++;
            if ((!ok || dt > 5000) && ko < 40)
                Serial.printf("  t=%8lu ms %s %s %lu us SDA=%d SCL=%d ISR=%08lx phase %d ms\r\n",
                              (unsigned long)millis(), q ? "expandeur" : "distance",
                              ok ? "lent" : "ECHEC", (unsigned long)dt, sda(), scl(),
                              (unsigned long)I2C1->ISR, (int)phase);
            if (suite >= 10 && (!sda() || !scl())) {
                Serial.printf("SERIE BLOQUEE apres %lu lectures\r\n", (unsigned long)n);
                return true;
            }
        }
        delay(2);
    }
    Serial.printf("SERIE lectures %lu echecs %lu\r\n", (unsigned long)n, (unsigned long)ko);
    return false;
}

// Avec la correction : un echec peut arriver, mais la lecture suivante doit repartir.
static void corrigee() {
    Serial.println("CORRECTION 4 min");
    SteamiI2cDevice distance(Steami.wire(), 0x29), expandeur(Steami.wire(), 0x20);
    const uint8_t mesure[2] = {0x00, 0x89};
    uint32_t n = 0, ko = 0, suite = 0, pire = 0, recup = 0, affiches = 0;
    const uint32_t debut = millis();
    while (millis() - debut < 240000) {
        for (int q = 0; q < 2; q++) {
            uint8_t t[17];
            const uint32_t t0 = micros();
            const bool ok = q ? expandeur.i2cRead(0x09, t, 1)
                              : distance.i2cSend(mesure, 2, false) && distance.i2cReceive(t, 17) == 17;
            const uint32_t dt = micros() - t0;
            n++;
            if (ok) {
                if (suite) recup++;
                suite = 0;
            } else {
                ko++;
                if (++suite > pire) pire = suite;
            }
            if ((!ok || dt > 5000) && affiches++ < 200)
                Serial.printf("  t=%8lu ms %s %s %lu us SDA=%d SCL=%d\r\n", (unsigned long)millis(),
                              q ? "expandeur" : "distance", ok ? "lent" : "ECHEC",
                              (unsigned long)dt, sda(), scl());
        }
        delay(2);
    }
    Serial.printf("FIN CORRECTION lectures %lu echecs %lu reprises %lu plus longue suite %lu "
                  "TIMINGR=%08lx\r\n", (unsigned long)n, (unsigned long)ko, (unsigned long)recup,
                  (unsigned long)pire, (unsigned long)I2C1->TIMINGR);
}

// Distance, expandeur et jauge. La jauge eteinte ne repond pas : ses echecs sont comptes a
// part et ne comptent jamais comme un blocage. Rend vrai si le bus est bloque (sans correction).
static bool avecJauge(bool corrige) {
    Serial.println(corrige ? "JAUGE + CORRECTION 4 min" : "JAUGE SANS CORRECTION 4 min");
    SteamiI2cDevice puces[3] = {{Steami.wire(), 0x29}, {Steami.wire(), 0x20}, {Steami.wire(), 0x55}};
    const uint8_t adresse[3] = {0x29, 0x20, 0x55}, regs[3][2] = {{0x00, 0x89}, {0x09, 0}, {0x04, 0}};
    const size_t nreg[3] = {2, 1, 1}, taille[3] = {17, 1, 2};
    const char* nom[3] = {"distance", "expandeur", "jauge"};
    uint32_t n[3] = {}, ko[3] = {}, suite = 0, pire = 0, recup = 0, affiches = 0, sclBasse = 0;
    uint32_t debutSuite = 0, pireMs = 0;
    const uint32_t debut = millis();
    while (millis() - debut < 240000) {
        for (int q = 0; q < 3; q++) {
            uint8_t t[17];
            const uint32_t t0 = micros();
            const bool ok = corrige ? puces[q].i2cSend(regs[q], nreg[q], false) &&
                                          puces[q].i2cReceive(t, taille[q]) == taille[q]
                                    : lire(adresse[q], regs[q], nreg[q], taille[q]);
            const uint32_t dt = micros() - t0;
            n[q]++;
            if (!ok) ko[q]++;
            if (!ok && !scl()) sclBasse++;
            if (q < 2) {
                if (ok) {
                    if (suite) {
                        recup++;
                        pireMs = max(pireMs, (uint32_t)(millis() - debutSuite));
                    }
                    suite = 0;
                } else {
                    if (!suite) debutSuite = millis();
                    if (++suite > pire) pire = suite;
                }
            }
            if (((!ok && (q < 2 || dt > 5000)) || dt > 5000) && affiches++ < 200)
                Serial.printf("  t=%8lu ms %s %s %lu us SDA=%d SCL=%d ISR=%08lx\r\n",
                              (unsigned long)millis(), nom[q], ok ? "lent" : "ECHEC",
                              (unsigned long)dt, sda(), scl(), (unsigned long)I2C1->ISR);
            // Bus tenu plus d'une seconde : le hoquet de 0,2 s est ecarte.
            if (!corrige && suite >= 10 && millis() - debutSuite > 1000 && (!sda() || !scl())) {
                Serial.printf("BLOQUE apres %lu ms, SDA=%d SCL=%d\r\n",
                              (unsigned long)(millis() - debut), sda(), scl());
                return true;
            }
        }
        delay(2);
    }
    Serial.printf("FIN %s distance %lu/%lu expandeur %lu/%lu jauge %lu/%lu (echecs/lectures) "
                  "reprises %lu plus longue suite %lu (%lu ms) SCL basse %lu TIMINGR=%08lx\r\n",
                  corrige ? "H" : "K", (unsigned long)ko[0], (unsigned long)n[0],
                  (unsigned long)ko[1], (unsigned long)n[1], (unsigned long)ko[2],
                  (unsigned long)n[2], (unsigned long)recup, (unsigned long)pire,
                  (unsigned long)pireMs, (unsigned long)sclBasse, (unsigned long)I2C1->TIMINGR);
    if (suite) Serial.println("  ATTENTION : la derniere lecture a echoue");
    return false;
}

static void autopsie() {
    Serial.println("AUTOPSIE");
    lignes("tel quel");
    delay(3000);
    lignes("3 s plus tard");
    relacher();
    lignes("WB55 relache");
    delay(3000);
    lignes("relache, 3 s plus tard");
    // L'expandeur remis a zero : si SDA remonte, c'etait lui.
    pinMode(RST_EXPANDER, OUTPUT);
    digitalWrite(RST_EXPANDER, LOW);
    delay(5);
    lignes("expandeur maintenu en reset");
    digitalWrite(RST_EXPANDER, HIGH);
    delay(5);
    lignes("expandeur relance");
    // Impulsions sur SCL, une par une, en drain ouvert.
    digitalWrite(I2C_INT_SCL, HIGH);
    pinMode(I2C_INT_SCL, OUTPUT_OPEN_DRAIN);
    Serial.printf("  impulsions SCL, SDA apres chacune : %d |", sda());
    int liberee = 0;
    for (int i = 1; i <= 18; i++) {
        digitalWrite(I2C_INT_SCL, LOW);
        delayMicroseconds(10);
        digitalWrite(I2C_INT_SCL, HIGH);
        delayMicroseconds(10);
        const bool d = sda();
        Serial.printf(" %d", d);
        if (d && !liberee) liberee = i;
        delay(2);
    }
    Serial.printf("\r\n  premiere montee : impulsion %d\r\n", liberee);
    // START puis STOP
    digitalWrite(I2C_INT_SDA, HIGH);
    pinMode(I2C_INT_SDA, OUTPUT_OPEN_DRAIN);
    digitalWrite(I2C_INT_SDA, LOW);
    delayMicroseconds(10);
    digitalWrite(I2C_INT_SDA, HIGH);
    delayMicroseconds(10);
    lignes("apres impulsions et STOP");
    pinMode(I2C_INT_SCL, INPUT);
    pinMode(I2C_INT_SDA, INPUT);
    reprendre();
    presents();
    Serial.println("FIN AUTOPSIE");
}

void setup() {
    Serial.begin(115200);
    delay(500);
    Steami.wire();
    static SteamiVL53L1X t(Steami.wire());
    tof = &t;
    pinMode(RST_EXPANDER, OUTPUT);
    digitalWrite(RST_EXPANDER, HIGH);
    delay(5);
    Serial.printf("\r\nDIAG I2C 839, vitesse %lu\r\n", (unsigned long)vitesse);
    lignes("au demarrage");
    presents();
    if (tof->begin()) tof->setContinuous();
    Serial.println("PRET (v4) : s g m b e d f h k v");
}

void loop() {
    if (!Serial.available()) return;
    const char c = Serial.read();
    switch (c) {
        case 's': silence(); break;
        case 'g': jauge(); break;
        case 'm': if (serie()) autopsie(); break;
        case 'b': {
            const uint32_t debut = millis();
            bool bloque = false;
            while (!bloque && millis() - debut < 240000) bloque = serie();
            if (bloque) autopsie();
            else Serial.println("PAS DE BLOCAGE en 4 min");
            Serial.println("FIN B");
            break;
        }
        case 'e':
        case 'd': {
            Serial.println(c == 'e' ? "LOIN DES BASCULES" : "AUTOUR DES BASCULES");
            bool bloque = false;
            for (int i = 0; i < 10 && !bloque; i++) {
                if (!calibrer()) {
                    bloque = !sda() || !scl();
                    if (!bloque) break;
                } else {
                    bloque = serie(c == 'e' ? 1 : 2);
                }
            }
            if (bloque) autopsie();
            Serial.println("FIN");
            break;
        }
        case 'f': corrigee(); break;
        case 'h': avecJauge(true); break;
        case 'k':
            if (avecJauge(false)) autopsie();
            Serial.println("FIN K");
            break;
        case 'v':
            vitesse = vitesse == 400000 ? 100000 : 400000;
            Steami.wire().setClock(vitesse);
            Serial.printf("vitesse %lu\r\n", (unsigned long)vitesse);
            break;
    }
}
