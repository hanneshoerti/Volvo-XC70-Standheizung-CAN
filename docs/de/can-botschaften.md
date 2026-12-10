# Gefundene CAN-Botschaften (Volvo XC70, 2008)

🇬🇧 [English](../en/can-messages.md) · 🇩🇪 **Deutsch**

Alle Botschaften wurden durch eigenes Mitschneiden am eigenen Fahrzeug beobachtet.
**Getestet nur an einem XC70, Baujahr 2008, mit Keyless.** Andere Modelle, Baujahre und Heizungstypen sind ungetestet.

| Eigenschaft | Wert |
|---|---|
| Bus | MS-CAN (Komfort-Bus, „low speed“) |
| Anschluss | OBD Pin 3 (CAN High), Pin 11 (CAN Low) |
| Bitrate | 125 kbit/s |
| IDs | 11 Bit (Standard-Frames), immer 8 Datenbytes |
| Zählweise | **Byte 1 bis Byte 8** (Byte 1 = erstes Datenbyte) |

![Funktionsablauf](../bilder/funktionsablauf.svg)

## Übersicht

| ID | Byte | Bedeutung | Werte | Richtung |
|---|---|---|---|---|
| `0B0` | 3 | Standheizung Start/Stopp | `03` Start-Impuls, danach `01`; `02` Stopp-Impuls, danach `00` | ESP sendet |
| `470` | 7 | Heizungsstatus | `08` aus, `09` startet, `0A` / `0D` läuft | ESP liest |
| `180` | 2 | Lampentaste am Funkschlüssel | `36` Licht ein (danach `12`), `24` Licht aus (danach `00`) | ESP liest |
| `06C` | 4 | Spiegelblinker | `E8` an, `88` aus, `08` Ruhewert | ESP sendet |
| `501` | – | Netzwerk-Management: CEM weckt den Bus | `01 01 00 00 01 …` | ESP liest |

## 0B0: Standheizung starten und stoppen
Im Normalbetrieb sendet das Fahrzeug `0B0` etwa 20-mal pro Sekunde. Byte 3 steht in Ruhe auf `00`.

| Aktion | Frame (Byte 1–8) | Wiederholung |
|---|---|---|
| Start | `00 00 03 00 00 00 02 00` | 20× im Abstand von 50 ms |
| Stopp | `00 00 02 00 00 00 02 00` | 20× im Abstand von 50 ms |

- Beim Start über das Menü im Kombiinstrument kommt ein einzelner Frame mit `03`, danach steht Byte 3 dauerhaft auf `01`. Beim Stopp kommt `02`, danach wieder `00`.
- Ein einzelner Frame hat beim Test nicht zuverlässig gereicht, **20 Wiederholungen im 50-ms-Takt** dagegen schon.
- Byte 8 wechselt im Original bei jedem Frame zwischen `00` und `20`. Für den Start war das nicht nötig.
- **Kollisionen vermeiden:** Ist das Kombiinstrument (DIM) wach, sendet es `0B0` selbst. Sendet man gleichzeitig dieselbe ID mit anderem Inhalt, kann der Bus in den Fehlerzustand BUS-OFF gehen. Die Firmware sendet deshalb direkt nach einem DIM-Frame, übernimmt dessen Lebenszeichen (Byte 8) und schaltet die automatische Wiederholung des CAN-Controllers ab (single-shot). Dasselbe gilt für `06C`.

## 470: Heizungsstatus (Rückmeldung)
Byte 7: `08` = aus, `09` = startet, `0A` bzw. `0D` = läuft. Das Byte ist offenbar ein Bitfeld: Entscheidend ist das untere Nibble (`x8` aus, `x9` startet, `xA`/`xD` läuft). Auch `48` wurde beobachtet und bedeutet „aus“.
Nach einem Start geht der Wert nach rund 0,3 s auf `09` und nach etwa 3 s auf `0A`. Nach einem Stopp kann er wegen des Nachlaufs der Heizung noch eine Weile „läuft“ melden.

Ebenfalls passend zum Start/Stopp ändern sich `440` Byte 3 (`10` → `1C` → `14`) und `32A` Byte 3 (`38` → `39` → `3A`). Sie werden von der Firmware nicht gebraucht.

## 180: Lampentaste (Approach Light)
Byte 2: Beim Einschalten kurz `36`, danach dauerhaft `12`. Beim Ausschalten kurz `24`, danach `00`.
Die Firmware wertet **zwei Tastendrücke innerhalb von 3 s** als Befehl zum Umschalten der Heizung. Ein einzelner Druck bleibt normales Umfeldlicht.

## 06C: Spiegelblinker (Quittung)
Byte 4 steuert die Blinker in den Außenspiegeln (geschaltet von den Türmodulen):
`E8` (bzw. `68`) = leuchtet, `88` = sofort aus, `08` = Ruhewert.

Wichtig:
- Die Türmodule übernehmen einfach den **letzten** Wert. Wer `E8` sendet, muss danach sicher `88` und `08` senden, sonst bleiben die Blinker an. Die Firmware schickt nach dem Blinken 15× `88` und 5× `08`.
- Die übrigen Bytes übernimmt die Firmware aus dem aktuellen Busverkehr und ändert nur Byte 4. Beispiel aus dem Mitschnitt: `00 38 1C E8 31 B5 2F 20`.
- Bleiben die Blinker trotzdem einmal an: Warnblinker kurz ein- und ausschalten oder das Auto auf- und wieder zusperren.

Muster der Firmware: **4× kurz** (250 ms an, 250 ms aus) = Start, **2× lang** (1,2 s an) = Stopp.

## Bus schläft: Wecken
- Abgestellt und abgesperrt schläft der MS-CAN nach kurzer Zeit. Das **CEM** weckt ihn mit der Netzwerk-Management-Botschaft `501` (`01 01 00 00 01 …`). Danach melden sich weitere Knoten (`503`, `504`, `505`, `509`, `526`, `547`). Bei aktivem Heizungs-Timer passiert das etwa alle 60 s für rund 7 s.
- Beim Druck auf die Lampentaste weckt das CEM den Bus selbst. `180` folgt nur rund 60 ms nach `501`.
- Der eingebaute Heizungs-Timer sendet **kein** `0B0`. Hier weckt das Heizungssteuergerät den Bus selbst (`4FF`, dann Knoten `509`).

**Weck- und Startablauf der Firmware** (ab v1.0.11):
1. Schläft der Bus, sendet die Firmware einen ersten Frame. Der CAN-Controller wiederholt ihn automatisch, bis ein Steuergerät ihn quittiert. Das weckt den Bus.
2. Sie wartet, bis der Bus mindestens 2 s wach ist **und** sich das Heizungssteuergerät mit `470` gemeldet hat (maximal 8 s).
3. Dann sendet sie den Start (20× `0B0`, 50-ms-Takt). Ein zweites Paket folgt nach 2,5 s, ein drittes nach weiteren 6 s, solange `470` nicht „startet/läuft“ meldet.
4. Beim Start per Schlüssel blinken zuerst die Spiegelblinker, der Startbefehl folgt erst danach.

Getestet: Start bei schlafendem Bus und abgesperrtem Fahrzeug funktioniert, das Auto bleibt dabei dunkel.

## Selbst weiterforschen
Wie man solche Botschaften findet, steht in [selbst-sniffen.md](selbst-sniffen.md). Ergänzungen für andere Fahrzeuge sind willkommen (bitte Modell, Baujahr und Ausstattung angeben).
