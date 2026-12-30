# Bus I2C interne a 100 et 400 kHz, autour et loin des redemarrages de la jauge
# (arduino-steami-lib#839). Lancer : mpremote run essai_i2c_vitesses.py   (environ 15 min)
# N'ecrit dans aucune puce, sauf la remise a zero de l'expandeur par sa broche.
# Chaque valeur lue est verifiee : avec SDA a 0, l'I2C logiciel croit que tout repond et rend
# des zeros sans erreur ("FAUX" ci-dessous).
import gc
from machine import I2C, Pin, mem32
from time import sleep_ms, sleep_us, ticks_diff, ticks_ms, ticks_us

IDR = 0x48000410  # GPIOB : SCL = PB8, SDA = PB9
DISTANCE, EXPANDEUR, JAUGE = 0x29, 0x20, 0x55
PUCES = (0x1E, 0x20, 0x29, 0x3B, 0x55, 0x6B, 0x76)
SERIES = 6
SERIE_MS = 5000
BLOQUE_MS = 1000  # la jauge tient le bus environ 0,2 s : plus court n'est pas un blocage
MARGE_US = 50000

rst = Pin("RST_EXPANDER", Pin.OUT, value=1)
i2c = None
total = {}


def ouvrir(freq):
    global i2c
    # Le delai de Steami.i2c().
    i2c = I2C("I2CINT", freq=freq, timeout=600_000)


def lignes():
    v = mem32[IDR]
    return (v >> 9) & 1, (v >> 8) & 1


def montrer(quoi):
    d = c = 0
    for _ in range(300):
        sda, scl = lignes()
        d += sda
        c += scl
    print("  %-32s SDA %d/300 SCL %d/300" % (quoi, d, c))


def present(adresse):
    try:
        i2c.writeto(adresse, b"")
        return True
    except OSError:
        return False


def lire(q):
    # None : bonne lecture. Sinon, ce qui ne va pas.
    try:
        if q:
            v = i2c.readfrom_mem(EXPANDEUR, 0x00, 1)  # IODIR, 0xFF apres remise a zero
            return None if v[0] == 0xFF else "FAUX %02x" % v[0]
        v = i2c.readfrom_mem(DISTANCE, 0x010F, 17, addrsize=16)  # commence par l'identite
        return None if v[0] == 0xEA and v[1] == 0xCC else "FAUX %02x%02x" % (v[0], v[1])
    except OSError as e:
        return "ERREUR %d" % e.errno


def calibrer():
    # (dernier allumage, periode, duree allumee) en us, ou None.
    on, off = [], []
    avant = present(JAUGE)
    debut = ticks_ms()
    while ticks_diff(ticks_ms(), debut) < 4000:
        sleep_ms(3)
        t = ticks_us()
        r = present(JAUGE)
        if r and not avant:
            on.append(t)
        elif avant and not r and on:
            off.append(t)
        avant = r
    if len(on) < 4 or len(off) < len(on) - 1:
        print("  calibrage impossible : %d allumages, %d extinctions" % (len(on), len(off)))
        return None
    n = len(on) - 1
    periode = ticks_diff(on[n], on[0]) // n
    duree = sum(ticks_diff(off[i], on[i]) for i in range(n)) // n
    print("  jauge : periode %d us, allumee %d us" % (periode, duree))
    return on[n], periode, duree


def autopsie():
    print("AUTOPSIE")
    montrer("tel quel")
    sleep_ms(3000)
    montrer("3 s plus tard")
    scl = Pin("I2C_INT_SCL", Pin.IN)
    Pin("I2C_INT_SDA", Pin.IN)
    montrer("WB55 relache")
    rst(0)
    sleep_ms(5)
    montrer("expandeur maintenu en reset")
    rst(1)
    sleep_ms(5)
    montrer("expandeur relance")
    scl = Pin("I2C_INT_SCL", Pin.OPEN_DRAIN, value=1)
    vues = []
    for _ in range(18):
        scl(0)
        sleep_us(10)
        scl(1)
        sleep_us(10)
        vues.append(lignes()[0])
    print("  impulsions SCL, SDA apres chacune :", vues)


def bloc(freq, mode):
    # mode : "tout", "loin" ou "autour" des redemarrages de la jauge.
    ouvrir(freq)
    nom = "%d kHz %s" % (freq // 1000, mode)
    print("BLOC %s, t=%d ms" % (nom, ticks_ms()))
    n = ko = faux = lents = blocages = episodes = 0
    pire = 0
    for _ in range(SERIES):
        gc.collect()
        phase = 0
        if mode != "tout":
            cal = calibrer()
            if cal is None:
                if lignes() != (1, 1):
                    blocages += 1
                    autopsie()
                    ouvrir(freq)
                break
            t0, periode, duree = cal
        panne = None  # debut de l'episode d'echecs en cours
        bloque = False
        debut = ticks_ms()
        # Un episode commence en fin de serie se suit jusqu'au bout.
        while not bloque and (panne is not None or ticks_diff(ticks_ms(), debut) < SERIE_MS):
            if mode != "tout" and panne is None:
                phase = ticks_diff(ticks_us(), t0) % periode
                d = min(phase, periode - phase, abs(phase - duree))
                if (d < MARGE_US) == (mode == "loin"):
                    continue
            for q in (0, 1):
                t = ticks_us()
                r = lire(q)
                dt = ticks_diff(ticks_us(), t)
                n += 1
                if mode != "tout":
                    phase = ticks_diff(t, t0) % periode
                if dt > 10000:
                    lents += 1
                    print("  t=%d ms %s lent %d us phase %d ms" % (
                        ticks_ms(), "expandeur" if q else "distance", dt, phase // 1000))
                if r is None:
                    if panne is not None:
                        duree_ms = ticks_diff(ticks_ms(), panne)
                        pire = max(pire, duree_ms)
                        print("    repart seul apres %d ms, phase %d ms" % (
                            duree_ms, phase // 1000))
                        panne = None
                    continue
                ko += 1
                faux += r.startswith("FAUX")
                if panne is None:
                    panne = ticks_ms()
                    episodes += 1
                    print("  t=%d ms %s %s %d us SDA,SCL=%s phase %d ms" % (
                        panne, "expandeur" if q else "distance", r, dt, lignes(), phase // 1000))
                elif ticks_diff(ticks_ms(), panne) > BLOQUE_MS:
                    bloque = True
                    break
            sleep_ms(2)
        if bloque:
            blocages += 1
            print("SERIE BLOQUEE apres %d lectures, dernier echec %s" % (n, r))
            autopsie()
            ouvrir(freq)
            break
    print("FIN BLOC %s : lectures %d echecs %d dont faux %d, lents %d, episodes %d, "
          "plus long %d ms, blocages %d" % (nom, n, ko, faux, lents, episodes, pire, blocages))
    a = total.setdefault(nom, [0, 0, 0, 0, 0, 0])
    for i, v in enumerate((n, ko, faux, lents, episodes, blocages)):
        a[i] += v


def vitesse_reelle(freq):
    ouvrir(freq)
    t = ticks_us()
    for _ in range(50):
        i2c.readfrom_mem(DISTANCE, 0x010F, 17, addrsize=16)
    dt = ticks_diff(ticks_us(), t)
    # 21 octets de 9 bits par lecture : adresse, registre (2), adresse, 17 donnees
    print("  %d kHz demandes : lecture de 17 octets en %d us, environ %d kHz" % (
        freq // 1000, dt // 50, 50 * 21 * 9 * 1000 // dt))


def main():
    print("ESSAI I2C MICROPYTHON 839")
    ouvrir(100000)
    rst(0)
    sleep_ms(5)
    rst(1)
    sleep_ms(5)
    montrer("au demarrage")
    print("  repondent :", [hex(a) for a in PUCES if present(a)])
    for f in (100000, 400000):
        try:
            vitesse_reelle(f)
        except OSError as e:
            print("  vitesse", f, "non mesuree, erreur", e.errno)
    for _ in range(5):
        bloc(100000, "autour")
        bloc(400000, "autour")
    for mode in ("loin", "tout"):
        bloc(100000, mode)
        bloc(400000, mode)
    print("BILAN (lectures, echecs, dont faux, lents, episodes, blocages)")
    for nom in sorted(total):
        print("  %-18s" % nom, total[nom])
    montrer("a la fin")
    print("FIN ESSAI")


main()
