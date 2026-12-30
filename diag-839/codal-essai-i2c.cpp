// Essai (arduino-steami-lib#839) : bus interne pendant que la jauge redemarre. Demarre seul.
#include "samples.h"

#include <cstdio>

#ifndef ESSAI_NOM
#define ESSAI_NOM "?"
#endif

static bool sda() { return (GPIOB->IDR >> 9) & 1; }
static bool scl() { return (GPIOB->IDR >> 8) & 1; }

// Adresses sur 8 bits : distance, expandeur, jauge.
static bool lire(codal::STM32I2C& i2c, int q)
{
    static uint8_t distance[2] = {0x00, 0x89}, gpio[1] = {0x09}, tension[1] = {0x04};
    uint8_t t[17];
    const uint16_t adresse[3] = {0x52, 0x40, 0xAA};
    uint8_t* reg[3]           = {distance, gpio, tension};
    const int nreg[3] = {2, 1, 1}, taille[3] = {17, 1, 2};
    return i2c.write(adresse[q], reg[q], nreg[q], true) == DEVICE_OK &&
           i2c.read(adresse[q], t, taille[q]) == DEVICE_OK;
}

static void serie(codal::STeaMi& steami, uint32_t vitesse, uint32_t duree)
{
    codal::STM32I2C& i2c = steami.i2cInt;
    i2c.setFrequency(vitesse);
    printf("\r\nSERIE %s %lu Hz, %lu s\r\n", ESSAI_NOM, (unsigned long)vitesse, (unsigned long)duree / 1000);
    unsigned long n = 0, ko = 0, nj = 0, koj = 0, suite = 0, pire = 0, pireMs = 0, blocages = 0, vus = 0;
    unsigned long debutSuite = 0;
    bool signale = false;
    const unsigned long debut = codal::system_timer_current_time();
    while (codal::system_timer_current_time() - debut < duree) {
        for (int q = 0; q < 3; q++) {
            const unsigned long t0 = codal::system_timer_current_time();
            const bool ok          = lire(i2c, q);
            const unsigned long t1 = codal::system_timer_current_time();
            if (q == 2) {  // la jauge eteinte ne repond pas : comptee a part
                nj++;
                koj += !ok;
                continue;
            }
            n++;
            if (ok) {
                if (suite && t1 - debutSuite > pireMs) pireMs = t1 - debutSuite;
                if (signale) printf("  REPARTI a t=%lu ms, apres %lu ms\r\n", t1 - debut, t1 - debutSuite);
                suite   = 0;
                signale = false;
                continue;
            }
            ko++;
            if (!suite) debutSuite = t0;
            if (++suite > pire) pire = suite;
            if (vus++ < 20)
                printf("  t=%lu ms ECHEC puce %d %lu ms SDA=%d SCL=%d\r\n", t1 - debut, q, t1 - t0, sda(), scl());
            // Plus d'une seconde : plus long que le hoquet de 0,2 s de la jauge.
            if (!signale && t1 - debutSuite > 1000) {
                signale = true;
                blocages++;
                printf("  BLOQUE a t=%lu ms, SDA=%d SCL=%d\r\n", t1 - debut, sda(), scl());
            }
        }
        steami.sleep(2);
    }
    printf("BILAN %s %lu Hz lectures %lu echecs %lu jauge %lu/%lu plus longue suite %lu (%lu ms) blocages %lu%s\r\n",
           ESSAI_NOM, (unsigned long)vitesse, n, ko, koj, nj, pire, pireMs, blocages,
           suite ? " ; ENCORE EN ECHEC A LA FIN" : "");
}

void i2cInterne(codal::STeaMi& steami)
{
    steami.serial.init(115'200);
    steami.sleep(2'000);
    // CODAL laisse l'expandeur en reset : il ne repondrait pas, et ne pourrait pas tenir SDA.
    steami.io.resetExpander.setDigitalValue(0);
    steami.sleep(5);
    steami.io.resetExpander.setDigitalValue(1);
    steami.sleep(5);
    printf("\r\nESSAI CODAL (v3) %s\r\n", ESSAI_NOM);
    static const char* noms[3] = {"distance", "expandeur", "jauge"};
    for (int q = 0; q < 3; q++) printf("  %s : %s\r\n", noms[q], lire(steami.i2cInt, q) ? "repond" : "MUET");
    // Cout d'un echec : une adresse sans puce (0x50 sur 7 bits), mille fois.
    for (uint32_t v : {100'000u, 400'000u}) {
        steami.i2cInt.setFrequency(v);
        uint8_t rien[1] = {0};
        int refus       = 0;
        const unsigned long t0 = codal::system_timer_current_time();
        for (int i = 0; i < 1000; i++) refus += steami.i2cInt.write(0xA0, rien, 1, true) != DEVICE_OK;
        printf("PUCE ABSENTE %lu Hz : %d refus en %lu ms\r\n", (unsigned long)v, refus,
               (unsigned long)codal::system_timer_current_time() - t0);
    }
    serie(steami, 400'000, 60'000);
    serie(steami, 100'000, 60'000);
    printf("FIN ESSAI CODAL %s\r\n", ESSAI_NOM);
    while (true) steami.sleep(1'000);
}
