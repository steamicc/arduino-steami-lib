// SPDX-License-Identifier: GPL-3.0-or-later

#include "SteamiMCP23009ECore.h"

#include <SteamiTime.h>

MCP23009Config::MCP23009Config(uint8_t reg) : _reg(reg) {}

MCP23009Config& MCP23009Config::setSeqop() {
    // Active SEQOP : l'adresse du pointeur ne s'incrémente pas
    _reg |= MCP23009_IOCON_SEQOP;
    return *this;
}

MCP23009Config& MCP23009Config::clearSeqop() {
    // Désactive SEQOP : l'adresse du pointeur s'incrémente
    _reg &= ~MCP23009_IOCON_SEQOP;
    return *this;
}

bool MCP23009Config::hasSeqop() const {
    // Vérifie si SEQOP est activé
    return (_reg & MCP23009_IOCON_SEQOP) != 0;
}

MCP23009Config& MCP23009Config::setOdr() {
    // Active ODR : sortie INT en drain ouvert
    _reg |= MCP23009_IOCON_ODR;
    return *this;
}

MCP23009Config& MCP23009Config::clearOdr() {
    // Désactive ODR : sortie INT en active driver
    _reg &= ~MCP23009_IOCON_ODR;
    return *this;
}

bool MCP23009Config::hasOdr() const {
    // Vérifie si ODR est activé
    return (_reg & MCP23009_IOCON_ODR) != 0;
}

MCP23009Config& MCP23009Config::setIntpol() {
    // Configure la polarité INT à Active-High
    _reg |= MCP23009_IOCON_INTPOL;
    return *this;
}

MCP23009Config& MCP23009Config::clearIntpol() {
    // Configure la polarité INT à Active-Low
    _reg &= ~MCP23009_IOCON_INTPOL;
    return *this;
}

bool MCP23009Config::hasIntpol() const {
    // Vérifie si INTPOL est configuré à Active-High
    return (_reg & MCP23009_IOCON_INTPOL) != 0;
}

MCP23009Config& MCP23009Config::setIntcc() {
    // Active INTCC : lecture de INTCAP efface l'interruption
    _reg |= MCP23009_IOCON_INTCC;
    return *this;
}

MCP23009Config& MCP23009Config::clearIntcc() {
    // Désactive INTCC : lecture de GPIO efface l'interruption
    _reg &= ~MCP23009_IOCON_INTCC;
    return *this;
}

bool MCP23009Config::hasIntcc() const {
    // Vérifie si INTCC est activé
    return (_reg & MCP23009_IOCON_INTCC) != 0;
}

uint8_t MCP23009Config::getRegisterValue() const {
    // Retourne la valeur du registre
    return _reg;
}

bool SteamiMCP23009ECore::beginChip() {
    reset();

    // Probe the I2C bus: an address-only transmission ACK'd by the
    // device means it's present. Returns false otherwise so callers
    // can react to a missing/incorrectly-wired expander.
    return i2cSend(nullptr, 0);
}

uint8_t SteamiMCP23009ECore::setBit(uint8_t reg, uint8_t bit, uint8_t value) {
    if (value == 0) {
        reg &= ~(1 << bit);
    } else {
        reg |= (1 << bit);
    }
    return reg;
}

uint8_t SteamiMCP23009ECore::getBit(uint8_t reg, uint8_t bit) {
    return (reg & (1 << bit)) ? 1 : 0;
}

void SteamiMCP23009ECore::reset() {
    // Effectue un reset hardware du MCP23009E. Le reset désactive les
    // interruptions du composant : les callbacks, celui de watchChanges()
    // compris, doivent être enregistrés à nouveau.
    _enabled = 0;
    _watched = 0;
    steamiPinWrite(_resetPin, false);
    steamiSleepMs(5);
    steamiPinWrite(_resetPin, true);
    steamiSleepMs(5);
}

void SteamiMCP23009ECore::powerOff() {
    // Maintient le composant en reset : ses interruptions sont désactivées,
    // les callbacks doivent être enregistrés à nouveau après powerOn().
    _enabled = 0;
    _watched = 0;
    steamiPinWrite(_resetPin, false);
}

void SteamiMCP23009ECore::powerOn() {
    steamiPinWrite(_resetPin, true);
    steamiSleepMs(10);
}

void SteamiMCP23009ECore::softReset() {
    // Réinitialise le composant avec les valeurs par défaut. Les
    // interruptions sont désactivées : les callbacks doivent être
    // enregistrés à nouveau.
    _enabled = 0;
    _watched = 0;
    writeReg(MCP23009_IODIR, 0xFF);
    writeReg(MCP23009_GPPU, 0x00);
    writeReg(MCP23009_IOCON, 0x00);
    writeReg(MCP23009_GPINTEN, 0x00);
}

bool SteamiMCP23009ECore::setup(uint8_t gpx, uint8_t direction, uint8_t pullup, uint8_t polarity) {
    /*Configure un GPIO

    Args:
    gpx: Numéro de GPIO (0 à 7)
    direction: MCP_DIR_INPUT ou MCP_DIR_OUTPUT
    pullup: MCP_PULLUP ou MCP_NO_PULLUP (défaut: MCP_NO_PULLUP)
    polarity: MCP_POL_SAME ou MCP_POL_INVERTED (défaut: MCP_POL_SAME)*/

    if (gpx > 7) {
        return false;
    }

    // Une lecture en échec donnerait 0 : l'écrire changerait les autres broches.
    uint8_t iodir;
    uint8_t gppu;
    uint8_t ipol;
    if (!readReg(MCP23009_IODIR, iodir) || !readReg(MCP23009_GPPU, gppu) ||
        !readReg(MCP23009_IPOL, ipol)) {
        return false;
    }

    iodir = setBit(iodir, gpx, direction);
    gppu = setBit(gppu, gpx, pullup);
    ipol = setBit(ipol, gpx, polarity);

    const bool written = i2cWrite(MCP23009_IODIR, &iodir, 1);
    return i2cWrite(MCP23009_GPPU, &gppu, 1) && i2cWrite(MCP23009_IPOL, &ipol, 1) && written;
}

void SteamiMCP23009ECore::setLevel(uint8_t gpx, uint8_t level) {
    // Drive the output level on a pin configured as output. The RMW
    // reads OLAT (the output latch) — reading GPIO would return the
    // physical pin states, which on a mixed input/output port could
    // latch input levels into OLAT and drive surprise values once an
    // input is reconfigured as an output. Per the MCP23009 datasheet
    // writing to GPIO is equivalent to writing OLAT, so the write
    // stays on GPIO for clarity at the call site.
    if (gpx > 7) {
        return;
    }

    uint8_t iodir;
    if (!readReg(MCP23009_IODIR, iodir) || getBit(iodir, gpx) == MCP23009_DIR_INPUT) {
        return;
    }

    const uint8_t mask = 1 << gpx;
    i2cUpdate(MCP23009_OLAT, mask, level == 0 ? 0 : mask);
}

uint8_t SteamiMCP23009ECore::getLevel(uint8_t gpx) {
    /*Lit le niveau logique d'un GPIO

        Args:
            gpx: Numéro de GPIO (0 à 7)

        Returns:
            MCP_LOGIC_LOW ou MCP_LOGIC_HIGH*/

    if (gpx > 7) {
        return MCP23009_LOGIC_LOW;
    }

    uint8_t iodir = readReg(MCP23009_IODIR);
    if (getBit(iodir, gpx) == MCP23009_DIR_OUTPUT) {
        return getBit(readReg(MCP23009_OLAT), gpx);
    }
    return getBit(readReg(MCP23009_GPIO), gpx);
}

void SteamiMCP23009ECore::writeReg(uint8_t reg, uint8_t value) {
    // Écrit une valeur dans un registre
    i2cWrite(reg, &value, 1);
}

uint8_t SteamiMCP23009ECore::readReg(uint8_t reg) {
    // 0 en cas d'erreur de bus
    uint8_t value = 0;
    readReg(reg, value);
    return value;
}

void SteamiMCP23009ECore::setIodir(uint8_t value) {
    // Définit le registre IODIR (Input/Output Direction)
    writeReg(MCP23009_IODIR, value);
}

uint8_t SteamiMCP23009ECore::getIodir() {
    // Lit le registre IODIR (Input/Output Direction)
    return readReg(MCP23009_IODIR);
}

void SteamiMCP23009ECore::setIpol(uint8_t value) {
    // Définit le registre IPOL (Input Polarity)
    writeReg(MCP23009_IPOL, value);
}

uint8_t SteamiMCP23009ECore::getIpol() {
    // Lit le registre IPOL (Input Polarity)
    return readReg(MCP23009_IPOL);
}

void SteamiMCP23009ECore::setGpinten(uint8_t value) {
    // Définit le registre GPINTEN (GPIO Interrupt Enable)
    writeReg(MCP23009_GPINTEN, value);
}

uint8_t SteamiMCP23009ECore::getGpinten() {
    // Lit le registre GPINTEN (GPIO Interrupt Enable)
    return readReg(MCP23009_GPINTEN);
}

void SteamiMCP23009ECore::setDefval(uint8_t value) {
    // Définit le registre DEFVAL (Default Value)
    writeReg(MCP23009_DEFVAL, value);
}

uint8_t SteamiMCP23009ECore::getDefval() {
    // Lit le registre DEFVAL (Default Value)
    return readReg(MCP23009_DEFVAL);
}

void SteamiMCP23009ECore::setIntcon(uint8_t value) {
    // Définit le registre INTCON (Interrupt Control)
    writeReg(MCP23009_INTCON, value);
}

uint8_t SteamiMCP23009ECore::getIntcon() {
    // Lit le registre INTCON (Interrupt Control)
    return readReg(MCP23009_INTCON);
}

void SteamiMCP23009ECore::setIocon(MCP23009Config config) {
    /*Définit le registre IOCON (I/O Configuration)

        Args:
            config: Instance de MCP23009Config ou valeur entière*/
    writeReg(MCP23009_IOCON, config.getRegisterValue());
}

MCP23009Config SteamiMCP23009ECore::getIocon() {
    /*Lit le registre IOCON (I/O Configuration)

            Returns:
                Instance de MCP23009Config*/

    return MCP23009Config(readReg(MCP23009_IOCON));
}

void SteamiMCP23009ECore::setGppu(uint8_t value) {
    // Définit le registre GPPU (GPIO Pull-Up)
    writeReg(MCP23009_GPPU, value);
}

uint8_t SteamiMCP23009ECore::getGppu() {
    // Lit le registre GPPU (GPIO Pull-Up)
    return readReg(MCP23009_GPPU);
}

uint8_t SteamiMCP23009ECore::getIntf() {
    // Lit le registre INTF (Interrupt Flag)
    return readReg(MCP23009_INTF);
}

uint8_t SteamiMCP23009ECore::getIntcap() {
    // Lit le registre INTCAP (Interrupt Captured value)
    return readReg(MCP23009_INTCAP);
}

void SteamiMCP23009ECore::setGpio(uint8_t value) {
    // Définit le registre GPIO
    writeReg(MCP23009_GPIO, value);
}

uint8_t SteamiMCP23009ECore::getGpio() {
    // Lit le registre GPIO
    return readReg(MCP23009_GPIO);
}

bool SteamiMCP23009ECore::gpio(uint8_t& value) {
    // Lit le registre GPIO en une transaction et signale les erreurs de bus.
    return readReg(MCP23009_GPIO, value);
}

bool SteamiMCP23009ECore::readReg(uint8_t reg, uint8_t& value) {
    // Lit un registre et signale les erreurs de bus ; value reste inchangée
    // en cas d'erreur.
    uint8_t read;
    if (!i2cRead(reg, &read, 1)) {
        return false;
    }
    value = read;
    return true;
}

bool SteamiMCP23009ECore::setOlat(uint8_t value) {
    // Définit le registre OLAT (Output Latch)
    return i2cWrite(MCP23009_OLAT, &value, 1);
}

bool SteamiMCP23009ECore::olat(uint8_t& value) {
    // Lit le registre OLAT et signale les erreurs de bus.
    return readReg(MCP23009_OLAT, value);
}

uint8_t SteamiMCP23009ECore::getOlat() {
    // Lit le registre OLAT (Output Latch)
    return readReg(MCP23009_OLAT);
}

bool SteamiMCP23009ECore::sendEnableInterrupt(uint8_t gpx) {
    /* Active l'interruption pour un GPIO spécifique

        Le callback doit déjà être enregistré : une interruption qui arrive
        dès l'écriture de GPINTEN le trouve. Avant cette écriture,
        l'interruption en attente est lue et effacée, pour qu'un changement
        antérieur à l'enregistrement n'appelle pas le nouveau callback. Le
        niveau lu à ce moment devient le dernier niveau connu du GPIO, sans
        événement, et les événements de ce GPIO encore en file sont
        abandonnés. Les événements en attente des autres GPIO sont transmis
        à leurs callbacks, pas perdus.

        Sur une erreur de bus (composant absent ou maintenu en reset par
        powerOff()), le GPIO reste désactivé (retiré de _enabled, GPINTEN non
        écrit) : un niveau non lu deviendrait un faux événement, et un
        registre lu comme 0 effacerait les bits des autres GPIO. watched()
        ne le compte plus : le propriétaire du suivi le reconfigure à
        l'appel suivant.

        Args:
            gpx: Numéro de GPIO (0 à 7)

        Returns:
            false sur une erreur de bus*/

    const uint8_t bit = static_cast<uint8_t>(1 << gpx);

    // INTCON d'abord, bit à 0 = comparer avec l'état précédent : en mode
    // DEFVAL, activer GPINTEN déclencherait une interruption tout de suite.
    uint8_t intcon = 0;
    if (!readReg(MCP23009_INTCON, intcon)) {
        // Les lectures déjà en file ne transmettent plus d'événement de gpx.
        _generation++;
        _registered[gpx] = _generation;
        _enabled &= static_cast<uint8_t>(~bit);
        return false;
    }
    writeReg(MCP23009_INTCON, static_cast<uint8_t>(intcon & ~bit));

    // Effacer l'interruption en attente. Pour un GPIO que suit déjà le
    // callback de watchChanges(), ses événements restent en file pour lui ;
    // sinon, sans événement de gpx, son niveau actuel devient son dernier
    // niveau connu.
    uint8_t gpinten = 0;
    const bool ok =
        readInterrupt(getBit(watched(), gpx) ? 0 : bit) && readReg(MCP23009_GPINTEN, gpinten);

    // Les lectures déjà en file, celle-ci comprise, ne transmettent plus
    // d'événement de gpx aux callbacks enregistrés ici.
    _generation++;
    _registered[gpx] = _generation;
    if (ok) {
        _enabled |= bit;
        writeReg(MCP23009_GPINTEN, static_cast<uint8_t>(gpinten | bit));
    } else {
        _enabled &= static_cast<uint8_t>(~bit);
    }

    // Puis transmettre les événements des autres GPIO.
    dispatchQueued();
    return ok;
}

void SteamiMCP23009ECore::sendDisableInterrupt(uint8_t gpx) {
    /* Désactive l'interruption pour un GPIO spécifique

        Un registre qui n'a pas pu être lu n'est pas écrit : l'écrire à
        partir de 0 désactiverait les autres GPIO. gpx ne transmet plus
        d'événement dans tous les cas.

        Args:
            gpx: Numéro de GPIO (0 à 7)*/

    const uint8_t mask = static_cast<uint8_t>(~(1 << gpx));

    // Plus aucun événement de gpx à partir d'ici, même trouvé dans GPIO.
    _enabled &= mask;

    // GPINTEN, INTCON (état précédent) et DEFVAL (bas) à 0 pour gpx.
    for (uint8_t reg : {MCP23009_GPINTEN, MCP23009_INTCON, MCP23009_DEFVAL}) {
        uint8_t value = 0;
        if (readReg(reg, value)) {
            writeReg(reg, static_cast<uint8_t>(value & mask));
        }
    }
}

void SteamiMCP23009ECore::clearCallbacks(uint8_t gpx) {
    _eventsChange[gpx] = nullptr;
    _eventsFall[gpx] = nullptr;
    _eventsRise[gpx] = nullptr;
}

bool SteamiMCP23009ECore::interruptOnChange(uint8_t gpx, std::function<void(uint8_t)> callback) {
    /* Active et enregistre un callback pour les changements d'état d'un GPIO

        Args:
            gpx: Numéro de GPIO (0 à 7)
            callback: Fonction appelée lors d'un changement (reçoit le niveau
                de l'événement : capturé dans INTCAP, ou lu dans GPIO pour un
                changement que le composant n'a pas signalé)*/

    if (gpx > 7) {
        return false;
    }

    _eventsChange[gpx] = std::move(callback);
    return sendEnableInterrupt(gpx);
}

bool SteamiMCP23009ECore::interruptOnFalling(uint8_t gpx, std::function<void()> callback) {
    /*Active et enregistre un callback pour les fronts descendants d'un GPIO

        Args:
            gpx: Numéro de GPIO (0 à 7)
            callback: Fonction appelée lors d'un front descendant (pas de paramètre)*/

    if (gpx > 7) {
        return false;
    }

    _eventsFall[gpx] = std::move(callback);
    return sendEnableInterrupt(gpx);
}

bool SteamiMCP23009ECore::interruptOnRising(uint8_t gpx, std::function<void()> callback) {
    /*Active et enregistre un callback pour les fronts montants d'un GPIO

        Args:
            gpx: Numéro de GPIO (0 à 7)
            callback: Fonction appelée lors d'un front montant (pas de paramètre)*/

    if (gpx > 7) {
        return false;
    }

    _eventsRise[gpx] = std::move(callback);
    return sendEnableInterrupt(gpx);
}

void SteamiMCP23009ECore::disableInterrupt(uint8_t gpx) {
    /*Désactive et désenregistre tous les callbacks pour un GPIO

        Args:
            gpx: Numéro de GPIO (0 à 7)*/

    if (gpx > 7) {
        return;
    }

    // Un GPIO suivi par watchChanges() reste activé pour lui.
    if (!getBit(watched(), gpx)) {
        sendDisableInterrupt(gpx);
    }
    clearCallbacks(gpx);
}

void SteamiMCP23009ECore::watchChanges(uint8_t mask, void (*callback)(uint8_t gpx, uint8_t level)) {
    /* Enregistre le callback de suivi des GPIO de mask, à côté de ceux du sketch

        Les enregistrements du sketch ne le remplacent pas et
        disableInterrupt() laisse ses GPIO activés. Les GPIO de mask pas
        encore activés le sont comme par interruptOnChange(). Un seul suivi
        par composant : un appel remplace le précédent.

        Args:
            mask: GPIO suivis (un bit par GPIO)
            callback: Fonction appelée à chaque changement, avec le GPIO et
                le niveau ; nullptr retire le suivi (les GPIO restent
                activés)*/

    _watch = callback;
    _watched = (callback != nullptr) ? mask : 0;
    // Les lectures déjà en file ne lui transmettent rien.
    _generation++;
    _watchedSince = _generation;
    for (uint8_t i = 0; i < 8; i++) {
        if (getBit(_watched, i) && !getBit(_enabled, i)) {
            sendEnableInterrupt(i);
        }
    }
}

uint8_t SteamiMCP23009ECore::watched() const {
    return static_cast<uint8_t>(_watched & _enabled);
}

void SteamiMCP23009ECore::poll() {
    // Non-ISR dispatcher. Call this from loop() (or any non-interrupt
    // context) — it runs interruptEvent() with the bus + callback rules
    // of normal user code.
    if (!_interruptLine) {
        // No MCU interrupt line: the chip keeps its own INTF/INTCAP latch,
        // so reading it at each call finds what changed since the last one.
        if (_enabled != 0) {
            interruptEvent();
        }
        return;
    }
    if (_irqPending) {
        _irqPending = false;
        // A failed read leaves the chip interrupt set: INT stays asserted
        // and gives no new edge. Keep the flag so the next call reads again.
        if (!interruptEvent()) {
            _irqPending = true;
        }
    }
}

bool SteamiMCP23009ECore::interruptEvent() {
    // See the header for the event order, the queue and the limits.
    bool ok = readInterrupt(0);
    dispatchQueued();
    return ok;
}

bool SteamiMCP23009ECore::readInterrupt(uint8_t skipMask) {
    // Lit et efface l'interruption en attente, et met ses événements en
    // file. skipMask : GPIO dont l'événement est ignoré ; leur niveau
    // actuel devient leur dernier niveau connu.
    //
    // INTF, puis INTCAP (niveau des GPIO capturé au moment de
    // l'interruption), puis GPIO. Selon IOCON.INTCC, la lecture de INTCAP
    // ou celle de GPIO efface l'interruption : lire les deux l'efface dans
    // tous les cas. readReg(uint8_t) renvoie 0 sur une erreur de bus, ce
    // qui ressemblerait à des boutons actifs à l'état bas tous appuyés :
    // sur erreur, ni événement ni mise à jour des niveaux.
    uint8_t intf = 0;
    uint8_t captured = 0;
    uint8_t gpio = 0;
    if (!readReg(MCP23009_INTF, intf) || !readReg(MCP23009_INTCAP, captured) ||
        !readReg(MCP23009_GPIO, gpio)) {
        return false;
    }

    const uint8_t enabled = _enabled & static_cast<uint8_t>(~skipMask);
    const uint8_t last = _levels;
    // GPIO dans INTF dont le niveau capturé diffère du dernier connu.
    const uint8_t fromIntcap = intf & enabled & (captured ^ last);
    // GPIO dont le niveau actuel diffère encore (après fromIntcap) :
    // changements après la capture, ou que le composant n'a pas signalés.
    const uint8_t fromGpio = enabled & (gpio ^ last ^ fromIntcap);

    const bool full = ((_tail - _head) & (2 * kQueueLen - 1)) == kQueueLen;
    // File pleine : les GPIO activés gardent leur dernier niveau connu, et
    // une nouvelle lecture, une fois la file vidée, retrouve leurs
    // changements dans GPIO.
    const uint8_t tracked = full ? skipMask : static_cast<uint8_t>(skipMask | enabled);
    _levels = static_cast<uint8_t>((last & ~tracked) | (gpio & tracked));
    if (full) {
        _overflow = true;
        return true;
    }

    _queue[_tail % kQueueLen] = {fromIntcap, captured, fromGpio, gpio, _generation};
    _tail = static_cast<uint8_t>((_tail + 1) % (2 * kQueueLen));
    return true;
}

void SteamiMCP23009ECore::dispatchQueued() {
    // Transmet aux callbacks les événements en file, dans l'ordre. Un seul
    // appel transmet à la fois : un appel fait pendant un callback revient
    // tout de suite, et ses événements sont transmis par l'appel en cours,
    // après ceux qui les précèdent.
    while (!_dispatching && (_head != _tail || _overflow)) {
        _dispatching = true;
        if (_head != _tail) {
            const InterruptRead read = _queue[_head % kQueueLen];
            _head = static_cast<uint8_t>((_head + 1) % (2 * kQueueLen));
            // Les niveaux capturés précèdent les niveaux actuels.
            for (uint8_t i = 0; i < 8; i++) {
                if (getBit(read.fromIntcap, i)) {
                    dispatch(i, getBit(read.captured, i), read.generation);
                }
            }
            for (uint8_t i = 0; i < 8; i++) {
                if (getBit(read.fromGpio, i)) {
                    dispatch(i, getBit(read.gpio, i), read.generation);
                }
            }
        } else {
            // File vidée après un débordement : relire les changements qui
            // n'y ont pas trouvé de place.
            _overflow = false;
            readInterrupt(0);
        }
        _dispatching = false;
    }
}

void SteamiMCP23009ECore::dispatch(uint8_t gpx, uint8_t level, uint32_t generation) {
    // Appelle les callbacks du GPIO gpx, sauf si son interruption a été
    // désactivée, ou enregistrée à nouveau, après la lecture de
    // l'événement ; puis celui de watchChanges(), sauf s'il a été retiré, ou
    // enregistré à nouveau, après cette lecture. Chaque callback est copié
    // avant l'appel : il peut remplacer ou effacer son propre emplacement
    // (nouvel enregistrement, disableInterrupt) pendant qu'il s'exécute, et
    // l'état est relu après chaque appel.
    auto current = [this, gpx, generation]() {
        return getBit(_enabled, gpx) && static_cast<int32_t>(generation - _registered[gpx]) >= 0;
    };

    if (current()) {
        std::function<void()> edge =
            (level == MCP23009_LOGIC_HIGH) ? _eventsRise[gpx] : _eventsFall[gpx];
        if (edge) {
            edge();
        }
    }
    if (current()) {
        std::function<void(uint8_t)> change = _eventsChange[gpx];
        if (change) {
            change(level);
        }
    }
    void (*const watch)(uint8_t, uint8_t) = _watch;
    if (getBit(watched(), gpx) && static_cast<int32_t>(generation - _watchedSince) >= 0) {
        watch(gpx, level);
    }
}

MCP23009Pin::MCP23009Pin(SteamiMCP23009ECore& mcp, uint8_t pinNumber, uint8_t mode, uint8_t pull,
                         uint8_t value)
    : _mcp(mcp), _pinNumber(pinNumber), _mode(mode), _pull(pull), _value(value) {
    if (_mode != 0xFF) {
        init(_mode, _pull, _value);
    }
}

MCP23009Pin::~MCP23009Pin() {
    // If irq() was ever called on this Pin, the parent expander still
    // holds [this]-capturing lambdas in its callback arrays. Strip
    // them on destruction so a deferred poll() doesn't invoke a dead
    // object. Safe to call unconditionally: disableInterrupt is a
    // no-op when no callback was registered.
    _mcp.disableInterrupt(_pinNumber);
}

void MCP23009Pin::init(uint8_t mode, uint8_t pull, uint8_t value) {
    /*(Re)configure la pin

        Args:
            mode: Mode de la pin (IN ou OUT)
            pull: Configuration du pull-up (PULL_UP ou -1)
            value: Valeur initiale si en mode OUT*/

    if (mode != 0xFF) {
        _mode = mode;
    }
    if (pull != 0xFF) {
        _pull = pull;
    } else {
        // pull == 0xFF — sentinel for "no pull-up requested".
        _pull = MCP23009_NO_PULLUP;
    }

    uint8_t pullup = (_pull == PULL_UP) ? MCP23009_PULLUP : MCP23009_NO_PULLUP;

    _mcp.setup(_pinNumber, _mode, pullup);

    if (value != 0xFF && _mode == OUT) {
        this->value(value);
    }
}

uint8_t MCP23009Pin::value(uint8_t x) {
    /*Obtient ou définit la valeur de la pin

        Args:
            x: Nouvelle valeur (0 ou 1), ou None pour lire

        Returns:
            Si x est None, retourne la valeur actuelle (0 ou 1)
            Sinon, retourne None après avoir défini la valeur*/

    if (x == 0xff) {
        return _mcp.getLevel(_pinNumber);
    }
    uint8_t level = (x) ? MCP23009_LOGIC_HIGH : MCP23009_LOGIC_LOW;
    _mcp.setLevel(_pinNumber, level);
    return 0;
}

void MCP23009Pin::on() {
    // Met la pin à l'état haut (1)
    value(1);
}

void MCP23009Pin::off() {
    // Met la pin à l'état bas (0)
    value(0);
}

void MCP23009Pin::toggle() {
    // Inverse l'état de la pin
    value(1 - value());
}

void MCP23009Pin::irq(std::function<void()> handler, uint16_t trigger, [[maybe_unused]] bool hard) {
    /*Configure une interruption sur la pin

        Le handler s'exécute depuis poll() / interruptEvent(), après coup :
        la broche a pu changer depuis l'interruption. Dans le handler,
        irqLevel() donne le niveau de l'événement, et value() le niveau
        actuel. L'enregistrement remplace le précédent (callbacks et
        trigger).

        Args:
            handler: Fonction appelée lors de l'interruption
            trigger: Type de déclenchement (IRQ_FALLING, IRQ_RISING, ou les deux)
            hard: Non utilisé (pour compatibilité avec machine.Pin)

        Exemple:
            pin.irq([&]() { Serial.println(pin.irqLevel() == 0 ? "appuyé" : "relâché"); });*/

    _irqHandler = std::move(handler);
    _irqTrigger = trigger;

    // Retirer les callbacks d'un enregistrement précédent, qui peut avoir
    // utilisé un autre trigger.
    _mcp.clearCallbacks(_pinNumber);

    if (trigger & IRQ_FALLING) {
        if (trigger & IRQ_RISING) {
            _mcp.interruptOnChange(_pinNumber, [this](uint8_t level) { deliver(level); });
        } else {
            _mcp.interruptOnFalling(_pinNumber, [this]() { deliver(MCP23009_LOGIC_LOW); });
        }
    } else if (trigger & IRQ_RISING) {
        _mcp.interruptOnRising(_pinNumber, [this]() { deliver(MCP23009_LOGIC_HIGH); });
    }
}

void MCP23009Pin::deliver(uint8_t level) {
    // Note le niveau de l'événement, puis appelle le handler. Copié avant
    // l'appel : le handler peut appeler irq() à nouveau.
    _irqLevel = level;
    std::function<void()> handler = _irqHandler;
    if (handler) {
        handler();
    }
}

uint8_t MCP23009Pin::irqLevel() const {
    return _irqLevel;
}

uint8_t MCP23009Pin::mode(uint8_t mode) {
    /*Obtient ou définit le mode de la pin

        Args:
            mode: Nouveau mode (IN ou OUT), ou None pour lire

        Returns:
            Le mode actuel si mode est None*/
    if (mode == 0xff) {
        return _mode;
    }
    init(mode, _pull, 0xff);
    return _mode;
}

uint8_t MCP23009Pin::pull(uint8_t pull) {
    /*Obtient ou définit la configuration du pull-up

        Args:
            pull: Nouvelle configuration (PULL_UP ou -1), ou None pour lire

        Returns:
            La configuration actuelle si pull est None*/

    if (pull == 0xff) {
        return _pull;
    }
    init(_mode, pull, 0xff);
    return _pull;
}

MCP23009ActiveLowPin::MCP23009ActiveLowPin(SteamiMCP23009ECore& mcp, uint8_t pinNumber,
                                           uint8_t mode, uint8_t pull, uint8_t value)
    : _mcp(mcp),
      _pinNumber(pinNumber),
      _mode(mode),
      _pull(pull),
      _value(value),
      _pin(mcp, pinNumber, 0xFF, 0xFF, 0xFF) {
    if (_mode == 0xff) {
        _mode = MCP23009Pin::OUT;
    }
    _pin.init(_mode, _pull, 0xFF);
    if (_value != 0xff) {
        this->value(_value);
    } else if (_mode == MCP23009Pin::OUT) {
        _pin.value(1);
    }
}

void MCP23009ActiveLowPin::init(uint8_t mode, uint8_t pull, uint8_t value) {
    /*(Re)configure la pin

        Args:
            mode: Mode de la pin (IN ou OUT)
            pull: Configuration du pull-up
            value: Valeur initiale logique (inversée avant application)*/

    _pin.init(mode, pull, 0xff);

    if (value != 0xff) {
        this->value(value);
    }
}

uint8_t MCP23009ActiveLowPin::value(uint8_t x) {
    /*Obtient ou définit la valeur logique de la pin (avec inversion)

        Args:
            x: Nouvelle valeur logique (1=on, 0=off), ou None pour lire

        Returns:
            Si x est None, retourne la valeur logique actuelle
            (inversée par rapport au GPIO physique)*/

    if (x == 0xff) {
        return 1 - _pin.value();
    }
    _pin.value(1 - x);
    return 0;
}

void MCP23009ActiveLowPin::on() {
    // Active la sortie (GPIO LOW pour active-low)
    _pin.value(0);
}

void MCP23009ActiveLowPin::off() {
    // Désactive la sortie (GPIO HIGH pour active-low)
    _pin.value(1);
}

void MCP23009ActiveLowPin::toggle() {
    // Inverse l'état de la pin
    _pin.toggle();
}

void MCP23009ActiveLowPin::irq(std::function<void()> handler, uint16_t trigger, bool hard) {
    /*Configure une interruption sur la pin

        ATTENTION: Les triggers sont inversés en mode active-low !
        - IRQ_FALLING sur la pin logique = IRQ_RISING sur le GPIO physique
        - IRQ_RISING sur la pin logique = IRQ_FALLING sur le GPIO physique

        Args:
            handler: Fonction appelée lors de l'interruption
            trigger: Type de déclenchement (inversé automatiquement)
            hard: Non utilisé (pour compatibilité)

        Returns:
            Un objet callback*/

    // 0xFFFF is the header sentinel for "no override" (matches the
    // default argument); skip inversion in that case. A narrower
    // 0xff literal compared against a uint16_t would mis-match the
    // header default and always invert.
    if (trigger != 0xFFFF) {
        uint16_t invertedTrigger = 0;
        if (trigger & IRQ_FALLING) {
            invertedTrigger |= IRQ_RISING;
        }
        if (trigger & IRQ_RISING) {
            invertedTrigger |= IRQ_FALLING;
        }
        trigger = invertedTrigger;
    }
    _pin.irq(std::move(handler), trigger, hard);
}

uint8_t MCP23009ActiveLowPin::irqLevel() const {
    // Niveau logique de l'événement en cours (inversé par rapport au GPIO).
    uint8_t level = _pin.irqLevel();
    if (level == IRQ_LEVEL_NONE) {
        return level;
    }
    return static_cast<uint8_t>(1 - level);
}

uint8_t MCP23009ActiveLowPin::mode(uint8_t mode) {
    /*Obtient ou définit le mode de la pin

        Args:
            mode: Nouveau mode (IN ou OUT), ou None pour lire

        Returns:
            Le mode actuel si mode est None*/

    return _pin.mode(mode);
}

uint8_t MCP23009ActiveLowPin::pull(uint8_t pull) {
    /*Obtient ou définit la configuration du pull-up

        Args:
            pull: Nouvelle configuration (PULL_UP ou -1), ou None pour lire

        Returns:
            La configuration actuelle si pull est None*/

    return _pin.pull(pull);
}

uint8_t MCP23009ActiveLowPin::pinNumber() {
    // Retourne le numéro du GPIO
    return _pinNumber;
}