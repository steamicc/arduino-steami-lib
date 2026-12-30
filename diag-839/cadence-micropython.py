# Cadence de set_fast() selon la vitesse du bus interne. mpremote run cadence.py, environ 75 s.
import gc
from machine import I2C
from time import ticks_diff, ticks_ms, ticks_us
from steami import Accelerometer, Buttons, Distance, Screen

ecran, boutons, distance, accelerometre = Screen(), Buttons(), Distance(), Accelerometer()


def serie(vitesse, quoi):
    distance.begin()
    I2C("I2CINT", freq=vitesse, timeout=600_000)  # regle le bus, partage par tous les objets
    regle = distance.set_fast()
    distance.read()
    distance.read()
    gc.collect()
    ecarts = []
    vues = tard = autres = 0
    debut = ticks_ms()
    avant = ticks_us()
    while ticks_diff(ticks_ms(), debut) < 8000 and len(ecarts) < 400:
        mm = distance.read()
        t = ticks_us()
        d = ticks_diff(t, avant)
        avant = t
        ecarts.append(d)
        vues += mm > 0
        tard += d > 57000
        boutons.was_pressed("A")
        if quoi:
            accelerometre.y()
            if len(ecarts) % 10 == 0:
                ecran.clear()
                ecran.title("Cadence")
                ecran.show()
        autres += ticks_diff(ticks_us(), t)
    n = len(ecarts)
    m = sum(ecarts) / n / 1000
    ecarts.sort()
    print("CADENCE %d Hz %s regle %s : %d mesures, moyenne %.2f ms, mediane %.1f, min %.1f, max %.1f, manquees %d, "
          "avec distance %d, reste du tour %d us" % (
              vitesse, "ecran+accelero" if quoi else "boutons", regle, n, m, ecarts[n // 2] / 1000,
              ecarts[0] / 1000, ecarts[-1] / 1000, tard, vues, autres // n))


print("ESSAI CADENCE MICROPYTHON", I2C("I2CINT"))
for tour in range(2):
    for vitesse in (100000, 400000):
        for quoi in (0, 1):
            serie(vitesse, quoi)
print("FIN ESSAI CADENCE")
