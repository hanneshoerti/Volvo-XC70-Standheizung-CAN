# Haftungsausschluss / Disclaimer

**Bitte vor dem Nachbau vollständig lesen.**

## Kein offizielles Produkt
Dies ist ein privates Hobbyprojekt. Es steht in keiner Verbindung zur Volvo Car Corporation, zu Webasto, Eberspächer oder anderen Herstellern und wird von diesen weder unterstützt noch geprüft. Markennamen werden nur verwendet, um zu beschreiben, für welches Fahrzeug das Projekt gedacht ist. Sie gehören ihren jeweiligen Inhabern.

## Herkunft der Informationen
Alle beschriebenen CAN-Botschaften wurden **durch eigenes Mitschneiden am eigenen Fahrzeug** beobachtet und ausprobiert. Es wurden keine Daten, Dokumente oder Software des Herstellers verwendet (z. B. keine Diagnosesoftware, keine Werkstatthandbücher, keine Datenbanken). Der Code ist vollständig selbst geschrieben.

## Benutzung auf eigene Gefahr
- Der Nachbau und die Benutzung erfolgen **vollständig auf eigene Gefahr und eigene Verantwortung**.
- Das Projekt greift in die **Fahrzeugelektronik** ein: Ein Gerät am OBD-Anschluss sendet Botschaften auf den CAN-Bus des Fahrzeugs. Falsch verdrahtete Hardware oder fehlerhafte Software kann Fehlerspeichereinträge, Fehlfunktionen von Steuergeräten, eine entladene Starterbatterie, Kurzschlüsse oder Schäden am Fahrzeug verursachen.
- Die beschriebenen Botschaften wurden **an einem einzigen Fahrzeug** beobachtet (Volvo XC70, Baujahr 2008, mit Keyless). Ob sie an anderen Fahrzeugen, Baujahren, Ausstattungen oder Heizungstypen genauso funktionieren, ist **nicht getestet**.
- Die Firmware ist ohne jede Gewährleistung veröffentlicht (siehe [LICENSE](LICENSE)). Die Autoren haften, soweit gesetzlich zulässig, nicht für Schäden an Fahrzeug, Personen oder Sachen, die durch Nachbau oder Benutzung entstehen.

## Gewährleistung, Garantie, Versicherung
Eingriffe in die Fahrzeugelektronik können Ansprüche aus Gewährleistung, Herstellergarantie oder Versicherung beeinträchtigen. Kläre das im Zweifel vorher mit deiner Werkstatt bzw. Versicherung. Im Zweifel das Gerät vor einem Werkstattbesuch abstecken.

## Sicherheitshinweise zur Standheizung
- **Niemals in geschlossenen Räumen** (Garage, Tiefgarage) starten: Eine brennstoffbetriebene Standheizung erzeugt Abgase mit **Kohlenmonoxid**. Lebensgefahr!
- **Nicht an Tankstellen** oder in der Nähe brennbarer Dämpfe betreiben.
- **Brandgefahr:** Die Heizung erzeugt hohe Temperaturen am Brenner und Abgasrohr. Nicht über trockenem Gras, Laub oder anderem brennbarem Material starten. Auch fehlerhafte Verdrahtung (ohne Sicherung, Kurzschluss) kann einen Kabelbrand verursachen.
- Die Heizung kann über den Schlüssel auch **versehentlich** gestartet werden (zweimal die Lampentaste). Prüfe, ob das in deiner Umgebung ein Risiko ist, und schalte die Funktion bei Bedarf ab.
- Halte dich an die Bedienungsanleitung des Fahrzeugs und der Heizung sowie an die örtlichen Vorschriften.

## Elektrische Sicherheit
- Pin 16 der OBD-Buchse ist **Dauerplus** (direkt an der Batterie). Eine **Sicherung** (z. B. 1 A) in der Zuleitung wird dringend empfohlen.
- Den Step-Down-Wandler **vor dem Anschließen** an das ESP32 auf 5,0 V einstellen und nachmessen.
- Das Gerät verbraucht auch bei abgestelltem Fahrzeug Strom. Achte auf den Ladezustand der Batterie.

## Keine Rechtsberatung
Diese Hinweise sind keine Rechtsberatung. Die rechtliche Lage (z. B. Zulassung, Betriebserlaubnis, Versicherung) kann je nach Land unterschiedlich sein.

---

### English summary
This is an unofficial hobby project, not affiliated with or endorsed by Volvo Car Corporation or any heater manufacturer. Trademarks are used for descriptive purposes only. Building and using it is **entirely at your own risk**: the device sends messages on the vehicle's CAN bus and may cause malfunctions, fault codes, a drained battery or damage. Tested on one vehicle only (Volvo XC70, 2008, keyless). All CAN messages were found by sniffing the author's own car; no manufacturer documents or software were used. Never run a fuel-operated heater in an enclosed space (carbon monoxide) or above flammable material (fire hazard). Provided "as is" without any warranty, see [LICENSE](LICENSE). This is not legal advice.
