# Selbst sniffen: Botschaften am eigenen Auto finden

🇬🇧 [English](../en/sniffing.md) · 🇩🇪 **Deutsch**

Wenn dein Fahrzeug anders reagiert oder du weitere Funktionen suchst, kannst du die Botschaften selbst mitschneiden. Die Hardware aus [hardware.md](hardware.md) eignet sich dafür direkt.

## Grundregeln
- Beim Mitschneiden **nur zuhören** (Listen-Only-Modus des CAN-Controllers). Dann sendet und quittiert der ESP32 nichts, und der Bus bleibt unbeeinflusst.
- Erst senden, wenn man genau weiß, was eine Botschaft bewirkt. Senden immer nur gezielt und kurz.
- Mitschnitte (`.log`, `.csv`) enthalten Daten deines Fahrzeugs. Vor dem Teilen anschauen, was drinsteht. Fahrgestellnummern sind auf dem Komfort-Bus zwar selten, aber möglich.

## Werkzeuge
- **ESP32 im Listen-Only-Modus** mit einer Firmware, die Frames per Seriell oder WLAN weitergibt, z. B. im **GVRET**-Format.
- **[SavvyCAN](https://www.savvycan.com/)** (kostenlos) zum Anzeigen, Filtern und Vergleichen. Es kann GVRET-Geräte direkt einlesen und `candump`-Logs bzw. CSV öffnen.
- Alternativ unter Linux: `can-utils` (`candump`, `cansniffer`) mit einem SocketCAN-Adapter.

## Vorgehen: Baseline und Marker
1. **Baseline aufnehmen:** 30–60 s mitschneiden, während du alles machst, *außer* der gesuchten Aktion (z. B. im Menü bis zur Standheizung blättern, aber nicht starten).
2. **Aktion auslösen** und dir die Uhrzeit bzw. einen Marker notieren.
3. **Vergleichen:** Gesucht sind IDs oder Byte-Werte, die in der Baseline nie vorkamen und kurz nach dem Marker auftauchen.
4. **Wiederholen:** Aktion und Gegenaktion (Start, Stopp, Start) mehrfach. Die richtige Botschaft kommt jedes Mal.
5. **Ursache und Wirkung trennen:** Die Anforderung kommt zuerst, Statusmeldungen anderer Steuergeräte folgen einige 100 ms später. Bei der Standheizung war `0B0` die Anforderung und `470`, `440`, `32A` waren Statusmeldungen.
6. **Sendetest:** Erst dann die Anforderung selbst senden, möglichst bei eingeschalteter Zündung (Bus wach), und auf die Statusmeldung achten.

## Typische Stolpersteine
- **Bus schläft:** Bei abgestelltem Auto kommen keine Frames. Tür öffnen oder Zündung an weckt ihn.
- **Einmal reicht oft nicht:** Viele Botschaften werden zyklisch gesendet. Ein einzelner eigener Frame geht unter, mehrere Wiederholungen im Takt der Originalbotschaft helfen.
- **Zustände bleiben hängen:** Manche Empfänger übernehmen einfach den letzten Wert (siehe Spiegelblinker `06C`). Nach einem Test immer den Ruhewert senden.
- **Abschlusswiderstand:** Der 120-Ω-Widerstand auf dem Transceiver-Modul muss im Auto weg.
