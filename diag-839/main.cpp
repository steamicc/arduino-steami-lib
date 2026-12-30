// Diagnostic du bus I2C interne (arduino-steami-lib#839). Rien n'est ecrit dans la jauge,
// la zone de configuration ni le DAPLink. Commandes serie (115200) :
//   s : bus au repos, WB55 muet, 10 s : date chaque front vu sur SDA/SCL
//   g : presence de la jauge (0x55) toutes les 20 ms pendant 10 s
//   m : une serie de 5 s de lectures VL53L1X + expandeur
//   b : series jusqu'au blocage (4 min au plus), puis autopsie sans redemarrage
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

// Vrai si le bus est bloque (dix echecs de suite et SDA ou SCL basse).
static bool serie() {
    const uint8_t mesure[2] = {0x00, 0x89}, gpio[1] = {0x09};
    uint32_t n = 0, ko = 0, suite = 0;
    const uint32_t debut = millis();
    while (millis() - debut < 5000) {
        for (int q = 0; q < 2; q++) {
            const uint32_t t0 = micros();
            const bool ok = q ? lire(0x20, gpio, 1, 1) : lire(0x29, mesure, 2, 17);
            const uint32_t dt = micros() - t0;
            n++;
            suite = ok ? 0 : suite + 1;
            if (!ok) ko++;
            if ((!ok || dt > 5000) && ko < 40)
                Serial.printf("  t=%8lu ms %s %s %lu us SDA=%d SCL=%d ISR=%08lx\r\n",
                              (unsigned long)millis(), q ? "expandeur" : "distance",
                              ok ? "lent" : "ECHEC", (unsigned long)dt, sda(), scl(),
                              (unsigned long)I2C1->ISR);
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
    Serial.println("PRET : s g m b v");
}

void loop() {
    if (!Serial.available()) return;
    switch (Serial.read()) {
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
        case 'v':
            vitesse = vitesse == 400000 ? 100000 : 400000;
            Steami.wire().setClock(vitesse);
            Serial.printf("vitesse %lu\r\n", (unsigned long)vitesse);
            break;
    }
}
