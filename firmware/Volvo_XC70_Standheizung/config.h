#pragma once
// XC70 Standheizungs-Schalter: dauerhaft im Auto, schlaeft bei ruhendem Bus.
#define FW_VERSION "1.0.10"   // <- Versionsnummer (auch oben im Kopf der .ino anpassen)

// ---------- Hardware: ESP32 D1 Mini + SN65HVD230 (TWAI) ----------
#define PIN_CAN_TX   5    // -> CTX
#define PIN_CAN_RX   4    // -> CRX (weckt den ESP bei Busaktivitaet)
#define PIN_CAN_RS  -1    // optional: Rs (Pin 8) des SN65HVD230 -> Standby im Schlaf. -1 = nicht verdrahtet
#define PIN_VBAT    36    // ADC1, Spannungsteiler von OBD Pin 16 (nur aktiv, wenn im Web eingeschaltet)
#define PIN_LED      2    // Onboard-LED: leuchtet, solange WLAN an ist (-1 = aus)

// Spannungsteiler 100k (oben, an +12 V) / 22k (unten, an GND): Faktor (100+22)/22
#define VBAT_DIVIDER  (122.0f / 22.0f)

// ---------- CAN-Botschaften (alle 11 Bit, MS-CAN 125 kbit/s) ----------
#define ID_HEATER_CMD   0x0B0   // 00 00 03 00 00 00 02 00 = Start, Byte 3 = 02 = Stopp
#define ID_HEATER_STAT  0x470   // Byte 7: 08 aus, 09 startet, 0A/0D laeuft
#define ID_KEY          0x180   // Byte 2: 36 = Lampe ein-Impuls, 24 = aus-Impuls
#define ID_BLINK        0x06C   // Byte 4: E8 an, 88 aus, 08 Ruhewert

#define HEATER_REPEAT          20
#define HEATER_INTERVAL_MS     50
#define BUS_WAKE_TIMEOUT_MS    3000   // so lange warten, bis der geweckte Bus antwortet
#define HEATER_WAKE_SETTLE_MS  500
// Nach dem Aufwachen des Busses (z. B. durch die Schluesseltaste) braucht das Heizungs-Steuergeraet
// eine Weile. Gesendet wird erst, wenn der Bus mind. HEATER_READY_MIN_MS wach ist UND seit dem
// Aufwachen eine 470 von der Heizung kam (max. HEATER_READY_MAX_MS warten).
#define HEATER_READY_MIN_MS    2000
#define HEATER_READY_MAX_MS    8000
#define HEATER_READY_GAP_MS    300     // nach der ersten 470 noch kurz warten
// Kommt nach einem Start nicht innerhalb von START_RETRY_MS "startet/laeuft", wird einmal wiederholt
// Start wird immer mehrfach gesendet: 2. Paket nach START_REPEAT_MS (unabhaengig von 470, ausser die Heizung
// meldet schon "startet/laeuft"), 3. Paket nach weiteren START_RETRY_MS, falls immer noch keine Reaktion.
#define START_REPEAT_MS        2500
#define START_RETRY_MS         6000
#define START_RETRIES          2
#define BLINK_WAKE_SETTLE_MS   300
#define HEATER_OWN_CMD_MS      180000UL  // 3 min: eigener letzter Befehl zaehlt statt 470
#define LAMP_DOUBLE_MS         3000      // 2x Lampentaste in 3 s = umschalten
#define FEEDBACK_START_MS      20000     // so lange auf 470 = 09/0A/0D warten
#define FEEDBACK_STOP_MS       180000UL  // Stopp: Nachlauf kann dauern

// Quittung per Spiegelblinker
#define BLINK_START_N   4      // 4x kurz = Start
#define BLINK_START_ON  250
#define BLINK_START_OFF 250
#define BLINK_STOP_N    2      // 2x lang = Stopp
#define BLINK_STOP_ON   1200
#define BLINK_STOP_OFF  600
#define BLINK_REFUSE_N  6      // 6x ganz kurz = abgelehnt (Batterie zu schwach)
#define BLINK_REFUSE_ON 120
#define BLINK_REFUSE_OFF 120
#define BLINK_TAIL_88   15     // nach dem Blinken: 15x 88 (aus) ...
#define BLINK_TAIL_08   5      // ... und 5x 08 (Ruhewert)
#define BLINK_TAIL_TIMEOUT_MS 3000

// ---------- Schlaf / WLAN ----------
#define BUS_QUIET_MS        3000     // so lange kein Frame = Bus schlaeft
#define MIN_AWAKE_MS        2000     // nach dem Aufwachen mindestens so lange wach bleiben
#define WIFI_BOOT_MIN       5        // nach dem Einstecken/Neustart: WLAN 5 min an (bleibt an, solange jemand verbunden ist)
#define WIFI_AFTER_CMD_MIN  10       // nach jedem Heizungsbefehl (Schluessel/Web): WLAN 10 min an (zum Nachsehen im Log)
#define WIFI_CLIENT_KEEP_MIN 2       // solange ein Geraet mit dem AP verbunden ist: WLAN mind. 2 min weiter an
#define CPU_MHZ_WIFI        160      // CPU-Takt mit WLAN
#define CPU_MHZ_IDLE        80       // CPU-Takt ohne WLAN (spart ca. 10-20 mA, CAN laeuft weiter)
#define WIFI_WEB_KEEP_MIN   3        // jeder Seitenaufruf haelt das WLAN mind. 3 min an
#define WIFI_MAINT_MIN      30       // Knopf "Wartung": WLAN 30 min an
#define NOFRAME_WAKES_MAX   5        // so oft ohne echten Frame aufgewacht -> Stoerung, nur noch Timer-Wecken
#define NOFRAME_SLEEP_S     60

// ---------- Schutz ----------
#define UV_HOLD_MS          60000UL  // Unterspannung muss 60 s anstehen
#define UV_GRACE_MS         120000UL // erste 2 min nach eigenem Start ignorieren (Gluehstift)
#define UV_COOLDOWN_MS      600000UL // max. ein Unterspannungs-Stopp pro 10 min

// ---------- Standardwerte (im Web aenderbar) ----------
#define DEFAULT_AP_SSID     "XC70-Heizung"
#define DEFAULT_AP_PASS     "volvoxc70"   // min. 8 Zeichen. OEFFENTLICH BEKANNT: im Webfrontend aendern!
#define DEFAULT_MAX_RUN_MIN 40            // eigene Laufzeitbegrenzung, 0 = aus
#define DEFAULT_WIFI_BUS_MIN 0            // WLAN bei Busaktivitaet + Nachlauf (min), 0 = nie (Standard: das CEM weckt den Bus z. B. bei gesetztem Timer jede Minute)
#define DEFAULT_VMIN_START  11.8f
#define DEFAULT_VMIN_RUN    11.3f
