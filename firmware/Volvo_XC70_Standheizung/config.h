#pragma once
// Volvo XC70 parking heater switch: stays in the car permanently, sleeps while the bus is idle.
#define FW_VERSION "1.1.8"   // <- version number (also update the header of the .ino)

// ---------- Hardware: ESP32 D1 Mini + SN65HVD230 (TWAI) ----------
#define PIN_CAN_TX   5    // -> CTX
#define PIN_CAN_RX   4    // -> CRX (wakes the ESP on bus activity)
#define PIN_CAN_RS  -1    // optional: Rs (pin 8) of the SN65HVD230 -> standby while sleeping. -1 = not wired
#define PIN_VBAT    36    // ADC1, voltage divider from OBD pin 16 (only used if enabled in the web UI)
#define PIN_LED      2    // on-board LED: lit while Wi-Fi is on (-1 = off)

// Voltage divider 100k (top, to +12 V) / 22k (bottom, to GND): factor (100+22)/22
#define VBAT_DIVIDER  (122.0f / 22.0f)

// ---------- CAN messages (all 11 bit, MS-CAN 125 kbit/s) ----------
#define ID_HEATER_CMD   0x0B0   // 00 00 03 00 00 00 02 00 = start, byte 3 = 02 = stop
#define ID_HEATER_STAT  0x470   // byte 7 (low nibble): 8 off, 9 starting, A/D running
#define ID_KEY          0x180   // byte 2: 36 = lamp-on pulse, 24 = lamp-off pulse
#define ID_BLINK        0x06C   // byte 4: E8 on, 88 off, 08 idle value

#define HEATER_REPEAT          20
#define HEATER_INTERVAL_MS     50
#define BUS_WAKE_TIMEOUT_MS    3000   // how long to wait for the woken bus to answer
#define HEATER_WAKE_SETTLE_MS  500
// After the bus wakes up (e.g. by the key fob) the heater ECU needs a moment. We only send once the
// bus has been awake for at least HEATER_READY_MIN_MS AND a 470 from the heater has been seen since
// the wake-up (wait at most HEATER_READY_MAX_MS).
#define HEATER_READY_MIN_MS    2000
#define HEATER_READY_MAX_MS    8000    // (after a long standstill: HEATER_READY_LONG_MS + 2 s)
#define HEATER_READY_GAP_MS    300     // short pause after the first 470
// Start is always sent more than once: 2nd packet after START_REPEAT_MS (unless the heater already reports
// "starting/running"), 3rd packet after another START_RETRY_MS if there is still no reaction.
#define START_REPEAT_MS        2500
#define START_RETRY_MS         6000
#define START_RETRIES          2
#define BLINK_WAKE_SETTLE_MS   300
#define HEATER_OWN_CMD_MS      180000UL  // 3 min: our own last command wins over 470
// The bus also sleeps while the heater is running (observed: 470 = 0A, bus asleep). So the last 470
// received before the bus fell asleep stays valid for this long.
#define STAT470_VALID_MS       (6UL * 3600UL * 1000UL)
#define LAMP_DOUBLE_MS         3000      // lamp button 2x within 3 s = toggle
#define FEEDBACK_START_MS      20000     // how long to wait for 470 = 9/A/D
#define FEEDBACK_STOP_MS       180000UL  // stop: the after-run can take a while

// Acknowledgement via mirror indicators
#define BLINK_START_N   5      // 5x short = start (on time like the CEM when unlocking, ~0.4 s)
#define BLINK_START_ON  400
#define BLINK_START_OFF 350
#define BLINK_STOP_N    3      // 3x long = stop (on time like the CEM when locking, ~0.9 s)
#define BLINK_STOP_ON   900
#define BLINK_STOP_OFF  600
#define BLINK_REFUSE_N  6      // 6x very short = refused (battery too low)
#define BLINK_REFUSE_ON 120
#define BLINK_REFUSE_OFF 120
#define BLINK_TAIL_88   15     // after blinking: 15x 88 (off) ...
#define BLINK_TAIL_08   5      // ... and 5x 08 (idle value)
#define BLINK_TAIL_TIMEOUT_MS 3000

// ---------- Sleep / Wi-Fi ----------
#define BUS_QUIET_MS        3000     // no frame for this long = bus is asleep
#define MIN_AWAKE_MS        2000     // stay awake at least this long after waking up
#define WIFI_BOOT_MIN       5        // after plugging in / reboot: Wi-Fi on for 5 min (stays on while someone is connected)
#define WIFI_AFTER_CMD_MIN  10       // after every heater command (key/web): Wi-Fi on for 10 min (to check the log)
#define WIFI_CLIENT_KEEP_MIN 2       // while a device is connected to the AP: keep Wi-Fi on for at least 2 more min
#define CPU_MHZ_WIFI        160      // CPU clock with Wi-Fi
#define CPU_MHZ_IDLE        80       // CPU clock without Wi-Fi (saves approx. 10-20 mA, CAN keeps running)
#define WIFI_WEB_KEEP_MIN   3        // every page request keeps Wi-Fi on for at least 3 min
#define WIFI_MAINT_MIN      30       // button "keep Wi-Fi on": 30 min
#define NOFRAME_WAKES_MAX   20       // woke up this often without a real frame -> then sleep once by timer only (NOFRAME_SLEEP_S), then wake on CAN again
#define NOFRAME_SLEEP_S     15

// ---------- Protection ----------
#define UV_HOLD_MS          60000UL  // undervoltage must persist for 60 s
#define UV_GRACE_MS         120000UL // ignore the first 2 min after our own start (glow plug)
#define UV_COOLDOWN_MS      600000UL // at most one undervoltage stop per 10 min

// ---------- Defaults (can be changed in the web UI) ----------
#define DEFAULT_AP_SSID     "XC70-Heizung"
#define DEFAULT_AP_PASS     "volvoxc70"   // min. 8 characters. PUBLICLY KNOWN: change it in the web UI!
#define AWAKE_HEATER_MAX_MIN 90         // stay awake (no light sleep) at most this long after our start
#define DEFAULT_MAX_RUN_MIN 40            // run-time limit for our own starts, 0 = off
#define DEFAULT_WIFI_BUS_MIN 0            // Wi-Fi on bus activity + after-run (min), 0 = never (default: with a timer set, the CEM wakes the bus every minute)
#define DEFAULT_VMIN_START  11.8f
#define DEFAULT_VMIN_RUN    11.3f
#define DEFAULT_LANG        255           // 0 = German, 1 = English, 255 = not set yet (web UI uses the browser language)

// ---------- long-term log (flash) ----------
#define PLOG_FILE_MAX   (28 * 1024)  // log.txt is renamed to log1.txt at this size (so max. ~2 x 28 KB)
#define PLOG_FLUSH_MS   3000         // write queued log lines at most this often
#define PLOG_MIN_FREE   (20 * 1024)  // delete the oldest recordings if less is free
#define REC_KEEP        8            // keep at most this many recordings
#define REC_PRE_MS      60000UL      // recording starts at the bus wake-up, at most this long before the trigger
#define REC_POST_MS     60000UL      // ... and ends this long after the (last) trigger
#define REC_MAX_MS      180000UL     // at most this long after the first trigger
#define REC_MAX_LINES   500
#define EARLY_ABORT_MS  20000UL      // heater off again this soon after our start (without a stop) = start aborted
#define EARLY_RETRIES   4            // ... then start again this often, with growing pauses (EARLY_RETRY_PAUSES)
#define EARLY_RETRY_PAUSES {3000, 6000, 10000, 15000}
#define LONG_SLEEP_MS   (3UL * 3600000UL)   // bus asleep longer than this before the wake-up = "long standstill"
#define HEATER_READY_LONG_MS 8000           // after a long standstill: first start packet only after the bus has been awake this long
#define DEFAULT_DIAG    true          // diagnostic mode on by default (switch off on the web page once everything works)
