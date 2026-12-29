// HRV controller for Cooper&Hunter CH-HRV3.5KDC over Modbus RTU (RS485)
// Board: HKL-EA8 (ESP32 + LAN8720 Ethernet + PCF8574 relays + RS485 + IR), Arduino-ESP32 core 3.x / 4.0
// Libraries: PCF8574 (Renzo Mischianti), IRremoteESP8266 (2.9.0)
//
// Web UI: http://192.168.1.200/
//   Dashboard     - temperatures, power, fan speeds, status and error bits
//   Unit settings - bypass, defrost, CO2 setpoint (registers 2..7), Modbus address
//   Automation    - auto-restart after power loss, ByPass cond (free cooling by bypass, relay 1),
//                   fan rules by temperature, weekly timer
//   Split ACs     - air conditioners over IR (one relay each), in-app remote scan, off timer
//   Energy        - heat kept / lost, history charts, CSV, clear history
//   Heat pump     - placeholder until the WPM over Modbus (#10)
//   Basement      - basement vent on relay 8: drying / temperature by two RS485 T/RH sensors (#12)
//   Debug         - named board inputs X1..X8 and NTCs on ADC01/ADC02 (ADS1115): live values, charts, stats, change log
//   Advanced      - link settings, raw register access, log
//
// Link (see CH-HRV3.5KDC_modbus_investigation.md): slave 14, 4800 8N1, FC03 reads.
// Writes use FC06 by default (FC16 can be selected in Advanced).
//
// History is kept in LittleFS (partition "spiffs", default 4 MB layout gives ~1.4 MB):
//   /m/YYYYMMDD.bin  one record per minute, kept 7 days
//   /h/YYYYMM.bin    one record per hour,   kept 24 months
//   /d/YYYY.bin      one record per day,    kept 10 years
//   Debug: /dbm/YYYYMMDD.bin minutes (8 days), /dbh/YYYYMM.bin hours (3 months), /dbe/YYYYMM.bin input changes (1 month)
//   Basement vent: /bsm/YYYYMMDD.bin 5-minute records (31 days), /bsd/YYYY.bin days (10 years)
//   stoGuard() (hourly) applies the retention and frees space when less than 80 KB is left

#include <Arduino.h>
#include <ETH.h>
#include <WebServer.h>
#include <Wire.h>
#include <PCF8574.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <time.h>
#include <math.h>
#include <stdarg.h>
#include <vector>
#include <unistd.h>   // truncate()
#include <algorithm>
#include <functional>
#include <IRremoteESP8266.h>
#include <IRrecv.h>
#include <IRsend.h>
#include <IRac.h>
#include <IRutils.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <MD5Builder.h>
#include "page_gz.h"   // page.h gzip-compressed by tools/gzip_page.py (saves ~70 KB of flash)

// ============================================================ hardware
#define ETH_ADDR       0
#define ETH_POWER_PIN -1
#define ETH_MDC_PIN   23
#define ETH_MDIO_PIN  18
#define ETH_TYPE      ETH_PHY_LAN8720
#define ETH_CLK_MODE  ETH_CLOCK_GPIO17_OUT

IPAddress local_IP(192, 168, 1, 200);
IPAddress gateway (192, 168, 1, 1);
IPAddress subnet  (255, 255, 255, 0);
IPAddress dns1    (192, 168, 1, 1);
IPAddress dns2    (8, 8, 8, 8);

#define SDA_PIN 4
#define SCL_PIN 5
PCF8574 relays(0x24, SDA_PIN, SCL_PIN);
bool relayState[8] = {false};
// Relays on this board are active-low (checked on the unit: LOW = relay on, LED lit).
// The PCF8574 powers up with all pins HIGH, so the relays stay off through boot.
#define RELAY_ON  LOW
#define RELAY_OFF HIGH

#define RS485_RX 14
#define RS485_TX 13
#define RS485_DE -1   // GPIO for manual DE/RE, -1 = auto-direction transceiver

#define IR_TX_PIN 32  // board IR sender (vendor demo 09_IR_SendDemo)
#define IR_RX_PIN 33  // board IR receiver (vendor demo 12.IR_receive_code)

// Debug inputs (vendor schematic HKL-EA8-V3.0.02): optocoupler inputs X1..X8 on a second PCF8574
// (P0..P7, pin low while the contact is closed), analog inputs on an ADS1115: ADC01 terminal = AIN2 (0-5 V),
// ADC02 terminal = AIN3 (4-20 mA input, 200 ohm to GND on the board). Both on the I2C bus SDA 4 / SCL 5.
const uint8_t DBG_IN_ADDR = 0x26, DBG_ADC_ADDR = 0x48;

const char *TZ_INFO = "EET-2EEST,M3.5.0/3,M10.5.0/4";   // Europe/Kyiv
const char *NTP1 = "pool.ntp.org";
const char *NTP2 = "time.google.com";
const char *NTP3 = "162.159.200.1";    // time.cloudflare.com by IP: works without DNS

// ============================================================ registers
enum {
  R_RELOAD = 0, R_HEATCON = 1,   // automatic reloading, heater connection (not in the manual's map; read every 30 s)
  R_BYP_X = 2, R_BYP_Y = 3, R_DEF_INT = 4, R_DEF_OUT = 5, R_DEF_DUR = 6, R_CO2 = 7,
  R_ADDR = 8, R_POWER = 9, R_SUP = 10, R_EXH = 11, R_RA = 12, R_OA = 13, R_SA = 14,
  R_FR = 15, R_EXTIN = 16, R_CO2SIG = 17, R_STATUS = 18, R_HEATER = 19, R_ERR = 20,
  R_MODEL = 21, R_DEFMODE = 22
};
// R12..R15 temperatures, raw value = °C + 40:
//   RA return air (from the rooms), OA exhaust air (out to outdoors), SA supply air (into the rooms),
//   FR fresh air (intake from outdoors) - FR is the outdoor temperature
const int TEMP_OFS = 40;
const int REG_FIRST = 2, REG_LAST = 22, NREG = 23;
const int REG_BLOCK_LAST = 21;   // unit answers at most 20 registers per FC03 request (count 21 times out)
const uint16_t SPEED_CODE[11] = {0, 2, 3, 5, 8, 9, 10, 11, 12, 13, 14};  // index = speed level

const uint8_t ST_FIRE = 1, ST_BYPASS_ON = 2, ST_BYPASS_OFF = 4, ST_DEFROST = 8;
const uint16_t ERR_OUT = 4, ERR_DEF = 8, ERR_ROOM = 16, ERR_EEPROM = 32;

// ============================================================ types (declared before any function)
const uint32_t CFG_MAGIC = 0x48525632;
const int MAX_RULES = 8;

struct Rule {            // a field set to NAN means "any"
  uint8_t en;
  float outMin, outMax;  // outMin <= outdoor < outMax
  float roomMin, roomMax;
  uint8_t cmp;           // 0 any, 1 outdoor cooler than room by >= d, 2 outdoor warmer than room
  float d;
  uint8_t sup, exh;      // speed levels 0..10
};

struct Period { uint8_t en; uint16_t on, off; uint8_t sp; };  // minutes of the day; sp is unused (speed comes from the Dashboard)

struct Config {
  uint32_t magic;
  uint8_t addr; uint32_t baud; uint8_t fmt; uint16_t pollSec, timeoutMs; uint8_t unused1, writeFc;  // unused1 was tempDiv, kept so saved settings stay valid
  uint8_t autoRestart; uint16_t restoreDelay;
  uint8_t rulesOn; float hyst; uint16_t holdMin; uint8_t fallback; uint8_t nRules; Rule rules[MAX_RULES];
  uint8_t timerOn; uint16_t revertMin; Period tmr[7][2];
  float heatPrice, elPrice; uint16_t flow[11], fanW[11];
};

struct Desired { uint8_t valid, on, sup, exh; };

// ByPass cond (free cooling): relay 1 drives the unit's manual-bypass dry contact (SW4-2 = ON).
// Stored under its own NVS key "ac", so adding it did not change the Config layout.
const uint32_t AC_MAGIC = 0x41433031;   // "AC01"
struct AcCfg {
  uint32_t magic;
  uint8_t on, hrs;           // enabled; only between from and to
  int8_t tgt, d, hyst;       // desired room °C, outdoor cooler than room by >= d °C, hysteresis °C (integers)
  uint16_t hold, from, to;   // min hold time (min); allowed hours, minutes of the day (from > to runs past midnight)
};

// Split ACs over IR. Each AC has its own IR LED wired through one board relay.
// One NVS key per AC ("spl0".."spl7"), so saving one AC writes only its own ~640 bytes.
// Recorded commands are raw timings (uint16 µs, mark/space) in LittleFS: /ir/<ac>_<cmd>.bin
const uint32_t SPL_MAGIC = 0x53504C31;   // "SPL1"
const int SPL_MAX = 8, SPL_MAX_CMD = 12, SPL_STR = 48;   // one AC per relay; names up to 47 bytes (UTF-8)
struct SplitSt { uint8_t on, mode, temp, fan, swing; };  // mode 0 auto 1 cool 2 heat 3 dry 4 fan (= stdAc::opmode_t); fan 0 auto .. 5 max (= stdAc::fanspeed_t)
struct SplitUnit {
  uint32_t magic;
  uint8_t relay;                 // 1..8, 0 = slot not used
  uint8_t kind;                  // 0 IR not set up, 1 protocol (commands built by the library), 2 recorded commands
  int16_t proto, model;          // decode_type_t and model, kind 1
  int8_t offCmd; uint8_t nCmd;   // recorded command the off timer sends (-1 none); number of recorded commands
  char name[SPL_STR];
  char cmd[SPL_MAX_CMD][SPL_STR];
  SplitSt st;                    // last state sent, kind 1
};
struct SplitRun { uint32_t txMs, offAtMs, dirtyMs; int8_t last; bool tx, offSet, dirty; };   // runtime only, not stored
struct ScanRes { bool known = false; int16_t proto = -1, model = -1; uint16_t bits = 0; String desc; std::vector<uint16_t> raw; };

// Telegram bot. Own NVS key "tg", so cfg is untouched. The token never leaves the controller (GET shows it masked).
const uint32_t TG_MAGIC = 0x54473032;   // "TG02" (10 chats); "TG01" had 3 and is migrated on load
const uint32_t TG_MAGIC1 = 0x54473031;
const int TG_CHATS = 10, TG_TOK = 64, TG_NAME = 48, TG_QN = 16;   // queue fits one message to every chat plus replies
template <int N> struct TgCfgT {
  uint32_t magic;
  uint8_t on, poll;                // enabled; getUpdates interval (s)
  char tok[TG_TOK];
  int64_t chat[N];                 // allowed chat IDs (negative for groups), 0 = empty slot
  char name[N][TG_NAME];           // used in replies and log lines (UTF-8)
  uint8_t evLink, evBoot, evSens, evWall, evFrost, evHot, evByp, evSpl;   // notifications on/off
  uint8_t sensMin, rate;           // sensor error after N min; the same event at most once per N min (0 = no limit)
  int8_t frostT, hotT;             // SA below / RA above, °C
  uint8_t repOn; uint16_t repAt;   // daily summary; minutes of the day
};
typedef TgCfgT<TG_CHATS> TgCfg;
typedef TgCfgT<3> TgCfg1;          // layout of "TG01", only read for the migration
// Outgoing request. kind 0 sendMessage, 1 editMessageText (msgId), 2 answerCallbackQuery (cbId, text = toast),
// 3 setMyCommands (text = JSON body). kb = inline keyboard rows (JSON array), empty for none.
struct TgMsg { int64_t chat; int32_t msgId; uint8_t kind; String text, kb, cbId; bool html = false; uint32_t dueMs = 0; };   // html: parse_mode HTML; dueMs: not before (millis, 0 = now)
struct TgPend { int8_t ac; SplitSt st; };   // split AC remote being edited in a chat (kind 1), sent with [Send]
// Notification extras, own NVS key "tn" so the "tg" blob stays as it is. al / rp: bit i = chat slot i gets
// the alerts / the daily summary. No "tn" key yet (older firmware): every chat gets both.
const uint32_t TN_MAGIC = 0x544E3031;   // "TN01"
struct TnCfg { uint32_t magic; uint16_t al, rp; uint8_t evFilt, evHealth; uint16_t filtH; };
// Bot language per Telegram user (from.id), NVS key "tglang": the users who chose Ukrainian; everyone else gets English
const uint32_t TGL_MAGIC = 0x54474C31;   // "TGL1"
const int TGL_N = 16;
struct TgLang { uint32_t magic; int64_t uk[TGL_N]; };   // 0 = empty slot
// Filter hours: minutes the unit ran since the last filter change, NVS key "filt"
const uint32_t FILT_MAGIC = 0x46494C31;   // "FIL1"
struct FiltCnt { uint32_t magic; uint32_t runMin, resetT; };   // resetT = time of the last reset, 0 = unknown
// Alert keys: rate limit and "was sent" state for each (a recovery line only follows a sent alert)
// Boost / Away. Settings: NVS key "pr". Running mode and the state to go back to: key "prs" (written on start / end),
// so a Boost interrupted by a restart still goes back.
const uint32_t PR_MAGIC = 0x50523031;    // "PR01"
struct PrCfg { uint32_t magic; uint8_t bs, be, bm, as, ae; };   // boost speeds and minutes, away speeds
// Web login (HTTP digest), NVS key "auth". The password is kept in clear because digest needs it; it never leaves the controller.
const uint32_t AUTH_MAGIC = 0x41555431;   // "AUT1"
struct AuthCfg { uint32_t magic; uint8_t on; char user[24]; char pass[32]; };
const uint32_t PRS_MAGIC = 0x50525331;   // "PRS1"
struct PrRun { uint32_t magic; uint8_t m, pOn, pS, pE; uint32_t endT; };   // m 0 none, 1 boost, 2 away; endT 0 = unknown
enum TnKey { TN_LINK, TN_SENS, TN_WALL, TN_FROST, TN_HOT, TN_BYP, TN_HEALTH, TN_STO, TN_BSRH, TN_BSCOLD, TN_BSLIM, TN_BSSEN,
             TN_HPFLT, TN_HPPRES, TN_HPLOCK, TN_HPCYC, TN_HPLINK, TN_HP2FLT, TN_HP2PRES, TN_HP2LOCK, TN_HP2CYC, TN_HP2LINK, TN_N };

enum MbErr { MB_OK, MB_TIMEOUT, MB_CRC, MB_EXCEPTION, MB_BAD };

// History records. Temperatures are x10 °C, NOVAL = no value.
const int16_t NOVAL = INT16_MIN;
struct __attribute__((packed)) MinRec  { uint32_t t; int16_t room, out, exh, sup; uint16_t kept, lost, fan; uint8_t flags, spd; }; // kept/lost 0.1 Wh, fan 0.01 Wh
struct __attribute__((packed)) HourRec { uint32_t t; int16_t room, out, exh, sup; uint16_t kept, lost, fan, n; };              // Wh, Wh, 0.1 Wh, minutes
struct __attribute__((packed)) DayRec  { uint32_t t; int16_t room, out, exh, sup; uint32_t kept, lost, fan; uint16_t n; };      // Wh, Wh, 0.1 Wh, minutes

struct Sample { uint32_t t; float room, out, exh, sup, w, kept, lost, fan; };  // room = RA, out = FR (outdoor), exh = OA (exhaust), sup = SA; w = minutes, energy in Wh

struct Agg {
  double room = 0, out = 0, exh = 0, sup = 0, w = 0, exhW = 0, supW = 0, kept = 0, lost = 0, fan = 0;
  void add(const Sample &s) {
    if (s.w <= 0) return;
    room += s.room * s.w; out += s.out * s.w;
    if (!isnan(s.sup)) { sup += s.sup * s.w; supW += s.w; }
    if (!isnan(s.exh)) { exh += s.exh * s.w; exhW += s.w; }
    w += s.w; kept += s.kept; lost += s.lost; fan += s.fan;
  }
  Sample get(uint32_t t) const {
    Sample s = {t, NAN, NAN, NAN, NAN, 0, (float)kept, (float)lost, (float)fan};
    if (w > 0) { s.room = room / w; s.out = out / w; s.w = w; }
    if (supW > 0) s.sup = sup / supW;
    if (exhW > 0) s.exh = exh / exhW;
    return s;
  }
};

struct MinAcc { uint32_t t; double room, out, exh, sup, kept, lost, fan; uint16_t n, exhN; uint8_t flags, spd; };

struct Live { float kept, lost, fan, cool; bool heating; };   // cool = free cooling while the bypass is open, W

// Old heat pump debug settings (NVS key "hp"), only read once to migrate them to the Debug channels
const uint32_t HP_MAGIC = 0x48503031;   // "HP01"
struct HpCfg {
  uint32_t magic;
  uint8_t ch, inv1, inv2;      // ADS1115 input 2 (ADC01) or 3 (ADC02); X1/X2 ON while the contact is open
  float vs, rl, r25, beta, ofs; // NTC supply V, resistor input->GND ohm, NTC ohm at 25 °C, Beta K, correction °C
};

// Debug channels: one per hardware source, index = source: 0..7 = X1..X8 (input PCF8574), 8 = ADC01 (AIN2), 9 = ADC02 (AIN3).
// Own NVS key "dbg". Names up to 15 characters (UTF-8, so up to 31 bytes).
const uint32_t DBG_MAGIC = 0x44424731;   // "DBG1"
const int DBG_NSRC = 10, DBG_NAME = 32, DBG_NAME_CH = 15;
struct DbgCh {
  uint8_t used, inv;           // channel exists; digital: ON while the contact is open
  char name[DBG_NAME];
  float vs, rl, r25, beta, ofs; // NTC: supply V, resistor input->GND ohm, NTC ohm at 25 °C, Beta K, correction °C
};
struct DbgCfg { uint32_t magic; DbgCh ch[DBG_NSRC]; };
// History, laid out by hardware source (not by channel), so renaming or re-adding a channel keeps it:
// /dbm/YYYYMMDD.bin minutes (8 days), /dbh/YYYYMM.bin hours (3 months), /dbe/YYYYMM.bin input changes (1 month, 500 a day)
struct __attribute__((packed)) DbgMin  { uint32_t t; int16_t tavg[2], tmax[2]; uint8_t xs[8], xn[8]; };       // 28 B: °C x10 per ADC; s ON scaled to a minute; starts
struct __attribute__((packed)) DbgHour { uint32_t t; int16_t tavg[2], tmax[2]; uint16_t xs[8], xn[8], n; };   // 46 B: n = minutes recorded
struct __attribute__((packed)) DbgEv   { uint32_t t; uint8_t in, st; };                                         // 6 B: in 1..8 = X1..X8
static_assert(sizeof(DbgMin) == 28 && sizeof(DbgHour) == 46 && sizeof(DbgEv) == 6, "debug record layout is stored in files");
struct DbgAcc { uint32_t t, ms, xms[8]; double tsum[2]; uint16_t tn[2]; float tmax[2]; uint8_t xn[8]; };        // minute being built
struct DbgSlot { uint32_t m, xs[8], xn[8], tn[2]; int32_t ts[2]; int16_t tmax[2]; };                             // one chart slot
struct DbgAn { float v, ohm, t; const char *err; uint8_t pga; };                                                 // live NTC reading
typedef std::function<void(const DbgMin &)> DbgMinCb;
typedef std::function<void(const DbgHour &)> DbgHourCb;

// Basement vent (#12): a fan (and damper) on board relay 8, independent of the HRV. Two RS485 T/RH sensors
// (XY-MD02 / SHT20 type) on the HRV bus, same baud rate, own addresses. Own NVS key "bs", so cfg is untouched.
const uint32_t BS_MAGIC = 0x42533031;    // "BS01"
const int BS_RELAY = 7;                   // board relay 8
struct BsCfg {
  uint32_t magic;
  uint8_t on, mode, hrs;                  // enabled; 0 auto, 1 off by hand; only between from and to
  uint8_t aIn, aOut, fc; uint16_t reg;    // sensor addresses, read function (3 / 4), register of T (RH follows)
  uint8_t dry, temp;                      // goals: drying, keeping the temperature range
  uint8_t rhTgt, rhHyst;                  // basement RH above rhTgt %, stop at rhTgt - rhHyst
  float dAH, dHyst;                       // outdoor AH at least dAH g/m³ below the basement; hysteresis g/m³
  int8_t tLo, tHi, dT, tHyst, toMin;      // basement range °C; outdoor cooler / warmer by dT; hysteresis; outdoor min °C
  uint16_t hold, maxDay, runMin, from, to; // min on / off time (min); max run per day (min, 0 none); Run for N min; allowed hours
};
// Basement alerts (Telegram), own NVS key "bsn": RH above rhMax % for rhH hours, basement below coldT °C,
// fan stopped by its daily limit, a sensor not answering for tg.sensMin minutes
const uint32_t BSN_MAGIC = 0x42534E31;   // "BSN1"
struct BsTn { uint32_t magic; uint8_t evRh, rhMax, rhH, evCold; int8_t coldT; uint8_t evLim, evSen; };
struct BsSen { float t, rh; uint8_t fails; uint32_t okMs, okCnt, errCnt; String err; };   // live sensor reading
const uint32_t BSD_MAGIC = 0x42534431;   // "BSD1": fan run time of the day, NVS key "bsday"
struct BsDayCnt { uint32_t magic, day, sec; };
// History: /bsm/YYYYMMDD.bin one record per 5 minutes (31 days), /bsd/YYYY.bin one per day (10 years). °C / % x10.
// In = basement, out = outdoor. run = seconds the fan ran in the slot; st = state at the end of the slot.
struct __attribute__((packed)) BsRec { uint32_t t; int16_t ti, hi, to, ho; uint16_t run; uint8_t st; };              // 15 B
struct __attribute__((packed)) BsDay { uint32_t t; int16_t ti, hi, to, ho, hMin, hMax; uint16_t run, n; };          // 20 B: run min, n slots
static_assert(sizeof(BsRec) == 15 && sizeof(BsDay) == 20, "basement record layout is stored in files");
struct BsAcc { uint32_t t, ms, runMs; double s[4]; uint16_t n[4]; uint8_t st; };   // slot being built
typedef std::function<void(const BsRec &)> BsRecCb;

// Heat pump manager (#10): Dimplex WPM (Carel pCO2, software H) on the HRV RS485 bus, same baud rate, own address.
// Read-only so far. Own NVS key "wpm". Register / coil numbers are the ones in docs/WPM_modbus.md; ofs is added to get
// the address on the wire (0 or -1, settled at commissioning). ts: temperatures int16 x0.1 (0) or x1 (1).
// flow = heating water flow m³/h (0 = no heat estimate), kw = compressor electric power kW (both for the ≈ estimates).
const uint32_t WPM_MAGIC = 0x57504D32;   // "WPM2" (WPM1 had no flow / kw)
const int WPM_NR = 240, WPM_NC = 128;    // registers 0..239 and coils 0..127 are kept
// ds: settings with decimals (hysteresis R22) stored x10 (1) or whole (0); added later, an older blob without it gets 1
// name: shown in the UI, logs, alerts and the bot (House HP / Garage HP by default); added with the second heat pump
struct WpmCfg { uint32_t magic; uint8_t on, addr, fc; int8_t ofs; uint8_t ts, blk, poll; float flow, kw; uint8_t ds; char name[16]; };   // blk = max registers per request, poll s
struct WpmCfgV2 { uint32_t magic; uint8_t on, addr, fc; int8_t ofs; uint8_t ts, blk, poll; float flow, kw; uint8_t ds; };   // blob before the name
// Hot water block of the WPM (time function 7, registers 193..207) saved before "Stop hot water", written back on Resume.
// Own NVS key "wpmdhw".
const uint32_t WPD_MAGIC = 0x57504431;   // "WPD1"
struct WpmDhwSave { uint32_t magic; uint8_t valid; uint16_t v[15]; };
// Writable settings (FC06): kind 0 = value as is, 1 = parallel shift (raw = value + 19), 2 = decimal (x10 if wpm.ds)
struct WpmSet { const char *k, *name; uint8_t reg; float lo, hi; uint8_t kind; };
// Heat pump alerts (Telegram), own NVS key "hpn": fault, pressure protection (status 12-14), lock (status 10; the
// utility lock only with evEvu), more than cycN compressor starts within an hour, WPM link lost / restored
const uint32_t HPN_MAGIC = 0x48504E31;   // "HPN1"
struct HpTn { uint32_t magic; uint8_t evFlt, evPres, evLock, evEvu, evCyc, cycN, evLink; };
// History on the "wpm" partition (own LittleFS): /m/YYYYMMDD.bin minutes (8 days), /h/YYYYMM.bin hours (12 months),
// /d/YYYY.bin days (5 years), /e/YYYYMM.bin state changes (3 months, at most 200 a day). Recorded while the WPM
// answers and the time is valid. tp = outdoor, flow, return, return setpoint, hot water, brine out (°C x10, NOVAL);
// comp = s compressor on, heat / dhw = s of it for heating / hot water, lock = s locked or with a fault, wh = ≈ heat.
const int WPM_NT = 6;
const uint8_t WPM_TREG[WPM_NT] = {27, 31, 29, 28, 30, 41};
struct __attribute__((packed)) WpmMin  { uint32_t t; int16_t tp[WPM_NT]; uint8_t st, comp, starts, heat, dhw, lock; uint16_t wh; };   // 24 B, wh 0.1 Wh
struct __attribute__((packed)) WpmHour { uint32_t t; int16_t tp[WPM_NT]; uint16_t comp, heat, dhw, lock; uint8_t starts, n; uint16_t wh; };   // 28 B, wh Wh, n minutes
// Day: oMin / oMax from the hour averages; lock in minutes; maxH = most starts in one hour; el = ≈ compressor energy;
// hrs = run hour counters R64, R66, R68, R69 at the end of the day (0xFFFF = not known), n = minutes recorded
struct __attribute__((packed)) WpmDay  { uint32_t t; int16_t tp[WPM_NT], oMin, oMax; uint32_t comp, heat, dhw; uint16_t lock, starts;
                                          uint8_t maxH, res; uint32_t wh, el; uint16_t hrs[4], n; };                                 // 56 B
struct __attribute__((packed)) WpmEv   { uint32_t t; uint8_t st, flt, lock, res; };   // 8 B; st 255 = link lost
static_assert(sizeof(WpmMin) == 24 && sizeof(WpmHour) == 28 && sizeof(WpmDay) == 56 && sizeof(WpmEv) == 8, "heat pump record layout is stored in files");
struct WpmAcc { uint32_t t; float ts[WPM_NT]; uint16_t tn[WPM_NT]; float comp, heat, dhw, lock; double wh; uint8_t starts, st; };   // minute being built
typedef std::function<void(const WpmMin &)> WpmMinCb;
typedef std::function<void(const WpmHour &)> WpmHourCb;
typedef std::function<void(const WpmDay &)> WpmDayCb;
struct WpmRange { uint8_t coil; uint16_t lo, hi; uint8_t slow; };   // slow: every 5 min instead of every poll
struct MbSnap { uint32_t ok, fail, errMs; String err, tx, rx; };  // Modbus counters, kept around reads of other slaves
// Two heat pump managers (House HP = 0, Garage HP = 1), each with all its state here. The heat pump code works on the
// current one, wpmI: the old global names (wpm, wpmR, wpmLink, ...) are macros for wpmP[wpmI] fields (see below).
// Entry points select the pump: the poll / minute loops go over both, web handlers take hp=0|1 (WpmUse), the bot
// screens and buttons carry the index. NVS keys: "wpm" / "wpmdhw" (House), "wpm2" / "wpmdhw2" (Garage). History
// folders on the wpm partition: /m /h /d /e (House) and /2m /2h /2d /2e (Garage).
const int WPM_N = 2;
struct WpmState {
  WpmCfg cfg; WpmDhwSave dhw;
  uint16_t R[WPM_NR]; bool ROk[WPM_NR], RAbs[WPM_NR];   // value, read in the last cycle, answers "not there"
  uint8_t C[WPM_NC]; bool COk[WPM_NC], CAbs[WPM_NC];
  bool link; uint8_t fails; uint16_t timeoutLog;         // timeoutLog: bit per range, block timeout logged
  uint32_t pollMs, slowMs, okMs, okCnt, errCnt, errMs;
  String err;
  WpmAcc acc; WpmMin buf[5]; int bufN;
  uint32_t sampleMs, lastHour, lastDay, evDay, tdMs;
  int evN, compPrev, evSt, evFlt, evLock;
  bool histInit;
  WpmDay td; bool tdOk;                                  // today, cached for a minute
  int32_t hrsD[4], hrsM[4];                              // run hours today / this month (-1 = not known), same cache
  uint32_t starts[24]; int startN;                       // millis of the last compressor starts (ring), for short-cycling
  uint32_t lostMs, lockMs;
  int ntFlt, ntLock, ntPres;                             // last state the alerts saw (-1 = not yet)
};
struct WpmUse { uint8_t o; WpmUse(int i) : o(0) { extern uint8_t wpmI; o = wpmI; wpmI = i; } ~WpmUse() { extern uint8_t wpmI; wpmI = o; } };   // select a pump for a scope

// Storage guard: one entry per history folder on the main file system. keep = days (0 = no retention), kind = file name
// YYYYMMDD (0), YYYYMM (1), YYYY (2); prio = order of deletion on low space (0 first), -1 = never deleted by the guard.
struct HistDir { const char *dir, *what; uint16_t keep; uint8_t kind; int8_t prio; };
// One history file system: the main LittleFS ("spiffs" partition) or the heat pump one ("wpm" partition, #10).
// Free space is cached for a minute (usedBytes() walks the file system); guard* = last thing the storage guard deleted.
struct HistFs {
  fs::LittleFSFS *fs; const char *name, *base; const HistDir *dirs; uint8_t nDirs; int8_t prioMax;
  bool ok; size_t freeB; uint32_t freeMs, stopLogMs, guardMs; String guardTxt; bool full;
};

typedef std::function<void(const Sample &)> SampleCb;
typedef std::function<void(const uint8_t *)> RecCb;

// ============================================================ globals
WebServer server(80);
Preferences prefs;
AuthCfg auth;
uint32_t authFailMs[10];        // times of the last wrong logins (ring)
uint8_t authFailN = 0;
uint32_t authLockMs = 0;        // logins refused until then (0 = not locked)
const char AUTH_REALM[] = "HRV controller";
const int BOOT_BTN = 0;         // BOOT button (GPIO0, free: the Ethernet clock is on GPIO17). Held 10 s = web login off
uint32_t bootDownMs = 0;        // BOOT pressed since (0 = released)
String serLine;                 // USB serial command being typed
Config cfg;
Desired des = {0, 0, 5, 5};
bool desDirty = false; uint32_t desDirtyMs = 0;

uint16_t regs[NREG]; bool regOk[NREG];
uint8_t regFails[NREG]; uint32_t regSkipUntil[NREG];
uint32_t lastSlowMs = 0;                               // single-register mode: last read of the settings registers
bool linkOk = false, hadFailure = true, singleMode = false, pollNow = true;
uint32_t lastPollMs = 0, lastOkMs = 0; int failStreak = 0;

uint8_t mbEx = 0; bool echoSeen = false;
uint32_t mbOkCnt = 0, mbFailCnt = 0, mbLastErrMs = 0;
String mbLastErr = "-", mbTxHex, mbRxHex;

uint32_t ownWriteMs = 0, manualMs = 0;
bool restorePending = false; uint32_t restoreAtMs = 0; uint32_t lastRestore = 0;

const int RULE_UNSET = -2;
int activeRule = RULE_UNSET; uint32_t ruleSwitchMs = 0;
int lastTimerKey = -1;
String timerLast;   // last timer action, shown in the UI

const int AC_RELAY = 0;                      // board relay 1
AcCfg ac;
uint8_t acSt = 0;                            // 0 off, 1 waiting, 2 cooling, 3 blocked
String acWhy = "disabled", acWhyU = "вимкнено";   // reason in English (web, log) and Ukrainian (bot)
bool acManOff = false, acTurnedOn = false;   // unit switched off by hand; ByPass cond switched the unit on
uint32_t acSinceMs = 0, acSwitchMs = 0;      // last relay change (for the UI / for the hold time)

IRac irac(IR_TX_PIN);
IRsend irsend(IR_TX_PIN);
IRrecv irrecv(IR_RX_PIN, 1024, 50, true);   // big buffer and 50 ms gap: AC frames are long
decode_results irRes;
SplitUnit spl[SPL_MAX];
SplitRun splRun[SPL_MAX];
uint8_t splFb = 0;   // bit i = AC slot i has compressor feedback on input X<relay> (NVS key "splfb")
uint8_t scanSt = 0;                          // 0 idle, 1 listening, 2 got a signal, 3 nothing received
uint32_t scanMs = 0;
const uint32_t SCAN_MS = 15000;
ScanRes scanRes;
const char *SPL_MODE[] = {"auto", "cool", "heat", "dry", "fan"};
const char *SPL_FAN[] = {"auto", "min", "low", "medium", "high", "max"};
const char *SPL_MODE_UK[] = {"авто", "охолодження", "обігрів", "осушення", "вентилятор"};
const char *SPL_FAN_UK[] = {"авто", "мін", "низька", "середня", "висока", "макс"};

TgCfg tg;
NetworkClientSecure tgTls;
HTTPClient tgHttp;
uint8_t tgSt = 0;                            // 0 disabled, 1 not set up (no token), 2 working, 3 error (backing off)
String tgErr;
uint32_t tgOkMs = 0, tgErrMs = 0, tgUpdMs = 0, tgSent = 0, tgNextMs = 0, tgPollMs = 0, tgBackoff = 0;
bool tgFresh = true, tgHeapLogged = false;   // tgFresh: after boot / token change, skip what was sent while not listening
int64_t tgOffset = 0;
TgMsg tgQ[TG_QN]; int tgQHead = 0, tgQLen = 0;
int64_t tgRejId = 0; String tgRejName; uint32_t tgRejMs = 0;   // last chat that wrote but is not allowed (RAM only)
bool tgCmdsDue = true;                       // register the command list (Menu button) after boot / token change
uint32_t tgActiveMs = 0;                     // last update received: poll every second for a minute after it
TgPend tgPend[TG_CHATS];
TgLang tgl;                                  // users who chose Ukrainian (NVS key "tglang")
int64_t tgUid = 0;                           // Telegram user whose command / button is being handled

// Bot texts in two languages. trUk is set only while the bot handles a command or a button of a user who chose
// Ukrainian; everything else (web, log, alerts, reports) gets English. Shared functions pick their text with L().
bool trUk = false;
const char *Lc(const char *en, const char *uk) { return trUk ? uk : en; }
String L(const char *en, const char *uk) { return String(trUk ? uk : en); }

TnCfg tn;
FiltCnt filt;
PrCfg pr;
PrRun prs;
uint32_t prEndMs = 0;                        // Boost end by millis (used while the time is not synced)
uint32_t repDay = 0;                         // day (local midnight) of the last daily summary, NVS key "trep"
uint32_t tnLastMs[TN_N]; bool tnOpen[TN_N];  // last alert sent per key; alert sent and not yet cleared
String tnBuf; uint32_t tnBufMs = 0;          // lines of the alert message being collected (sent after 3 s of quiet)
bool tnBootDue = true;                       // "controller restarted" not queued yet
uint32_t tnSensBadMs = 0, tnLinkLostMs = 0, tnFiltMs = 0, tnMinMs = 0;
DbgCfg dbg;
const char *DBG_SRC[DBG_NSRC] = {"X1", "X2", "X3", "X4", "X5", "X6", "X7", "X8", "ADC01", "ADC02"};
bool dbgInOk = false, dbgAdcOk = true, dbgConv = false, dbgAdcRetry = false;   // input states valid; ADS1115 answers; conversion running
uint8_t dbgX[8] = {0}, dbgPend[8] = {0}, dbgInFails = 0, dbgAdcFails = 0;
uint8_t dbgAdcCh = 1;                                // analog channel of the conversion (0 = ADC01 / AIN2, 1 = ADC02 / AIN3)
uint32_t dbgChgMs[8] = {0}, dbgInMs = 0, dbgAdcMs = 0, dbgConvMs = 0;
DbgAn dbgAn[2] = {{NAN, NAN, NAN, "not read yet", 1}, {NAN, NAN, NAN, "not read yet", 1}};
DbgAcc dbgAcc = {};
DbgMin dbgBuf[5]; int dbgBufN = 0;
uint32_t dbgLastHour = 0, dbgEvDay = 0; int dbgEvN = 0; bool dbgHistInit = false;
const float ADS_FS[6] = {6.144f, 4.096f, 2.048f, 1.024f, 0.512f, 0.256f};   // ADS1115 PGA full scale, V
const int DBG_EV_MAX = 200, DBG_EV_DAY = 500;     // changes sent to the chart; changes stored per day

const HistDir HIST_DIRS[] = {
  {"/m", "HRV minutes", 7, 0, 2}, {"/h", "HRV hours", 730, 1, 5}, {"/d", "HRV days", 3650, 2, -1},
  {"/dbm", "Debug minutes", 8, 0, 0}, {"/dbh", "Debug hours", 92, 1, 4}, {"/dbe", "Debug changes", 31, 1, 3},
  {"/bsm", "Basement 5 min", 31, 0, 1}, {"/bsd", "Basement days", 3650, 2, -1},
  {"/ir", "IR commands", 0, 0, -1},
};
const int HIST_PRIO_MAX = 5;
const uint32_t STO_LOW = 80 * 1024, STO_STOP = 16 * 1024;   // guard deletes below STO_LOW free; nothing is written below STO_STOP
uint32_t stoHour = 0;
// Heat pump history on its own partition: minutes go first on low space, then the change log, then hours; days never
// Per pump; with both pumps read, minutes are kept 4 days and hours 6 months so both fit (wpmDirsUpdate)
HistDir WPM_DIRS[8] = {
  {"/m", "", 8, 0, 0}, {"/e", "", 92, 1, 1}, {"/h", "", 366, 1, 2}, {"/d", "", 1827, 2, -1},
  {"/2m", "", 8, 0, 0}, {"/2e", "", 92, 1, 1}, {"/2h", "", 366, 1, 2}, {"/2d", "", 1827, 2, -1},
};
char wpmDirWhat[8][28];
fs::LittleFSFS wpmLfs;
HistFs FM = {&LittleFS, "main", "/littlefs", HIST_DIRS, sizeof HIST_DIRS / sizeof *HIST_DIRS, HIST_PRIO_MAX, false, 0, 0, 0, 0, "", false};
HistFs FW = {&wpmLfs, "wpm", "/wpmfs", WPM_DIRS, 8, 2, false, 0, 0, 0, 0, "", false};

BsCfg bs;
BsSen bsIn = {NAN, NAN, 0, 0, 0, 0, "not read yet"}, bsOut = {NAN, NAN, 0, 0, 0, 0, "not read yet"};
BsDayCnt bsDay;
BsTn bsn;
uint8_t bsSt = 0;                            // 0 disabled, 1 off by hand, 2 waiting, 3 drying, 4 cooling, 5 warming, 6 blocked, 7 manual run
String bsWhy = "disabled", bsWhyU = "вимкнено";   // like acWhy / acWhyU
uint32_t bsReadMs = 0, bsTickMs = 0, bsSinceMs = 0, bsSwitchMs = 0, bsRunEndMs = 0, bsDaySavedSec = 0;
bool bsRun = false;                          // Run for N min (RAM only)
BsAcc bsAcc = {};
BsRec bsBuf[4]; int bsBufN = 0;
uint32_t bsLastDay = 0; bool bsHistInit = false;
const char *BS_ST[] = {"disabled", "off", "waiting", "drying", "cooling", "warming", "blocked", "manual run"};
const char *BS_ST_UK[] = {"вимкнено", "вимк", "очікує", "осушує", "охолоджує", "прогріває", "заблоковано", "ручний запуск"};

WpmState wpmP[WPM_N];
uint8_t wpmI = 0;                                    // the pump the heat pump code works on now
#define wpm (wpmP[wpmI].cfg)
#define wpmDhw (wpmP[wpmI].dhw)
#define wpmR (wpmP[wpmI].R)
#define wpmROk (wpmP[wpmI].ROk)
#define wpmRAbs (wpmP[wpmI].RAbs)
#define wpmC (wpmP[wpmI].C)
#define wpmCOk (wpmP[wpmI].COk)
#define wpmCAbs (wpmP[wpmI].CAbs)
#define wpmLink (wpmP[wpmI].link)
#define wpmFails (wpmP[wpmI].fails)
#define wpmTimeoutLog (wpmP[wpmI].timeoutLog)
#define wpmPollMs (wpmP[wpmI].pollMs)
#define wpmSlowMs (wpmP[wpmI].slowMs)
#define wpmOkMs (wpmP[wpmI].okMs)
#define wpmOkCnt (wpmP[wpmI].okCnt)
#define wpmErrCnt (wpmP[wpmI].errCnt)
#define wpmErrMs (wpmP[wpmI].errMs)
#define wpmErr (wpmP[wpmI].err)
#define wpmAcc (wpmP[wpmI].acc)
#define wpmBuf (wpmP[wpmI].buf)
#define wpmBufN (wpmP[wpmI].bufN)
#define wpmSampleMs (wpmP[wpmI].sampleMs)
#define wpmLastHour (wpmP[wpmI].lastHour)
#define wpmLastDay (wpmP[wpmI].lastDay)
#define wpmEvDay (wpmP[wpmI].evDay)
#define wpmTdMs (wpmP[wpmI].tdMs)
#define wpmEvN (wpmP[wpmI].evN)
#define wpmCompPrev (wpmP[wpmI].compPrev)
#define wpmEvSt (wpmP[wpmI].evSt)
#define wpmEvFlt (wpmP[wpmI].evFlt)
#define wpmEvLock (wpmP[wpmI].evLock)
#define wpmHistInit (wpmP[wpmI].histInit)
#define wpmTd (wpmP[wpmI].td)
#define wpmTdOk (wpmP[wpmI].tdOk)
#define wpmHrsD (wpmP[wpmI].hrsD)
#define wpmHrsM (wpmP[wpmI].hrsM)
#define wpmStarts (wpmP[wpmI].starts)
#define wpmStartN (wpmP[wpmI].startN)
#define wpmLostMs (wpmP[wpmI].lostMs)
#define wpmLockMs (wpmP[wpmI].lockMs)
#define wpmNtFlt (wpmP[wpmI].ntFlt)
#define wpmNtLock (wpmP[wpmI].ntLock)
#define wpmNtPres (wpmP[wpmI].ntPres)
#define WTN(k) ((TnKey)((k) + wpmI * (TN_HPLINK - TN_HPFLT + 1)))   // the current pump's alert key
const uint8_t WPM_HREG[4] = {64, 66, 68, 69};
HpTn hpn;                                            // alert switches, the same for both heat pumps
const char *WPM_DIRN[WPM_N][4] = {{"/m", "/h", "/d", "/e"}, {"/2m", "/2h", "/2d", "/2e"}};
// Order matters: days / hours before the mode that uses them
const WpmSet WPM_SETS[] = {
  {"party", "party hours", 135, 0, 72, 0}, {"vac", "vacation days", 136, 0, 150, 0}, {"mode", "operating mode", 134, 0, 4, 0},
  {"shift", "parallel shift", 129, -19, 19, 1}, {"fix", "fixed setpoint", 130, 18, 60, 0}, {"end", "heating curve end point", 142, 20, 70, 0},
  {"hyst", "heating hysteresis", 22, 0.5f, 5.0f, 2}, {"dhwT", "hot water target", 149, 20, 85, 0}, {"dhwH", "hot water hysteresis", 131, 2, 15, 0},
};
const char *WPM_MODE[] = {"summer", "auto", "vacation", "party", "2nd heat generator", "cooling"};
// Bot texts (#16: every bot text in both languages)
const char *WPM_MODE_TG[] = {"Summer", "Auto", "Vacation", "Party", "2nd heat generator", "Cooling"};
const char *WPM_MODE_UK[] = {"Літо", "Авто", "Відпустка", "Вечірка", "2-й генератор тепла", "Охолодження"};
const char *WPM_ST_UK[] = {"вимкнено", "ТН на опалення", "ТН на опалення", "ТН на басейн", "ТН на гарячу воду", "опалення + 2-й генератор тепла",
  "басейн + 2-й генератор тепла", "гаряча вода + 2-й генератор тепла", "попередній запуск первинного насоса", "промивання опалення", "блокування",
  "нижня межа роботи", "межа низького тиску", "вимкнення за низьким тиском", "захист від високого тиску", "блокування частоти вмикань",
  "мінімальний час простою", "навантаження мережі", "контроль протоку", "2-й генератор тепла", "низький тиск розсолу", "ТН на відтаванні",
  "верхня межа роботи", "зовнішнє блокування", "режим охолодження", "захист від замерзання", "обмеження протоку", "контроль точки роси",
  "точка роси", "пасивне охолодження"};
const char *WPM_LOCK_UK[] = {"немає", "зовнішня температура", "бівалентне альтернативне", "бівалентне регенеративне", "зворотна лінія",
  "гаряча вода", "перевірка системи", "блокування енергокомпанії (EVU)"};
const char *WPM_FLT_UK[] = {"немає", nullptr, nullptr, "навантаження компресора", "кодування", "низький тиск", "антифриз",
  "датчик зовнішньої температури", "датчик зворотної лінії", "датчик гарячої води", "датчик захисту від замерзання", "датчик 2-го контуру опалення",
  "датчик захисту від заморожування", "низький тиск розсолу", "захист двигуна первинного насоса", "протік", "гаряча вода", "високий тиск",
  nullptr, "термостат гарячого газу", "межа роботи охолодження", nullptr, nullptr, "різниця температур"};
// Probe first (status + fault): if it does not answer, the rest of the cycle is skipped
const WpmRange WPM_RANGES[] = {
  {0, 13, 14, 0}, {0, 27, 43, 0}, {0, 94, 94, 0}, {1, 56, 99, 0}, {1, 125, 126, 0},
  {0, 19, 22, 1}, {0, 64, 71, 1}, {0, 129, 160, 1}, {0, 228, 236, 1},
};
const int WPM_NRANGE = sizeof WPM_RANGES / sizeof WPM_RANGES[0];
const char *WPM_ST[] = {"off", "HP on heating", "HP on heating", "HP on pool", "HP on hot water", "heating + 2nd heat generator",
  "pool + 2nd heat generator", "hot water + 2nd heat generator", "primary pump pre-run", "heating flush", "lock",
  "lower operating limit", "low pressure limit", "low pressure shutdown", "high pressure protection", "switching cycle lock",
  "minimum off time", "grid load", "flow monitoring", "2nd heat generator", "brine low pressure", "HP on defrost",
  "upper operating limit", "external lock", "cooling mode", "frost protection cold", "flow limit", "dew point monitor",
  "dew point", "passive cooling"};
const char *WPM_LOCK[] = {"none", "outdoor temperature", "bivalent alternative", "bivalent regenerative", "return",
  "hot water", "system check", "utility lock (EVU)"};
const char *WPM_FLT[] = {"none", nullptr, nullptr, "compressor load", "coding", "low pressure", "antifreeze",
  "outdoor sensor", "return sensor", "hot water sensor", "frost protection sensor", "2nd heating circuit sensor",
  "freeze protection sensor", "brine low pressure", "primary motor protection", "flow", "hot water", "high pressure",
  nullptr, "hot gas thermostat", "cooling operating limit", nullptr, nullptr, "temperature difference"};

bool fsOk = false;
MinAcc macc = {};
MinRec minBuf[16]; int minBufN = 0;
uint32_t lastHourDone = 0, lastDayDone = 0; bool histInit = false;
uint32_t lastEnergyMs = 0;
Live live = {0, 0, 0, 0, false};
bool timeWasValid = false;

const int LOG_N = 60;
String logLines[LOG_N]; int logHead = 0, logCount = 0;

const uint32_t FMT_CFG[] = {SERIAL_8N1, SERIAL_8E1, SERIAL_8O1, SERIAL_8N2};
const char *FMT_NAME[] = {"8N1", "8E1", "8O1", "8N2"};
const char *MB_ERR_NAME[] = {"ok", "timeout", "bad CRC", "exception", "unexpected reply"};

// ============================================================ small helpers
bool timeValid() { return time(nullptr) > 1700000000; }
uint32_t nowT() { return (uint32_t)time(nullptr); }

void addLog(const char *fmt, ...) {
  char msg[200], line[240];
  va_list ap; va_start(ap, fmt); vsnprintf(msg, sizeof msg, fmt, ap); va_end(ap);
  if (timeValid()) {
    time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
    snprintf(line, sizeof line, "%02d.%02d %02d:%02d:%02d  %s", tm.tm_mday, tm.tm_mon + 1, tm.tm_hour, tm.tm_min, tm.tm_sec, msg);
  } else {
    snprintf(line, sizeof line, "+%lus  %s", (unsigned long)(millis() / 1000), msg);
  }
  Serial.println(line);
  logLines[logHead] = line;
  logHead = (logHead + 1) % LOG_N;
  if (logCount < LOG_N) logCount++;
}

String hexStr(const uint8_t *b, int n) {
  String s; char t[4];
  for (int i = 0; i < n && i < 64; i++) { snprintf(t, sizeof t, "%02X ", b[i]); s += t; }
  if (n > 64) s += "...";
  return s;
}

String jsonEsc(const String &s) {
  String o; o.reserve(s.length() + 8);
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c >= 32) o += c;
  }
  return o;
}

void jNum(String &j, float v, int dec) { if (isnan(v)) j += "null"; else j += String(v, dec); }

int levelOf(uint16_t code) { for (int i = 0; i < 11; i++) if (SPEED_CODE[i] == code) return i; return -1; }

int16_t toI16(float v) { return isnan(v) ? NOVAL : (int16_t)lroundf(v * 10); }
float fromI16(int16_t v) { return v == NOVAL ? NAN : v / 10.0f; }

float parseF(const String &s) { String t = s; t.trim(); return t.length() ? t.toFloat() : NAN; }

int splitCsv(const String &s, String *out, int maxn) {   // keeps empty fields
  int n = 0, p = 0;
  while (n < maxn) {
    int q = s.indexOf(',', p);
    if (q < 0) { out[n++] = s.substring(p); break; }
    out[n++] = s.substring(p, q);
    p = q + 1;
  }
  return n;
}

// ---- local calendar helpers
uint32_t mkLocal(struct tm &tm) { tm.tm_isdst = -1; return (uint32_t)mktime(&tm); }
uint32_t dayStartOf(uint32_t t) { time_t x = t; struct tm tm; localtime_r(&x, &tm); tm.tm_hour = tm.tm_min = tm.tm_sec = 0; return mkLocal(tm); }
uint32_t nextDay(uint32_t d) { return dayStartOf(d + 26 * 3600); }
uint32_t prevDay(uint32_t d) { return dayStartOf(d - 3600); }
uint32_t monthStartOf(uint32_t t) { time_t x = t; struct tm tm; localtime_r(&x, &tm); tm.tm_mday = 1; tm.tm_hour = tm.tm_min = tm.tm_sec = 0; return mkLocal(tm); }
uint32_t nextMonth(uint32_t m) { return monthStartOf(m + 32 * 86400UL); }
uint32_t prevMonth(uint32_t m) { return monthStartOf(m - 3600); }
uint32_t yearStartOf(uint32_t t) { time_t x = t; struct tm tm; localtime_r(&x, &tm); tm.tm_mon = 0; tm.tm_mday = 1; tm.tm_hour = tm.tm_min = tm.tm_sec = 0; return mkLocal(tm); }
uint32_t nextYear(uint32_t y) { return yearStartOf(y + 370 * 86400UL); }
void localTm(uint32_t t, struct tm &tm) { time_t x = t; localtime_r(&x, &tm); }

// ============================================================ config
void setDefaults() {
  memset(&cfg, 0, sizeof cfg);
  cfg.magic = CFG_MAGIC;
  cfg.addr = 14; cfg.baud = 4800; cfg.fmt = 0; cfg.pollSec = 2; cfg.timeoutMs = 300; cfg.unused1 = 0; cfg.writeFc = 6;
  cfg.autoRestart = 1; cfg.restoreDelay = 10;
  cfg.rulesOn = 0; cfg.hyst = 1; cfg.holdMin = 5; cfg.fallback = 0;
  const Rule def[] = {
    {1, NAN, -15, NAN, NAN, 0, 3, 2, 3},
    {1, NAN, -5,  NAN, NAN, 0, 3, 3, 4},
    {1, NAN, NAN, 25,  NAN, 1, 3, 8, 8},
    {1, NAN, NAN, 24,  NAN, 2, 0, 2, 2},
    {1, NAN, NAN, NAN, NAN, 0, 3, 5, 5},
  };
  cfg.nRules = 5;
  memcpy(cfg.rules, def, sizeof def);
  cfg.timerOn = 0; cfg.revertMin = 0;
  for (int d = 0; d < 7; d++) {
    if (d < 5) { cfg.tmr[d][0] = {1, 390, 540, 5}; cfg.tmr[d][1] = {1, 1020, 1380, 5}; }
    else       { cfg.tmr[d][0] = {1, 480, 1410, 5}; cfg.tmr[d][1] = {0, 0, 0, 3}; }
  }
  cfg.heatPrice = 4.32f; cfg.elPrice = 4.32f;
  const uint16_t fw[11] = {0, 8, 11, 15, 20, 27, 36, 48, 63, 85, 112};
  for (int i = 0; i < 11; i++) { cfg.flow[i] = 35 * i; cfg.fanW[i] = fw[i]; }
}

void loadConfig() {
  prefs.begin("hrv", false);
  if (prefs.getBytesLength("cfg") == sizeof cfg) {
    prefs.getBytes("cfg", &cfg, sizeof cfg);
    if (cfg.magic != CFG_MAGIC) setDefaults();
  } else {
    setDefaults();
  }
  if (prefs.getBytesLength("des") == sizeof des) prefs.getBytes("des", &des, sizeof des);
  if (prefs.getBytesLength("ac") == sizeof ac) prefs.getBytes("ac", &ac, sizeof ac);
  if (ac.magic != AC_MAGIC) ac = {AC_MAGIC, 0, 0, 23, 2, 1, 5, 1320, 480};
  size_t tgLen = prefs.getBytesLength("tg");
  if (tgLen == sizeof tg) prefs.getBytes("tg", &tg, sizeof tg);
  else if (tgLen == sizeof(TgCfg1)) tgMigrate1();
  if (tg.magic != TG_MAGIC) tgDefaults();
  if (prefs.getBytesLength("tn") == sizeof tn) prefs.getBytes("tn", &tn, sizeof tn);
  if (tn.magic != TN_MAGIC) tn = {TN_MAGIC, 0x3FF, 0x3FF, 1, 1, 2000};
  if (prefs.getBytesLength("tglang") == sizeof tgl) prefs.getBytes("tglang", &tgl, sizeof tgl);
  if (tgl.magic != TGL_MAGIC) { memset(&tgl, 0, sizeof tgl); tgl.magic = TGL_MAGIC; }
  if (prefs.getBytesLength("filt") == sizeof filt) prefs.getBytes("filt", &filt, sizeof filt);
  if (filt.magic != FILT_MAGIC) filt = {FILT_MAGIC, 0, 0};
  if (prefs.getBytesLength("pr") == sizeof pr) prefs.getBytes("pr", &pr, sizeof pr);
  if (pr.magic != PR_MAGIC) pr = {PR_MAGIC, 10, 10, 30, 2, 2};
  if (prefs.getBytesLength("auth") == sizeof auth) prefs.getBytes("auth", &auth, sizeof auth);
  if (auth.magic != AUTH_MAGIC) { memset(&auth, 0, sizeof auth); auth.magic = AUTH_MAGIC; strlcpy(auth.user, "admin", sizeof auth.user); }
  auth.user[sizeof auth.user - 1] = 0; auth.pass[sizeof auth.pass - 1] = 0;
  if (!auth.pass[0]) auth.on = 0;
  if (prefs.getBytesLength("prs") == sizeof prs) prefs.getBytes("prs", &prs, sizeof prs);
  if (prs.magic != PRS_MAGIC || prs.m > 2) prs = {PRS_MAGIC, 0, 0, 5, 5, 0};
  // Boost running at the restart: wait up to 5 min for NTP to know the end; without a stored end, go back at once
  if (prs.m == 1) prEndMs = prs.endT ? 300000UL : 0;
  repDay = prefs.getULong("trep", 0);
  if (prefs.getBytesLength("dbg") == sizeof dbg) prefs.getBytes("dbg", &dbg, sizeof dbg);
  if (dbg.magic != DBG_MAGIC) dbgMigrate();
  if (prefs.getBytesLength("bs") == sizeof bs) prefs.getBytes("bs", &bs, sizeof bs);
  if (bs.magic != BS_MAGIC) bsDefaults();
  if (prefs.getBytesLength("bsday") == sizeof bsDay) prefs.getBytes("bsday", &bsDay, sizeof bsDay);
  if (bsDay.magic != BSD_MAGIC) bsDay = {BSD_MAGIC, 0, 0};
  bsDaySavedSec = bsDay.sec;
  if (prefs.getBytesLength("bsn") == sizeof bsn) prefs.getBytes("bsn", &bsn, sizeof bsn);
  if (bsn.magic != BSN_MAGIC) bsn = {BSN_MAGIC, 1, 75, 6, 1, 5, 1, 1};
  for (wpmI = 0; wpmI < WPM_N; wpmI++) {
    const char *key = wpmI ? "wpm2" : "wpm", *dkey = wpmI ? "wpmdhw2" : "wpmdhw";
    size_t wl = prefs.getBytesLength(key);
    memset(&wpm, 0, sizeof wpm);
    if (wl == sizeof wpm) prefs.getBytes(key, &wpm, sizeof wpm);
    else if (wl == sizeof(WpmCfgV2)) prefs.getBytes(key, &wpm, wl);                                  // saved before the name
    else if (wl == offsetof(WpmCfgV2, ds)) { prefs.getBytes(key, &wpm, wl); wpm.ds = 1; }           // saved before ds existed
    if (wpm.magic != WPM_MAGIC) wpm = {WPM_MAGIC, 0, (uint8_t)(wpmI ? 5 : 1), 3, 0, 0, 20, 10, 0.0f, 3.0f, 1, ""};
    wpm.name[sizeof wpm.name - 1] = 0;
    if (!wpm.name[0]) strlcpy(wpm.name, wpmI ? "Garage HP" : "House HP", sizeof wpm.name);
    if (prefs.getBytesLength(dkey) == sizeof wpmDhw) prefs.getBytes(dkey, &wpmDhw, sizeof wpmDhw);
    if (wpmDhw.magic != WPD_MAGIC) { memset(&wpmDhw, 0, sizeof wpmDhw); wpmDhw.magic = WPD_MAGIC; }
    wpmErr = "not read yet"; wpmCompPrev = wpmEvSt = wpmEvFlt = wpmEvLock = -1; wpmNtFlt = wpmNtLock = wpmNtPres = -1;
  }
  wpmI = 0;
  wpmDirsUpdate();
  if (prefs.getBytesLength("hpn") == sizeof hpn) prefs.getBytes("hpn", &hpn, sizeof hpn);
  if (hpn.magic != HPN_MAGIC) hpn = {HPN_MAGIC, 1, 1, 1, 0, 1, 4, 1};
}

void bsDefaults() {
  memset(&bs, 0, sizeof bs);
  bs.magic = BS_MAGIC;
  bs.aIn = 1; bs.aOut = 2; bs.fc = 4; bs.reg = 1;
  bs.dry = 1; bs.temp = 1; bs.rhTgt = 60; bs.rhHyst = 5; bs.dAH = 1.0f; bs.dHyst = 0.5f;
  bs.tLo = 10; bs.tHi = 18; bs.dT = 3; bs.tHyst = 1; bs.toMin = -10;
  bs.hold = 10; bs.maxDay = 0; bs.runMin = 60; bs.from = 480; bs.to = 1320;
}

// First boot with the Debug tab: the heat pump debug settings ("hp", or its defaults) become channels
// X1 "LP switch", X2 "Compressor" and the NTC "Compressor temp"; then the "hp" key is removed.
void dbgMigrate() {
  HpCfg h = {HP_MAGIC, 3, 0, 0, 5.0f, 200.0f, 10000.0f, 3950.0f, 0.0f};
  if (prefs.getBytesLength("hp") == sizeof h) { HpCfg o; prefs.getBytes("hp", &o, sizeof o); if (o.magic == HP_MAGIC) h = o; }
  memset(&dbg, 0, sizeof dbg);
  dbg.magic = DBG_MAGIC;
  DbgCh &x1 = dbg.ch[0], &x2 = dbg.ch[1], &a = dbg.ch[h.ch == 2 ? 8 : 9];
  x1.used = 1; x1.inv = h.inv1; strlcpy(x1.name, "LP switch", DBG_NAME);
  x2.used = 1; x2.inv = h.inv2; strlcpy(x2.name, "Compressor", DBG_NAME);
  a.used = 1; strlcpy(a.name, "Compressor temp", DBG_NAME);
  a.vs = h.vs; a.rl = h.rl; a.r25 = h.r25; a.beta = h.beta; a.ofs = h.ofs;
  saveDbg();
  prefs.remove("hp");
  addLog("Debug: heat pump inputs moved to Debug channels (X1, X2, %s)", h.ch == 2 ? "ADC01" : "ADC02");
}

// "TG01" (3 chats) -> "TG02" (10 chats): same fields, longer chat lists
void tgMigrate1() {
  TgCfg1 o;
  prefs.getBytes("tg", &o, sizeof o);
  if (o.magic != TG_MAGIC1) return;
  memset(&tg, 0, sizeof tg);
  tg.magic = TG_MAGIC; tg.on = o.on; tg.poll = o.poll;
  memcpy(tg.tok, o.tok, sizeof tg.tok);
  for (int i = 0; i < 3; i++) { tg.chat[i] = o.chat[i]; memcpy(tg.name[i], o.name[i], TG_NAME); }
  tg.evLink = o.evLink; tg.evBoot = o.evBoot; tg.evSens = o.evSens; tg.evWall = o.evWall;
  tg.evFrost = o.evFrost; tg.evHot = o.evHot; tg.evByp = o.evByp; tg.evSpl = o.evSpl;
  tg.sensMin = o.sensMin; tg.rate = o.rate; tg.frostT = o.frostT; tg.hotT = o.hotT;
  tg.repOn = o.repOn; tg.repAt = o.repAt;
  saveTg();
}

void tgDefaults() {
  memset(&tg, 0, sizeof tg);
  tg.magic = TG_MAGIC; tg.poll = 5;
  tg.evLink = tg.evBoot = tg.evSens = tg.evFrost = tg.evByp = tg.evSpl = 1;
  tg.sensMin = 10; tg.rate = 30; tg.frostT = 5; tg.hotT = 28;
  tg.repOn = 1; tg.repAt = 1260;
}

void saveConfig() { prefs.putBytes("cfg", &cfg, sizeof cfg); }
void saveAc() { prefs.putBytes("ac", &ac, sizeof ac); }
void saveTg() { prefs.putBytes("tg", &tg, sizeof tg); }
void saveTn() { prefs.putBytes("tn", &tn, sizeof tn); }
void saveTgl() { prefs.putBytes("tglang", &tgl, sizeof tgl); }
void saveFilt() { prefs.putBytes("filt", &filt, sizeof filt); }
void savePr() { prefs.putBytes("pr", &pr, sizeof pr); }
void saveAuth() { prefs.putBytes("auth", &auth, sizeof auth); }
void savePrs() { prefs.putBytes("prs", &prs, sizeof prs); }
void saveDbg() { prefs.putBytes("dbg", &dbg, sizeof dbg); }
void saveBs() { prefs.putBytes("bs", &bs, sizeof bs); }
void saveBsn() { prefs.putBytes("bsn", &bsn, sizeof bsn); }
void saveWpm() { prefs.putBytes(wpmI ? "wpm2" : "wpm", &wpm, sizeof wpm); }
void saveHpn() { prefs.putBytes("hpn", &hpn, sizeof hpn); }
void saveWpmDhw() { prefs.putBytes(wpmI ? "wpmdhw2" : "wpmdhw", &wpmDhw, sizeof wpmDhw); }
// History folder names ("House HP minutes") and retention: shorter while both pumps are read, so both fit
void wpmDirsUpdate() {
  bool both = wpmP[0].cfg.on && wpmP[1].cfg.on;
  const char *W[4] = {"minutes", "changes", "hours", "days"};
  for (int k = 0; k < 8; k++) {
    snprintf(wpmDirWhat[k], sizeof wpmDirWhat[k], "%s %s", wpmP[k / 4].cfg.name, W[k % 4]);
    WPM_DIRS[k].what = wpmDirWhat[k];
    if (k % 4 == 0) WPM_DIRS[k].keep = both ? 4 : 8;
    if (k % 4 == 2) WPM_DIRS[k].keep = both ? 183 : 366;
  }
}
void saveBsDay() { prefs.putBytes("bsday", &bsDay, sizeof bsDay); bsDaySavedSec = bsDay.sec; }

void saveDesiredIfDirty() {
  if (desDirty && millis() - desDirtyMs > 30000) {
    prefs.putBytes("des", &des, sizeof des);
    desDirty = false;
  }
}

// ============================================================ Modbus RTU master
uint16_t crc16(const uint8_t *d, int len) {
  uint16_t crc = 0xFFFF;
  for (int p = 0; p < len; p++) {
    crc ^= d[p];
    for (int i = 0; i < 8; i++) crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
  }
  return crc;
}

uint32_t gapMs() { uint32_t t = (uint32_t)(3.5 * 11 * 1000.0 / cfg.baud) + 2; return t < 4 ? 4 : t; }
// Bus silence before a request to another slave than the last one. The WPM (Carel pCO2) ignores most requests that
// follow the HRV's traffic after only the 3.5-character gap (measured: 25 of 30 failed, 5 of 30 after its own traffic).
const uint32_t MB_SWITCH_GAP_MS = 100;
uint32_t mbBusMs = 0;      // end of the last transaction
uint8_t mbLastSlave = 0;

void uartApply() {
  Serial1.end();
  delay(5);
  Serial1.setRxBufferSize(512);
  Serial1.begin(cfg.baud, FMT_CFG[cfg.fmt], RS485_RX, RS485_TX);
  delay(5);
  while (Serial1.available()) Serial1.read();
}

// req must have room for 2 CRC bytes after len. Handles transceivers that echo the request.
MbErr mbTransact(uint8_t *req, int len, uint8_t *rx, int rxMax, int expectLen, int &n) {
  uint16_t c = crc16(req, len);
  req[len++] = c & 0xFF; req[len++] = c >> 8;
  const bool sameAsReq = (expectLen == len);   // FC06 reply is identical to the request

  uint32_t need = req[0] != mbLastSlave ? MB_SWITCH_GAP_MS : 0, quiet = millis() - mbBusMs;
  delay(max(gapMs(), quiet < need ? need - quiet : 0));
  while (Serial1.available()) Serial1.read();
  if (RS485_DE >= 0) digitalWrite(RS485_DE, HIGH);
  Serial1.write(req, len);
  Serial1.flush();
  if (RS485_DE >= 0) digitalWrite(RS485_DE, LOW);

  n = 0;
  uint32_t start = millis(), last = start, gap = gapMs();
  while (millis() - start < cfg.timeoutMs) {
    while (Serial1.available() && n < rxMax) { rx[n++] = Serial1.read(); last = millis(); }
    if (n > 0) {
      bool echo = n >= len && memcmp(rx, req, len) == 0 && (!sameAsReq || echoSeen || n > len);
      int m = n - (echo ? len : 0);          // reply bytes received so far
      uint32_t quiet = millis() - last;
      if (m >= expectLen && quiet >= gap) break;                       // complete reply
      if (m == 5 && (rx[n - 4] & 0x80) && quiet >= gap) break;         // exception reply
      if (m > 0 && quiet >= 60) break;                                 // incomplete reply, unit went silent
    }
    delay(1);
  }
  if (n >= len && memcmp(rx, req, len) == 0) {
    if (!sameAsReq || n >= 2 * len) { memmove(rx, rx + len, n - len); n -= len; echoSeen = true; }
    else if (echoSeen) n = 0;    // only our echo came back
  }
  mbBusMs = millis(); mbLastSlave = req[0];
  mbTxHex = hexStr(req, len);
  mbRxHex = hexStr(rx, n);

  MbErr e;
  if (n == 0) e = MB_TIMEOUT;
  else if (n < 4 || crc16(rx, n - 2) != (uint16_t)(rx[n - 2] | (rx[n - 1] << 8))) e = MB_CRC;
  else if (rx[0] != req[0]) e = MB_BAD;
  else if (rx[1] == (req[1] | 0x80) && n == 5) { e = MB_EXCEPTION; mbEx = rx[2]; }
  else if (rx[1] == req[1] && n == expectLen) e = MB_OK;
  else e = MB_BAD;

  if (e == MB_OK) mbOkCnt++;
  else {
    mbFailCnt++;
    mbLastErr = (e == MB_EXCEPTION) ? String("exception ") + mbEx : String(MB_ERR_NAME[e]);
    mbLastErrMs = millis();
  }
  return e;
}

MbErr mbReadAt(uint8_t addr, uint8_t fc, uint16_t reg, uint16_t qty, uint16_t *out) {
  uint8_t req[10] = {addr, fc, (uint8_t)(reg >> 8), (uint8_t)reg, (uint8_t)(qty >> 8), (uint8_t)qty};
  uint8_t rx[300]; int n;
  MbErr e = mbTransact(req, 6, rx, sizeof rx, 5 + 2 * qty, n);
  if (e == MB_OK) {
    if (rx[2] != 2 * qty) return MB_BAD;
    for (int i = 0; i < qty; i++) out[i] = (rx[3 + 2 * i] << 8) | rx[4 + 2 * i];
  }
  return e;
}

MbErr mbRead(uint8_t fc, uint16_t reg, uint16_t qty, uint16_t *out) { return mbReadAt(cfg.addr, fc, reg, qty, out); }

// FC01 coils / FC02 discrete inputs, out[i] = 0 or 1
MbErr mbReadBitsAt(uint8_t addr, uint8_t fc, uint16_t reg, uint16_t qty, uint8_t *out) {
  if (qty < 1 || qty > 256) return MB_BAD;
  const int nb = (qty + 7) / 8;
  uint8_t req[10] = {addr, fc, (uint8_t)(reg >> 8), (uint8_t)reg, (uint8_t)(qty >> 8), (uint8_t)qty};
  uint8_t rx[64]; int n;
  MbErr e = mbTransact(req, 6, rx, sizeof rx, 5 + nb, n);
  if (e == MB_OK) {
    if (rx[2] != nb) return MB_BAD;
    for (int i = 0; i < qty; i++) out[i] = (rx[3 + i / 8] >> (i % 8)) & 1;
  }
  return e;
}

MbErr mbWriteSingleAt(uint8_t addr, uint16_t reg, uint16_t val) {      // FC06
  uint8_t req[10] = {addr, 6, (uint8_t)(reg >> 8), (uint8_t)reg, (uint8_t)(val >> 8), (uint8_t)val};
  uint8_t rx[64]; int n;
  MbErr e = mbTransact(req, 6, rx, sizeof rx, 8, n);
  if (e == MB_OK && memcmp(rx + 2, req + 2, 4) != 0) return MB_BAD;
  return e;
}
MbErr mbWriteSingle(uint16_t reg, uint16_t val) { return mbWriteSingleAt(cfg.addr, reg, val); }

MbErr mbWriteCoilAt(uint8_t addr, uint16_t reg, bool on) {            // FC05
  uint8_t req[10] = {addr, 5, (uint8_t)(reg >> 8), (uint8_t)reg, (uint8_t)(on ? 0xFF : 0), 0};
  uint8_t rx[64]; int n;
  MbErr e = mbTransact(req, 6, rx, sizeof rx, 8, n);
  if (e == MB_OK && memcmp(rx + 2, req + 2, 4) != 0) return MB_BAD;
  return e;
}

MbErr mbWriteMultiAt(uint8_t addr, uint16_t reg, uint16_t qty, const uint16_t *vals) {   // FC16
  if (qty < 1 || qty > 30) return MB_BAD;
  uint8_t req[80] = {addr, 16, (uint8_t)(reg >> 8), (uint8_t)reg, (uint8_t)(qty >> 8), (uint8_t)qty, (uint8_t)(2 * qty)};
  for (int i = 0; i < qty; i++) { req[7 + 2 * i] = vals[i] >> 8; req[8 + 2 * i] = vals[i] & 0xFF; }
  uint8_t rx[64]; int n;
  return mbTransact(req, 7 + 2 * qty, rx, sizeof rx, 8, n);
}
MbErr mbWriteMulti(uint16_t reg, uint16_t qty, const uint16_t *vals) { return mbWriteMultiAt(cfg.addr, reg, qty, vals); }

// Reads of other slaves (basement sensors, WPM, raw scans) must not count as HRV link errors: save and restore around them
MbSnap mbSnap() { return {mbOkCnt, mbFailCnt, mbLastErrMs, mbLastErr, mbTxHex, mbRxHex}; }
void mbRestore(const MbSnap &s) {
  mbOkCnt = s.ok; mbFailCnt = s.fail; mbLastErrMs = s.errMs; mbLastErr = s.err; mbTxHex = s.tx; mbRxHex = s.rx;
}
String mbErrText(MbErr e) { return e == MB_OK ? String("") : e == MB_EXCEPTION ? String("exception ") + mbEx : String(MB_ERR_NAME[e]); }

MbErr mbWrite(uint16_t reg, uint16_t val) {
  return cfg.writeFc == 16 ? mbWriteMulti(reg, 1, &val) : mbWriteSingle(reg, val);
}

// ============================================================ unit state
float tempOf(int r) { return regOk[r] ? (float)((int16_t)regs[r] - TEMP_OFS) : NAN; }
bool unitOn() { return regOk[R_POWER] && regs[R_POWER] == 1; }
int supLvl() { return regOk[R_SUP] ? levelOf(regs[R_SUP]) : -1; }
int exhLvl() { return regOk[R_EXH] ? levelOf(regs[R_EXH]) : -1; }

void setDesired(int on, int s, int e) {
  if (on >= 0) des.on = on;
  if (s >= 0) des.sup = s;
  if (e >= 0) des.exh = e;
  des.valid = 1; desDirty = true; desDirtyMs = millis();
}

bool writeReg(uint16_t reg, uint16_t val) {
  MbErr e = mbWrite(reg, val);
  ownWriteMs = millis();
  if (e == MB_OK) { regs[reg] = val; regOk[reg] = true; pollNow = true; return true; }
  addLog("Write R%u = %u failed: %s", reg, val, mbLastErr.c_str());
  return false;
}

bool setPower(bool on, const char *src) {
  bool ok = writeReg(R_POWER, on ? 1 : 0);
  if (ok) {
    setDesired(on, -1, -1);
    if (on) activeRule = RULE_UNSET;
    addLog("%s: unit %s", src, on ? "ON" : "OFF");
  }
  return ok;
}

bool setSpeeds(int s, int e, const char *src) {
  s = constrain(s, 0, 10); e = constrain(e, 0, 10);
  bool ok;
  if (cfg.writeFc == 16) {
    uint16_t v[2] = {SPEED_CODE[s], SPEED_CODE[e]};
    ok = mbWriteMulti(R_SUP, 2, v) == MB_OK;
    ownWriteMs = millis();
    if (ok) { regs[R_SUP] = v[0]; regs[R_EXH] = v[1]; regOk[R_SUP] = regOk[R_EXH] = true; pollNow = true; }
    else addLog("Write R10/R11 failed: %s", mbLastErr.c_str());
  } else {
    ok = writeReg(R_SUP, SPEED_CODE[s]) && writeReg(R_EXH, SPEED_CODE[e]);
  }
  if (ok) { setDesired(-1, s, e); addLog("%s: speed S%d / E%d", src, s, e); }
  return ok;
}

// Changes made on the wall controller become the new stored state
void adoptState() {
  if (restorePending || millis() - ownWriteMs < 8000) return;
  if (!regOk[R_POWER] || !regOk[R_SUP] || !regOk[R_EXH]) return;
  int on = regs[R_POWER] == 1, s = levelOf(regs[R_SUP]), e = levelOf(regs[R_EXH]);
  if (!des.valid) { setDesired(on, on && s >= 0 ? s : 5, on && e >= 0 ? e : 5); return; }
  bool changed = on != des.on;
  if (on && s >= 0 && e >= 0 && (s != des.sup || e != des.exh)) changed = true;
  if (!changed) return;
  bool powerChanged = on != des.on;
  if (on && s >= 0 && e >= 0) setDesired(on, s, e); else setDesired(on, -1, -1);
  manualMs = millis();
  if (powerChanged) acManOff = !on;   // switched off on the wall controller: ByPass cond waits like after a manual OFF
  prEnd(false, "Wall controller");
  addLog("Changed on the unit: %s S%d / E%d", on ? "ON" : "OFF", s, e);
  if (tg.evWall) tnAlert(TN_WALL, String("🎛 Changed on the wall controller: ") + (on ? "ON · supply " + tgLvl(s) + " · exhaust " + tgLvl(e) : String("OFF")));
}

void restoreTick() {
  if (!restorePending || (int32_t)(millis() - restoreAtMs) < 0) return;
  restorePending = false;
  if (!cfg.autoRestart || !des.valid || !linkOk) return;
  bool on = unitOn();
  if (des.on) {
    if (!on || supLvl() != des.sup || exhLvl() != des.exh) {
      addLog("Auto-restart: restoring ON S%d / E%d", des.sup, des.exh);
      if (!on) setPower(true, "Auto-restart");
      setSpeeds(des.sup, des.exh, "Auto-restart");
      lastRestore = nowT();
      if (tg.evLink) tnLine("🔁 Auto-restart: unit set back to ON · supply " + String(des.sup) + " · exhaust " + String(des.exh));
    }
  } else if (on) {
    addLog("Auto-restart: restoring OFF");
    setPower(false, "Auto-restart");
    lastRestore = nowT();
    if (tg.evLink) tnLine("🔁 Auto-restart: unit set back to OFF");
  }
}

// ============================================================ temperature rules
bool ruleMatch(const Rule &r, float out, float room, float h) {
  if (!isnan(r.outMin) && out < r.outMin - h) return false;
  if (!isnan(r.outMax) && out >= r.outMax + h) return false;
  if (!isnan(r.roomMin) && room < r.roomMin - h) return false;
  if (!isnan(r.roomMax) && room >= r.roomMax + h) return false;
  if (r.cmp == 1 && !(out <= room - (r.d - h))) return false;
  if (r.cmp == 2 && !(out > room - h)) return false;
  return true;
}

void evalRules() {
  if (!unitOn()) { activeRule = RULE_UNSET; return; }
  float out = tempOf(R_FR), room = tempOf(R_RA);
  if (isnan(out) || isnan(room) || (regOk[R_ERR] && (regs[R_ERR] & (ERR_OUT | ERR_ROOM)))) return;
  int cand = -1;
  for (int i = 0; i < cfg.nRules; i++)
    if (cfg.rules[i].en && ruleMatch(cfg.rules[i], out, room, 0)) { cand = i; break; }
  // keep the active rule while it still matches with hysteresis, unless a higher-priority rule matches
  if (activeRule >= 0 && activeRule < cfg.nRules && cfg.rules[activeRule].en &&
      ruleMatch(cfg.rules[activeRule], out, room, cfg.hyst) && (cand < 0 || cand >= activeRule))
    cand = activeRule;
  if (cand == activeRule) return;
  if (activeRule != RULE_UNSET && millis() - ruleSwitchMs < cfg.holdMin * 60000UL) return;
  activeRule = cand;
  ruleSwitchMs = millis();
  char src[24];
  if (cand >= 0) {
    snprintf(src, sizeof src, "Rule %d", cand + 1);
    if (supLvl() != cfg.rules[cand].sup || exhLvl() != cfg.rules[cand].exh) setSpeeds(cfg.rules[cand].sup, cfg.rules[cand].exh, src);
  } else if (cfg.fallback == 1) {
    if (supLvl() != 5 || exhLvl() != 5) setSpeeds(5, 5, "No rule matched");
  }
}

// ============================================================ weekly timer
// Turns the unit on with the fan speeds last set on the Dashboard (stored state), or off.
bool timerSwitch(bool on, const char *src) {
  bool ok = true;
  if (prs.m) { prEnd(false, src); setDesired(-1, prs.pS, prs.pE); }   // the timer takes over with the speeds from before the mode
  if (on) {
    if (!unitOn()) ok = setPower(true, src);
    if (ok && !cfg.rulesOn && des.valid && (supLvl() != des.sup || exhLvl() != des.exh))
      ok = setSpeeds(des.sup, des.exh, src);
  } else if (ac.on && relayState[AC_RELAY]) {
    addLog("%s OFF skipped: ByPass cond is cooling", src);   // ByPass cond wins over the timer; acStop hands back when done
  } else if (unitOn() || !regOk[R_POWER]) {
    ok = setPower(false, src);
  }
  if (on) acManOff = false;
  bool kept = !on && ac.on && relayState[AC_RELAY];
  time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
  char b[110];
  snprintf(b, sizeof b, "%02d:%02d %s %s%s%s", tm.tm_hour, tm.tm_min, src, on ? "ON" : "OFF",
           kept ? " (kept on: ByPass cond cooling)" : "", ok ? "" : (" failed: " + mbLastErr).c_str());
  timerLast = b;
  if (!ok) addLog("%s", b);
  return ok;
}

// True if the schedule wants the unit on right now (time must be valid)
bool timerWants() {
  time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
  int mod = tm.tm_hour * 60 + tm.tm_min, day = (tm.tm_wday + 6) % 7;
  for (int k = 0; k < 2; k++) {
    const Period &p = cfg.tmr[day][k];
    if (p.en && p.on <= mod && (p.off < p.on || mod < p.off)) return true;   // off < on: runs past midnight
    const Period &y = cfg.tmr[(day + 6) % 7][k];                             // yesterday's overnight period
    if (y.en && y.off < y.on && mod < y.off) return true;
  }
  return false;
}

// Applies the state the schedule wants right now (used when the timer is saved or the time syncs)
void applyTimerNow(const char *src) {
  if (!cfg.timerOn || !timeValid()) return;
  timerSwitch(timerWants(), src);
  manualMs = 0;
}

void timerTick() {
  if (!cfg.timerOn || !timeValid()) return;
  time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
  int mod = tm.tm_hour * 60 + tm.tm_min, day = (tm.tm_wday + 6) % 7, key = day * 1440 + mod;
  if (key != lastTimerKey) {
    lastTimerKey = key;
    for (int k = 0; k < 2; k++) {
      const Period &p = cfg.tmr[day][k];
      if (!p.en) continue;
      if (p.on == mod) { timerSwitch(true, "Timer"); manualMs = 0; }
      if (p.off > p.on && p.off == mod) { timerSwitch(false, "Timer"); manualMs = 0; }
    }
    for (int k = 0; k < 2; k++) {   // overnight periods of the previous day end today
      const Period &p = cfg.tmr[(day + 6) % 7][k];
      if (p.en && p.off < p.on && p.off == mod) { timerSwitch(false, "Timer"); manualMs = 0; }
    }
  }
  if (cfg.revertMin && manualMs && millis() - manualMs >= cfg.revertMin * 60000UL) {
    manualMs = 0;
    applyTimerNow("Timer revert");
  }
}

// ============================================================ ByPass cond (free cooling by bypass)
// ON:  RA > desired and FR <= RA - delta.  OFF: RA <= desired - hyst or FR > RA - delta + hyst.
// While cooling, the timer cannot switch the unit off; when cooling ends, the timer is in charge again.
void setRelay(int ch, bool on) {
  relayState[ch] = on;
  relays.digitalWrite(ch, on ? RELAY_ON : RELAY_OFF);
}

void acRelay(bool on, const char *src) {
  if (relayState[AC_RELAY] == on) return;
  setRelay(AC_RELAY, on);
  acSinceMs = acSwitchMs = millis();
  addLog("%s: relay 1 %s", src, on ? "closed (bypass on)" : "open (bypass off)");
}

// Opens the relay (if closed) and hands control back to the timer
void acStop(uint8_t st, const String &why, const String &whyU, const char *src) {
  acSt = st; acWhy = why; acWhyU = whyU;
  if (!relayState[AC_RELAY]) return;
  acRelay(false, src);
  tnClear(TN_BYP, "🌬 ByPass cond OFF: " + why);
  bool off = cfg.timerOn && timeValid() ? !timerWants() : acTurnedOn;   // timer says OFF, or undo our own switch-on
  if (linkOk && off && unitOn()) setPower(false, "ByPass cond done");
  acTurnedOn = false;
}

void acTick() {
  if (!ac.on) {   // only once when it gets disabled; afterwards relay 1 is free for the Relays page
    if (acSt != 0) acStop(0, "disabled", "вимкнено", "ByPass cond disabled");
    return;
  }
  if (!linkOk) { acStop(3, "no link to the unit", "немає зв'язку з установкою", "ByPass cond: link lost"); return; }
  if (restorePending) return;
  float ra = tempOf(R_RA), fr = tempOf(R_FR);
  if (isnan(ra) || isnan(fr) || (regOk[R_ERR] && (regs[R_ERR] & (ERR_OUT | ERR_ROOM)))) {
    acStop(3, "temperature sensor error (R20)", "помилка датчика температури (R20)", "ByPass cond: sensor error"); return;
  }
  if (acManOff) { acStop(1, "unit switched off by hand, waits for the next timer ON or a manual ON",
                       "установку вимкнено вручну, чекає наступного УВІМК за таймером або вручну", "ByPass cond"); return; }
  if (ac.hrs) {
    if (!timeValid()) { acStop(1, "time not synced (allowed hours are set)", "час не синхронізовано (задано дозволені години)", "ByPass cond"); return; }
    time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
    int m = tm.tm_hour * 60 + tm.tm_min;
    bool in = ac.from < ac.to ? (m >= ac.from && m < ac.to) : (m >= ac.from || m < ac.to);
    if (!in) {
      char b[60], bu[100];
      snprintf(b, sizeof b, "outside allowed hours %02d:%02d–%02d:%02d", ac.from / 60, ac.from % 60, ac.to / 60, ac.to % 60);
      snprintf(bu, sizeof bu, "поза дозволеними годинами %02d:%02d–%02d:%02d", ac.from / 60, ac.from % 60, ac.to / 60, ac.to % 60);
      acStop(1, b, bu, "ByPass cond: end of allowed hours"); return;
    }
  }
  bool cooling = relayState[AC_RELAY];
  float lim = ra - ac.d + (cooling ? ac.hyst : 0);   // outdoor limit that applies now
  bool need = cooling ? !(ra <= ac.tgt - ac.hyst || fr > lim) : (ra > ac.tgt && fr <= lim);
  char why[120], whyU[200];
  if (need) {
    snprintf(why, sizeof why, "room %.0f °C, desired %d °C · outdoor %.0f °C (needs ≤ %.0f °C)", ra, ac.tgt, fr, lim);
    snprintf(whyU, sizeof whyU, "кімната %.0f °C, бажано %d °C · надворі %.0f °C (потрібно ≤ %.0f °C)", ra, ac.tgt, fr, lim);
  } else if (ra <= ac.tgt - (cooling ? ac.hyst : 0)) {
    snprintf(why, sizeof why, "room %.0f °C is not above %d °C", ra, ac.tgt);
    snprintf(whyU, sizeof whyU, "кімната %.0f °C не вище %d °C", ra, ac.tgt);
  } else {
    snprintf(why, sizeof why, "outdoor %.0f °C is not cool enough (needs ≤ %.0f °C)", fr, lim);
    snprintf(whyU, sizeof whyU, "надворі %.0f °C, недостатньо прохолодно (потрібно ≤ %.0f °C)", fr, lim);
  }
  uint32_t holdMs = ac.hold * 60000UL;
  if (need != cooling && acSwitchMs && millis() - acSwitchMs < holdMs) {
    acSt = cooling ? 2 : 1;
    String m = String((holdMs - (millis() - acSwitchMs) + 59999) / 60000);
    acWhy = String(why) + " · min hold time, can switch in " + m + " min";
    acWhyU = String(whyU) + " · мін. час утримання, перемкне через " + m + " хв";
    return;
  }
  if (need && !cooling) {
    if (!unitOn()) {
      if (!setPower(true, "ByPass cond")) {
        acSt = 3; acWhy = "cannot switch the unit on: " + mbLastErr; acWhyU = "не вдається увімкнути установку: " + mbLastErr; return;
      }
      acTurnedOn = true;
    }
    acRelay(true, "ByPass cond");
    if (tg.evByp) tnAlert(TN_BYP, String("🌬 ByPass cond ON: ") + why);
  } else if (!need && cooling) {
    acStop(1, why, whyU, "ByPass cond");
  }
  acSt = need ? 2 : 1; acWhy = why; acWhyU = whyU;
}

// Checks and stores new ByPass cond settings (web and Telegram). Returns an error text, empty when saved.
String acApply(AcCfg a, const char *src) {
  a.tgt = constrain(a.tgt, 10, 35); a.d = constrain(a.d, 0, 15); a.hyst = constrain(a.hyst, 0, 5);
  a.hold = constrain(a.hold, 0, 240); a.from %= 1440; a.to %= 1440;
  if (a.hrs && a.from == a.to) return L("start and end time must differ", "початок і кінець мають відрізнятися");
  int s = splOfRelay(AC_RELAY);
  if (a.on && s >= 0) return L("relay 1 is used by split AC ", "реле 1 зайняте кондиціонером ") + spl[s].name;
  ac = a;
  saveAc();
  addLog("%s: ByPass cond saved (%s, desired %d °C, delta %d °C)", src, ac.on ? "enabled" : "disabled", ac.tgt, ac.d);
  acTick();
  return "";
}

// ============================================================ Boost / Away
// Boost: pr.bs / pr.be for pr.bm minutes, then back. Away: pr.as / pr.ae until stopped. Both remember the state
// before (prs.pOn / pS / pE). A manual change, the wall controller or the weekly timer ends the mode without going back.
const char *prName(int m) { return m == 1 ? "Boost" : "Away"; }

String prStart(int m, const char *src) {   // returns an error text, empty when started
  if (!linkOk) return L("no link to the unit", "немає зв'язку з установкою");
  if (!prs.m) {
    prs.pOn = unitOn();
    prs.pS = supLvl() >= 0 ? supLvl() : des.sup;
    prs.pE = exhLvl() >= 0 ? exhLvl() : des.exh;
  }
  prs.m = m;
  prs.endT = m == 1 && timeValid() ? nowT() + pr.bm * 60UL : 0;
  prEndMs = millis() + pr.bm * 60000UL;
  savePrs();
  int s = m == 1 ? pr.bs : pr.as, e = m == 1 ? pr.be : pr.ae;
  bool ok = unitOn() || setPower(true, src);
  if (ok) ok = setSpeeds(s, e, src);
  acManOff = false;
  if (m == 1) addLog("%s: Boost S%d / E%d for %d min", src, s, e, pr.bm);
  else addLog("%s: Away S%d / E%d", src, s, e);
  return ok ? String("") : L("write failed: ", "помилка запису: ") + mbLastErr;
}

void prEnd(bool back, const char *src) {
  if (!prs.m) return;
  int m = prs.m;
  prs.m = 0;
  savePrs();
  if (!back) { addLog("%s: %s ended, keeping the new state", src, prName(m)); return; }
  addLog("%s: %s ended, back to %s S%d / E%d", src, prName(m), prs.pOn ? "ON" : "OFF", prs.pS, prs.pE);
  if (prs.pOn) { if (unitOn() || setPower(true, src)) setSpeeds(prs.pS, prs.pE, src); }
  else { setDesired(-1, prs.pS, prs.pE); if (unitOn()) setPower(false, src); }
}

uint32_t prLeft() {   // seconds of Boost left
  if (prs.m != 1) return 0;
  if (prs.endT && timeValid()) return prs.endT > nowT() ? prs.endT - nowT() : 0;
  int32_t l = (int32_t)(prEndMs - millis());
  return l > 0 ? l / 1000 : 0;
}

void prTick() {
  if (prs.m != 1 || !linkOk || restorePending) return;
  bool due = prs.endT && timeValid() ? nowT() >= prs.endT : (int32_t)(millis() - prEndMs) >= 0;
  if (due) prEnd(true, "Boost end");
}

// ============================================================ split ACs (IR)
// To send to one AC: close its relay, wait for the contacts, send on the IR output, open the relay.
// Only one relay is closed at a time. A send blocks for about 100-300 ms.
bool splUsed(int i) { return spl[i].relay != 0; }

int splOfRelay(int ch) {   // ch 0..7 -> AC index or -1
  for (int i = 0; i < SPL_MAX; i++) if (splUsed(i) && spl[i].relay == ch + 1) return i;
  return -1;
}

// relay 1..8 used by ByPass cond, the basement vent or by another AC
bool relayTaken(int relay, int except) {
  if (relay == AC_RELAY + 1 && ac.on) return true;
  if (relay == BS_RELAY + 1 && bs.on) return true;
  int i = splOfRelay(relay - 1);
  return i >= 0 && i != except;
}

void splKey(char *k, int i) { snprintf(k, 8, "spl%d", i); }
void cmdPath(char *b, int i, int c) { snprintf(b, 24, "/ir/%d_%d.bin", i, c); }

void splSave(int i) {
  char k[8]; splKey(k, i);
  if (splUsed(i)) prefs.putBytes(k, &spl[i], sizeof(SplitUnit));
  else prefs.remove(k);
  splRun[i].dirty = false;
}

void splLoad() {
  for (int i = 0; i < SPL_MAX; i++) {
    char k[8]; splKey(k, i);
    memset(&spl[i], 0, sizeof(SplitUnit));
    splRun[i] = {0, 0, 0, -1, false, false, false};
    if (prefs.getBytesLength(k) == sizeof(SplitUnit)) prefs.getBytes(k, &spl[i], sizeof(SplitUnit));
    SplitUnit &u = spl[i];
    if (u.magic != SPL_MAGIC || u.relay > 8 || u.kind > 2) { memset(&u, 0, sizeof u); continue; }
    u.name[SPL_STR - 1] = 0;
    if (u.nCmd > SPL_MAX_CMD) u.nCmd = SPL_MAX_CMD;
    for (int c = 0; c < SPL_MAX_CMD; c++) u.cmd[c][SPL_STR - 1] = 0;
    if (u.offCmd >= u.nCmd) u.offCmd = -1;
  }
  splFb = prefs.getUChar("splfb", 0);
}

// Compressor feedback: a relay on the compressor's 220 V closes input X<relay> (pin low = running).
// Raw contact state, a Debug channel's invert setting does not apply. -1 = input expander not answering.
bool splHasFb(int i) { return splUsed(i) && (splFb >> i & 1); }
int splComp(int i) {
  if (!dbgInOk) return -1;
  int x = spl[i].relay - 1;
  return dbgX[x] ^ (dbg.ch[x].used ? dbg.ch[x].inv : 0);
}
uint32_t splCompSec(int i) { return (millis() - dbgChgMs[spl[i].relay - 1]) / 1000; }
void splFbSave() { prefs.putUChar("splfb", splFb); }

void splDirty(int i) { splRun[i].dirty = true; splRun[i].dirtyMs = millis(); }

void splDelFiles(int i) {
  if (!fsOk) return;
  char p[24];
  for (int c = 0; c < SPL_MAX_CMD; c++) { cmdPath(p, i, c); if (LittleFS.exists(p)) LittleFS.remove(p); }
}

String protoName(int16_t p) { return typeToString((decode_type_t)p); }
String modelName(int16_t p, int16_t m) {
  if (m <= 0) return "";
  String s = irutils::modelToStr((decode_type_t)p, m);
  return s == "UNKNOWN" ? String() : s;
}

String splStateTxt(const SplitSt &s) {
  if (!s.on) return L("off", "вимк");
  String t = Lc(SPL_MODE[s.mode], SPL_MODE_UK[s.mode]);
  if (s.mode != 4) { t += ' '; t += s.temp; t += " °C"; }
  t += Lc(", fan ", ", вент. "); t += Lc(SPL_FAN[s.fan], SPL_FAN_UK[s.fan]);
  if (s.swing) t += Lc(", swing", ", гойдання");
  return t;
}

void irBegin(int i) { setRelay(spl[i].relay - 1, true); delay(30); }   // let the relay contacts settle
void irEnd(int i) {
  delay(5);
  setRelay(spl[i].relay - 1, false);
  splRun[i].txMs = millis(); splRun[i].tx = true;
}

bool splSendState(int i, const SplitSt &s, const char *src) {
  SplitUnit &u = spl[i];
  stdAc::state_t st;
  IRac::initState(&st);
  st.protocol = (decode_type_t)u.proto; st.model = u.model;
  st.power = s.on; st.mode = (stdAc::opmode_t)s.mode;
  st.degrees = s.temp; st.celsius = true;
  st.fanspeed = (stdAc::fanspeed_t)s.fan;
  st.swingv = s.swing ? stdAc::swingv_t::kAuto : stdAc::swingv_t::kOff;
  irBegin(i);
  bool ok = irac.sendAc(st, nullptr);
  irEnd(i);
  if (!ok) { addLog("%s: IR %s: %s cannot build this command", src, u.name, protoName(u.proto).c_str()); return false; }
  u.st = s; splDirty(i);
  if (!s.on) splRun[i].offSet = false;
  addLog("%s: IR %s (relay %u): %s %s", src, u.name, u.relay, protoName(u.proto).c_str(), splStateTxt(s).c_str());
  return true;
}

bool splSendCmd(int i, int c, const char *src) {
  SplitUnit &u = spl[i];
  char p[24]; cmdPath(p, i, c);
  File f = fsOk ? LittleFS.open(p, "r") : File();
  if (!f) { addLog("%s: IR %s: command \"%s\" file missing", src, u.name, u.cmd[c]); return false; }
  size_t n = f.size() / 2;
  std::vector<uint16_t> b(n);
  bool ok = n > 0 && f.read((uint8_t *)b.data(), n * 2) == n * 2;
  f.close();
  if (!ok) { addLog("%s: IR %s: command \"%s\" cannot be read", src, u.name, u.cmd[c]); return false; }
  irBegin(i);
  irsend.sendRaw(b.data(), n, 38);   // 38 kHz: the receive side does not report the carrier
  irEnd(i);
  splRun[i].last = c;
  if (c == u.offCmd) splRun[i].offSet = false;
  addLog("%s: IR %s (relay %u): \"%s\"", src, u.name, u.relay, u.cmd[c]);
  return true;
}

// Off timer (web and Telegram). It needs something to send: kind 1 must be on, kind 2 needs the off command.
String splOffCheck(int i) {
  const SplitUnit &u = spl[i];
  if (u.kind == 1) return u.st.on ? String("") : L("the AC is off", "кондиціонер вимкнений");
  if (u.kind == 2) return u.offCmd >= 0 ? String("") : L("set the off command first", "спершу задайте команду вимкнення");
  return L("IR not set up", "ІЧ не налаштовано");
}
void splOffTimer(int i, uint32_t sec, const char *src) {   // sec 0 cancels
  SplitRun &r = splRun[i];
  if (!sec) { r.offSet = false; addLog("%s: split AC %s: off timer cancelled", src, spl[i].name); return; }
  r.offSet = true; r.offAtMs = millis() + sec * 1000UL;
  addLog("%s: split AC %s: off timer in %lu min", src, spl[i].name, (unsigned long)((sec + 59) / 60));
}

// off timer and delayed saving of the sent state
void splTick() {
  for (int i = 0; i < SPL_MAX; i++) {
    if (!splUsed(i)) continue;
    SplitRun &r = splRun[i];
    if (r.offSet && (int32_t)(millis() - r.offAtMs) >= 0) {
      r.offSet = false;
      bool sent = false;
      if (spl[i].kind == 1 && spl[i].st.on) { SplitSt s = spl[i].st; s.on = 0; sent = splSendState(i, s, "Off timer"); }
      else if (spl[i].kind == 2 && spl[i].offCmd >= 0) sent = splSendCmd(i, spl[i].offCmd, "Off timer");
      if (sent && tg.evSpl) tnLine(String("❄️ ") + spl[i].name + ": switched off by the off timer");
    }
    if (r.dirty && millis() - r.dirtyMs > 10000) splSave(i);
  }
}

void scanStop() {
  if (scanSt == 1) irrecv.disableIRIn();
  scanSt = 0;
}

void scanStart() {
  if (scanSt == 1) irrecv.disableIRIn();
  scanRes = ScanRes();
  irrecv.enableIRIn();
  scanSt = 1; scanMs = millis();
}

// The receiver only runs during a scan. It works from an interrupt, so the web server keeps running.
void scanTick() {
  if (scanSt != 1) return;
  if (irrecv.decode(&irRes)) {
    irrecv.disableIRIn();
    ScanRes r;
    r.proto = irRes.decode_type; r.bits = irRes.bits;
    uint16_t *raw = resultToRawArray(&irRes);
    uint16_t n = getCorrectedRawLength(&irRes);
    r.raw.assign(raw, raw + n);
    delete[] raw;
    stdAc::state_t st;
    r.known = IRac::isProtocolSupported(irRes.decode_type) && IRAcUtils::decodeToState(&irRes, &st);
    if (r.known) { r.model = st.model; r.desc = IRAcUtils::resultAcToString(&irRes); }
    scanRes = r; scanSt = 2;
    addLog("IR scan: %s, %u bits, %u pulses%s", protoName(r.proto).c_str(), r.bits, n, r.known ? "" : " (not decoded)");
    return;
  }
  if (millis() - scanMs >= SCAN_MS) { irrecv.disableIRIn(); scanSt = 3; }
}

// ============================================================ Telegram bot
// Outgoing HTTPS only (api.telegram.org), short polling (getUpdates?timeout=0), one request per loop pass.
// Root CA of api.telegram.org: Go Daddy Root Certificate Authority - G2 (valid until 2037-12-31).
const char TG_CA[] = R"PEM(-----BEGIN CERTIFICATE-----
MIIDxTCCAq2gAwIBAgIBADANBgkqhkiG9w0BAQsFADCBgzELMAkGA1UEBhMCVVMx
EDAOBgNVBAgTB0FyaXpvbmExEzARBgNVBAcTClNjb3R0c2RhbGUxGjAYBgNVBAoT
EUdvRGFkZHkuY29tLCBJbmMuMTEwLwYDVQQDEyhHbyBEYWRkeSBSb290IENlcnRp
ZmljYXRlIEF1dGhvcml0eSAtIEcyMB4XDTA5MDkwMTAwMDAwMFoXDTM3MTIzMTIz
NTk1OVowgYMxCzAJBgNVBAYTAlVTMRAwDgYDVQQIEwdBcml6b25hMRMwEQYDVQQH
EwpTY290dHNkYWxlMRowGAYDVQQKExFHb0RhZGR5LmNvbSwgSW5jLjExMC8GA1UE
AxMoR28gRGFkZHkgUm9vdCBDZXJ0aWZpY2F0ZSBBdXRob3JpdHkgLSBHMjCCASIw
DQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBAL9xYgjx+lk09xvJGKP3gElY6SKD
E6bFIEMBO4Tx5oVJnyfq9oQbTqC023CYxzIBsQU+B07u9PpPL1kwIuerGVZr4oAH
/PMWdYA5UXvl+TW2dE6pjYIT5LY/qQOD+qK+ihVqf94Lw7YZFAXK6sOoBJQ7Rnwy
DfMAZiLIjWltNowRGLfTshxgtDj6AozO091GB94KPutdfMh8+7ArU6SSYmlRJQVh
GkSBjCypQ5Yj36w6gZoOKcUcqeldHraenjAKOc7xiID7S13MMuyFYkMlNAJWJwGR
tDtwKj9useiciAF9n9T521NtYJ2/LOdYq7hfRvzOxBsDPAnrSTFcaUaz4EcCAwEA
AaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMCAQYwHQYDVR0OBBYE
FDqahQcQZyi27/a9BUFuIMGU2g/eMA0GCSqGSIb3DQEBCwUAA4IBAQCZ21151fmX
WWcDYfF+OwYxdS2hII5PZYe096acvNjpL9DbWu7PdIxztDhC2gV7+AJ1uP2lsdeu
9tfeE8tTEH6KRtGX+rcuKxGrkLAngPnon1rpN5+r5N9ss4UXnT3ZJE95kTXWXwTr
gIOrmgIttRD02JDHBHNA7XIloKmf7J6raBKZV8aPEjoJpL1E/QYVN8Gb5DKj7Tjo
2GTzLH4U/ALqn83/B2gX2yKQOC16jdFU8WnjXzPKej17CuPKf1855eJ1usV2GDPO
LPAvTK33sefOT6jEm0pUBsV/fdUID+Ic/n4XuKxe9tQWskMJDE32p2u0mYRlynqI
4uJEvlz36hz1
-----END CERTIFICATE-----
)PEM";

String i64s(int64_t v) { char b[24]; snprintf(b, sizeof b, "%lld", (long long)v); return b; }

String utf8Cut(const String &s, unsigned maxB) {   // at most maxB bytes, not in the middle of a character
  if (s.length() <= maxB) return s;
  unsigned n = maxB;
  while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--;
  return s.substring(0, n);
}

String tgEsc(const String &s) {   // JSON string for a message text: keeps line breaks
  String o; o.reserve(s.length() + 16);
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else if ((uint8_t)c >= 32) o += c;
  }
  return o;
}

// ---- minimal JSON reader for Bot API replies: values are found by key at the top level of an object
int jWs(const String &s, int i) { while (i >= 0 && i < (int)s.length() && isspace((uint8_t)s[i])) i++; return i; }

int jSkip(const String &s, int i) {   // i = start of a value; returns the index after it, -1 if malformed
  int n = s.length();
  i = jWs(s, i);
  if (i < 0 || i >= n) return -1;
  char c = s[i];
  if (c == '"') {
    for (i++; i < n; i++) { if (s[i] == '\\') i++; else if (s[i] == '"') return i + 1; }
    return -1;
  }
  if (c == '{' || c == '[') {
    int d = 0;
    for (; i < n; i++) {
      char x = s[i];
      if (x == '"') { int e = jSkip(s, i); if (e < 0) return -1; i = e - 1; }
      else if (x == '{' || x == '[') d++;
      else if ((x == '}' || x == ']') && --d == 0) return i + 1;
    }
    return -1;
  }
  while (i < n && s[i] != ',' && s[i] != '}' && s[i] != ']' && !isspace((uint8_t)s[i])) i++;
  return i;
}

int jKey(const String &s, int o, const char *key) {   // o = start of an object; returns the value start, -1 if absent
  int n = s.length(), kl = strlen(key);
  o = jWs(s, o);
  if (o < 0 || o >= n || s[o] != '{') return -1;
  int i = jWs(s, o + 1);
  while (i < n && s[i] == '"') {
    int ke = jSkip(s, i);
    if (ke < 0) return -1;
    bool hit = ke - i - 2 == kl && strncmp(s.c_str() + i + 1, key, kl) == 0;
    i = jWs(s, ke);
    if (i >= n || s[i] != ':') return -1;
    int v = jWs(s, i + 1);
    if (hit) return v;
    i = jWs(s, jSkip(s, v));
    if (i < 0 || i >= n || s[i] != ',') return -1;
    i = jWs(s, i + 1);
  }
  return -1;
}

int64_t jInt(const String &s, int v) { return v < 0 ? 0 : strtoll(s.c_str() + v, nullptr, 10); }
bool jTrue(const String &s, int v) { return v >= 0 && strncmp(s.c_str() + v, "true", 4) == 0; }

String jStr(const String &s, int v) {   // decodes a JSON string; \uXXXX (and surrogate pairs) become UTF-8
  String o;
  int n = s.length();
  if (v < 0 || v >= n || s[v] != '"') return o;
  auto hex4 = [&](int p) -> int32_t {
    if (p + 4 > n) return -1;
    int32_t x = 0;
    for (int k = p; k < p + 4; k++) {
      char c = s[k]; int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
      if (d < 0) return -1;
      x = x * 16 + d;
    }
    return x;
  };
  auto put = [&](uint32_t c) {
    if (!c) return;
    if (c < 0x80) o += (char)c;
    else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
    else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
  };
  for (int i = v + 1; i < n; i++) {
    char c = s[i];
    if (c == '"') break;
    if (c != '\\') { o += c; continue; }
    if (++i >= n) break;
    switch (s[i]) {
      case 'n': o += '\n'; break;
      case 't': o += '\t'; break;
      case 'r': case 'b': case 'f': break;
      case 'u': {
        int32_t h = hex4(i + 1);
        if (h < 0) return o;
        i += 4;
        uint32_t cp = h;
        if (h >= 0xD800 && h < 0xDC00 && i + 6 < n && s[i + 1] == '\\' && s[i + 2] == 'u') {
          int32_t l = hex4(i + 3);
          if (l >= 0xDC00 && l < 0xE000) { cp = 0x10000 + ((h - 0xD800) << 10) + (l - 0xDC00); i += 6; }
        }
        put(cp);
        break;
      }
      default: o += s[i];   // \" \\ \/
    }
  }
  return o;
}

// ---- chats and the outgoing queue
int tgChatIdx(int64_t id) { for (int i = 0; i < TG_CHATS; i++) if (id && tg.chat[i] == id) return i; return -1; }
int tgChatCount() { int n = 0; for (int i = 0; i < TG_CHATS; i++) if (tg.chat[i]) n++; return n; }

String tgMasked() {
  if (!tg.tok[0]) return "";
  String t = tg.tok;
  int c = t.indexOf(':');
  return (c > 0 ? t.substring(0, c) : String("")) + ":…" + t.substring(t.length() > 4 ? t.length() - 4 : 0);
}

// Never sends inline; tgTick sends one request per loop pass. Full: drops the oldest.
void tgPush(const TgMsg &m) {
  if (tgQLen == TG_QN) { tgQ[tgQHead] = TgMsg(); tgQHead = (tgQHead + 1) % TG_QN; tgQLen--; }
  tgQ[(tgQHead + tgQLen) % TG_QN] = m;
  tgQLen++;
}
void tgQueue(int64_t chat, const String &text) { tgPush({chat, 0, 0, text, "", ""}); }
void tgQueueAll(const String &text) { for (int i = 0; i < TG_CHATS; i++) if (tg.chat[i]) tgQueue(tg.chat[i], text); }
// msgId 0 = new message, else edit it. html: text uses Telegram's HTML (<b>, <pre>), everything else escaped by the caller.
void tgScreenOutH(int64_t chat, int32_t msgId, const String &text, const String &kb, bool html) {
  TgMsg m = {chat, msgId, (uint8_t)(msgId ? 1 : 0), text, kb.length() ? "[" + kb + "]" : String(""), ""};
  m.html = html;
  tgPush(m);
}
void tgScreenOut(int64_t chat, int32_t msgId, const String &text, const String &kb) { tgScreenOutH(chat, msgId, text, kb, false); }
String hEsc(const String &s) {
  String o; o.reserve(s.length() + 8);
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else o += c;
  }
  return o;
}
void tgAnswer(const String &cbId, const String &toast) { tgPush({0, 0, 2, toast, "", cbId}); }

// ---- HTTPS
void tgFail(const String &e) {
  uint32_t now = millis();
  if (e != tgErr || now - tgErrMs > 600000UL) addLog("Telegram: %s", e.c_str());   // the same error once per 10 min
  tgSt = 3; tgErr = e; tgErrMs = now;
  tgBackoff = tgBackoff ? std::min<uint32_t>(tgBackoff * 2, 60000) : 5000;
  tgNextMs = now + tgBackoff;
}

// One Bot API request. The TLS connection stays open between requests: a new handshake takes about a second.
// Telegram closes idle connections, so a failure on a reused connection is retried once on a fresh one.
// Not after a read timeout: the request may have arrived, and a retried sendMessage would come twice.
int tgApi(const char *method, const String &query, const String &body, String &resp) {
  String path = String("/bot") + tg.tok + "/" + method + query;
  int code = HTTPC_ERROR_CONNECTION_REFUSED;
  for (int attempt = 0; attempt < 2; attempt++) {
    bool reused = tgTls.connected();
    if (!tgHttp.begin(tgTls, "api.telegram.org", 443, path, true)) return HTTPC_ERROR_CONNECTION_REFUSED;
    if (body.length()) { tgHttp.addHeader("Content-Type", "application/json"); code = tgHttp.POST(body); }
    else code = tgHttp.GET();
    if (code > 0) resp = tgHttp.getString();   // error replies carry a JSON description too
    tgHttp.end();
    if (code > 0) break;
    tgTls.stop();
    if (!reused || code == HTTPC_ERROR_READ_TIMEOUT) break;
  }
  if (code > 0 && !tgHeapLogged) { tgHeapLogged = true; addLog("Telegram: connected, free heap %u bytes", (unsigned)ESP.getFreeHeap()); }
  return code;
}

void tgGood() { tgSt = 2; tgOkMs = millis(); tgBackoff = 0; }

bool tgReplyOk(int code, const String &r, const char *what) {
  if (code == 200 && jTrue(r, jKey(r, 0, "ok"))) { tgGood(); return true; }
  String e = String(what) + ": " + (code < 0 ? HTTPClient::errorToString(code) : "HTTP " + String(code));
  String d = jStr(r, jKey(r, 0, "description"));
  if (d.length()) e += " (" + utf8Cut(d, 80) + ")";
  tgFail(e);
  return false;
}

void tgSendNext() {
  TgMsg &m = tgQ[tgQHead];
  const char *method;
  String body;
  if (m.kind == 2) {
    method = "answerCallbackQuery";
    body = "{\"callback_query_id\":\"" + tgEsc(m.cbId) + "\"";
    if (m.text.length()) body += ",\"text\":\"" + tgEsc(m.text) + "\"";
    body += "}";
  } else if (m.kind == 3) {
    method = "setMyCommands"; body = m.text;
  } else {
    method = m.kind == 1 ? "editMessageText" : "sendMessage";
    body = "{\"chat_id\":" + i64s(m.chat);
    if (m.kind == 1) body += ",\"message_id\":" + String(m.msgId);
    body += ",\"text\":\"" + tgEsc(m.text) + "\"";
    if (m.html) body += ",\"parse_mode\":\"HTML\"";
    if (m.kb.length()) body += ",\"reply_markup\":{\"inline_keyboard\":" + m.kb + "}";
    body += "}";
  }
  String r;
  int code = tgApi(method, "", body, r);
  bool drop;
  if (code == 400 || code == 403) {
    // Refused for good (message not modified, button too old, chat not found, bot blocked): the connection is fine
    String d = jStr(r, jKey(r, 0, "description"));
    if (d.indexOf("not modified") < 0 && d.indexOf("too old") < 0) addLog("Telegram: %s refused: %s", method, utf8Cut(d, 80).c_str());
    tgGood();
    drop = true;
  } else {
    bool ok = tgReplyOk(code, r, method);
    if (ok && m.kind < 2) tgSent++;
    if (ok && m.kind == 3) addLog("Telegram: command menu registered");
    drop = ok || (code >= 400 && code < 500 && code != 429);   // retry network errors, 429 and 5xx
  }
  if (drop) { m = TgMsg(); tgQHead = (tgQHead + 1) % TG_QN; tgQLen--; }
}

// The Menu button next to the text field
// uk: Ukrainian descriptions; chat: 0 = the default list, else only for this private chat (= the user's ID)
void tgCommandsFor(bool uk, int64_t chat) {
  static const char *const C[][3] = {
    {"menu", "Main menu", "Головне меню"},
    {"status", "Unit state, temperatures, ByPass cond, split ACs", "Стан установки, температури, ByPass cond, кондиціонери"},
    {"on", "Switch the unit on", "Увімкнути установку"}, {"off", "Switch the unit off", "Вимкнути установку"},
    {"speed", "Fan speed: /speed 5 or /speed 5 4", "Швидкість вентиляторів: /speed 5 або /speed 5 4"},
    {"boost", "Boost: high speed for a while, then back", "Турбо: висока швидкість на час, потім назад"},
    {"away", "Away: low speed until stopped", "Нема вдома: низька швидкість до зупинки"},
    {"stop", "Stop Boost / Away and go back", "Зупинити Турбо / Нема вдома і повернутись"},
    {"bypass", "ByPass cond (free cooling by bypass)", "ByPass cond (вільне охолодження через байпас)"},
    {"split", "Split ACs remote", "Пульт кондиціонерів"},
    {"basement", "Basement vent: humidity, fan", "Вентиляція підвалу: вологість, вентилятор"},
    {"heatpump", "Heat pumps: state, mode, hot water", "Теплові насоси: стан, режим, гаряча вода"},
    {"today", "Energy report for today", "Звіт за сьогодні (англійською)"},
    {"week", "Energy report for the last 7 days", "Звіт за 7 днів (англійською)"},
    {"lang", "Language: Українська / English", "Мова: українська / English"},
    {"help", "List of commands", "Список команд"}};
  String b = "{\"commands\":[";
  for (unsigned i = 0; i < sizeof C / sizeof C[0]; i++) {
    if (i) b += ',';
    b += "{\"command\":\""; b += C[i][0]; b += "\",\"description\":\""; b += C[i][uk ? 2 : 1]; b += "\"}";
  }
  b += "]";
  if (chat) b += ",\"scope\":{\"type\":\"chat\",\"chat_id\":" + i64s(chat) + "}";
  b += "}";
  tgPush({0, 0, 3, b, "", ""});
}
// After boot / token change: the default list, plus the Ukrainian one for each user who chose it
void tgRegisterCommands() {
  tgCommandsFor(false, 0);
  for (int i = 0; i < TGL_N; i++) if (tgl.uk[i]) tgCommandsFor(true, tgl.uk[i]);
}

bool tgIsUk(int64_t uid) { for (int i = 0; i < TGL_N; i++) if (uid && tgl.uk[i] == uid) return true; return false; }
// Switches the user's language, stored at once. Returns false when the table is full.
bool tgSetUk(int64_t uid, bool uk) {
  if (!uid || tgIsUk(uid) == uk) return true;
  int i = 0;
  if (uk) { while (i < TGL_N && tgl.uk[i]) i++; if (i == TGL_N) return false; tgl.uk[i] = uid; }
  else for (; i < TGL_N; i++) if (tgl.uk[i] == uid) tgl.uk[i] = 0;
  saveTgl();
  if (uid > 0) tgCommandsFor(uk, uid);   // Menu button list of a private chat
  return true;
}

// ---- screens. Every screen is one message: text plus buttons; buttons edit the same message.
String tgB(const String &label, const String &data) { return "{\"text\":\"" + tgEsc(label) + "\",\"callback_data\":\"" + data + "\"}"; }
void kbRow(String &kb, const String &buttons) { if (kb.length()) kb += ','; kb += '['; kb += buttons; kb += ']'; }

String tgTemp(int r) { float v = tempOf(r); return isnan(v) ? String("—") : String((int)lroundf(v)) + " °C"; }
String tgLvl(int l) { return l < 0 ? String("—") : String(l); }
String tgDur(uint32_t sec) {
  uint32_t m = (sec + 59) / 60;
  if (m < 60) return String(m) + Lc(" min", " хв");
  return String(m / 60) + Lc(" h", " год") + (m % 60 ? " " + String(m % 60) + Lc(" min", " хв") : String(""));
}
String tgHm(int mod) { char b[8]; snprintf(b, sizeof b, "%02d:%02d", mod / 60 % 24, mod % 60); return b; }
const char *const TG_DAY[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char *const TG_DAY_UK[] = {"Нд", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"};

// Next weekly-timer switch: minutes from now (-1 none); on = what it switches to
int timerNext(bool &on) {
  time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
  int mod = tm.tm_hour * 60 + tm.tm_min, day = (tm.tm_wday + 6) % 7, best = -1;
  for (int dd = -1; dd <= 7; dd++) {
    for (int k = 0; k < 2; k++) {
      const Period &p = cfg.tmr[(day + dd + 7) % 7][k];
      if (!p.en) continue;
      int a = dd * 1440 + p.on - mod, b = dd * 1440 + p.off + (p.off < p.on ? 1440 : 0) - mod;
      if (a > 0 && (best < 0 || a < best)) { best = a; on = true; }
      if (b > 0 && (best < 0 || b < best)) { best = b; on = false; }
    }
  }
  return best;
}
String tgWhen(int minsFromNow) {   // "22:00" today, "Tue 07:00" later
  uint32_t now = nowT(), t = now - now % 60 + minsFromNow * 60UL;
  struct tm a, b; localTm(now, a); localTm(t, b);
  String s = b.tm_yday == a.tm_yday ? String("") : String(Lc(TG_DAY[b.tm_wday], TG_DAY_UK[b.tm_wday])) + " ";
  return s + tgHm(b.tm_hour * 60 + b.tm_min);
}

String tgAcState() {
  if (!ac.on) return L("disabled", "вимкнено");
  static const char *const S[] = {"off", "waiting", "cooling", "blocked"}, *const SU[] = {"вимк", "очікує", "охолоджує", "заблоковано"};
  return String(Lc(S[acSt & 3], SU[acSt & 3])) + " — " + (trUk ? acWhyU : acWhy);
}
const char *tgBsSt(int i) { return Lc(BS_ST[i], BS_ST_UK[i]); }
const char *tgPrName(int m) { return m == 1 ? Lc("Boost", "Турбо") : Lc("Away", "Нема вдома"); }

String tgBsSen(const BsSen &s) {
  if (!bsOk(s)) return "— (" + s.err + ")";
  return String(s.t, 1) + " °C · " + String(s.rh, 0) + " % · AH " + String(absHum(s.t, s.rh), 1) + Lc(" g/m³", " г/м³");
}

String tgBsLine() {   // one line for /status
  String t = bsOk(bsIn) ? String(bsIn.rh, 0) + " % · " + String(bsIn.t, 1) + " °C" : L("sensor error", "помилка датчика");
  return t + Lc(" · fan ", " · вентилятор ") + (relayState[BS_RELAY] ? Lc("ON", "УВІМК") : Lc("OFF", "ВИМК")) + " (" + tgBsSt(bsSt) + ")";
}

// ---- heat pump in the bot
int tgHpN() { return (wpmP[0].cfg.on ? 1 : 0) + (wpmP[1].cfg.on ? 1 : 0); }   // heat pumps read
String tgHpBtn() {   // menu button: the one heat pump read, or both
  if (tgHpN() == 2) return tgB(L("🔥 Heat pumps", "🔥 Теплові насоси"), "hp");
  return tgB("🔥 " + String(wpmP[wpmP[0].cfg.on ? 0 : 1].cfg.name), "hp");
}
String tgHpSt() {   // status in the user's language, with the lock reason
  int st = wpmReg(14);
  if (st < 0) return "—";
  const int NS = sizeof WPM_ST / sizeof *WPM_ST, NL = sizeof WPM_LOCK / sizeof *WPM_LOCK;
  String r = trUk ? wpmName(WPM_ST_UK, NS, st) : wpmName(WPM_ST, NS, st);
  if (!r.length()) r = L("status ", "стан ") + String(st);
  int l = wpmReg(94);
  if (st == 10 && l > 0) { String n = trUk ? wpmName(WPM_LOCK_UK, NL, l) : wpmName(WPM_LOCK, NL, l); r += ": " + (n.length() ? n : String(l)); }
  return r;
}
String tgHpFlt() {
  int f = wpmReg(13);
  if (f <= 0) return "";
  const int NF = sizeof WPM_FLT / sizeof *WPM_FLT;
  String n = trUk ? wpmName(WPM_FLT_UK, NF, f) : wpmName(WPM_FLT, NF, f);
  return L("🚨 Fault ", "🚨 Аварія ") + String(f) + (n.length() ? ": " + n : String(""));
}
String tgHpT(int reg) { float v = wpmTemp(reg); return isnan(v) ? String("—") : String(v, 1) + " °C"; }
String tgHpMode() { int m = wpmReg(134); return m < 0 || m > 5 ? String("—") : String(Lc(WPM_MODE_TG[m], WPM_MODE_UK[m])); }
String tgHpDhwStop() { int c = wpmCoil(125); return c < 0 ? String("") : c ? L(" · ⛔ stopped", " · ⛔ зупинено") : String(""); }

String tgHpLine() {   // one line for /status
  if (!wpmLink) return L("⚠️ no link", "⚠️ немає зв'язку");
  String t = tgHpSt() + (wpmCompOn() ? " · 🌀" : " · ⏸");
  t += L(" · flow ", " · подача ") + tgHpT(31) + L(" · hot water ", " · гаряча вода ") + tgHpT(30) + tgHpDhwStop();
  if (wpmReg(13) > 0) t += " · " + tgHpFlt();
  return t;
}

String tgHpText() {
  String t = "🔥 " + String(wpm.name) + ": ";
  if (!wpm.on) return t + L("not read (enable it on the Heat pump tab of the web UI)", "не читається (увімкніть на вкладці Heat pump веб-інтерфейсу)");
  if (!wpmLink) return t + L("⚠️ no link (", "⚠️ немає зв'язку (") + wpmErr + ")";
  t += tgHpSt();
  String f = tgHpFlt();
  if (f.length()) t += "\n" + f;
  t += L("\n🌡 Outdoor ", "\n🌡 Надворі ") + tgHpT(27);
  t += L("\n     Flow ", "\n     Подача ") + tgHpT(31) + L(" · Return ", " · Зворотна ") + tgHpT(29);
  if (!isnan(wpmTemp(28))) t += L(" (set ", " (задано ") + String(wpmTemp(28), 1) + ")";
  t += L("\n🚿 Hot water ", "\n🚿 Гаряча вода ") + tgHpT(30);
  if (wpmROk[149]) t += L(" (target ", " (ціль ") + String(wpmR[149]) + ")";
  t += tgHpDhwStop();
  t += L("\nCompressor: ", "\nКомпресор: ") + (wpmCoil(80) < 0 ? String("—") : wpmCompOn() ? L("🌀 running", "🌀 працює") : L("⏸ off", "⏸ вимкнений"));
  t += L("\nMode: ", "\nРежим: ") + tgHpMode();
  if (wpmROk[129]) { int sh = (int)wpmR[129] - 19; t += L(" · shift ", " · зсув ") + (sh > 0 ? "+" : "") + String(sh) + " K"; }
  wpmTodayCalc();
  if (wpmTdOk) {
    const WpmDay &d = wpmTd;
    t += L("\nToday: ", "\nСьогодні: ") + tgDur(d.comp) + " · " + String(d.starts) + Lc(" starts", " запусків");
    if (wpm.flow > 0 && d.el) t += L(" · ≈ ", " · ≈ ") + String(d.wh / 1000.0f, 0) + Lc(" kWh heat · COP ≈ ", " кВт·год тепла · COP ≈ ") + String((float)d.wh / d.el, 1);
  }
  return t;
}

// d = "m:<mode>", "d:1" / "d:0" (stop / resume hot water), "s+" / "s-" (parallel shift), "w+" / "w-" (hot water target)
String tgHp(const String &d, const String &src) {
  if (!wpm.on || !wpmLink) return L("No link to ", "Немає зв'язку з ") + String(wpm.name);
  auto set = [](const char *k) -> const WpmSet & { for (const WpmSet &s : WPM_SETS) if (!strcmp(s.k, k)) return s; return WPM_SETS[0]; };
  String e;
  if (d.startsWith("m:")) {
    int m = d.substring(2).toInt();
    if (m < 0 || m > 4) return "";
    if (m == 2) e = wpmSetOne(set("vac"), wpmROk[136] && wpmR[136] ? wpmR[136] : 14, src.c_str());
    if (m == 3) e = wpmSetOne(set("party"), wpmROk[135] && wpmR[135] ? wpmR[135] : 4, src.c_str());
    if (!e.length()) e = wpmSetOne(set("mode"), m, src.c_str());
    if (!e.length()) {
      String r = L("Mode: ", "Режим: ") + Lc(WPM_MODE_TG[m], WPM_MODE_UK[m]);
      if (m == 2) r += L(" for ", " на ") + String(wpmR[136]) + Lc(" days", " дн.");
      if (m == 3) r += L(" for ", " на ") + String(wpmR[135]) + Lc(" h", " год");
      return r;
    }
  } else if (d == "d:1" || d == "d:0") {
    e = wpmDhwSet(d == "d:1", src.c_str());
    if (!e.length()) return d == "d:1" ? L("Hot water stopped", "Гарячу воду зупинено") : L("Hot water resumed", "Гарячу воду відновлено");
  } else if (d == "s+" || d == "s-") {
    if (!wpmROk[129]) return L("Parallel shift not read yet", "Зсув ще не прочитано");
    int v = (int)wpmR[129] - 19 + (d == "s+" ? 1 : -1);
    if (v < -19 || v > 19) return L("Already at the limit", "Вже на межі");
    e = wpmSetOne(set("shift"), v, src.c_str());
    if (!e.length()) return L("Parallel shift ", "Зсув ") + String(v > 0 ? "+" : "") + String(v) + " K";
  } else if (d == "w+" || d == "w-") {
    if (!wpmROk[149]) return L("Hot water target not read yet", "Ціль гарячої води ще не прочитано");
    int v = (int)(int16_t)wpmR[149] + (d == "w+" ? 1 : -1);
    e = wpmSetOne(set("dhwT"), v, src.c_str());
    if (!e.length()) return L("Hot water target ", "Ціль гарячої води ") + String(v) + " °C";
  } else return "";
  return L("Failed: ", "Помилка: ") + e;
}

String tgSplLine(int i) {
  const SplitUnit &u = spl[i];
  String s = u.kind == 1 ? splStateTxt(u.st)
           : u.kind == 2 ? (splRun[i].last >= 0 ? L("last \"", "останнє \"") + u.cmd[splRun[i].last] + "\"" : String("—"))
           : L("IR not set up", "ІЧ не налаштовано");
  if (splRun[i].offSet) s += L(" · off in ", " · вимкнення через ") + tgDur((splRun[i].offAtMs - millis()) / 1000);
  if (splHasFb(i)) { int c = splComp(i); s += c < 0 ? Lc(" · compressor ?", " · компресор ?") : c ? " · 🌀" : " · ⏸"; }
  return s;
}

String tgCompTxt(int i) {   // "" without compressor feedback
  if (!splHasFb(i)) return "";
  int c = splComp(i);
  if (c < 0) return L("\nCompressor: ⚠️ input X", "\nКомпресор: ⚠️ вхід X") + String(spl[i].relay) + Lc(" not readable", " не читається");
  return L("\nCompressor: ", "\nКомпресор: ") + (c ? Lc("🌀 running", "🌀 працює") : Lc("⏸ stopped", "⏸ зупинений")) + " · " + tgDur(splCompSec(i));
}

String tgUpdated() {
  if (!timeValid()) return "";
  struct tm tm; localTm(nowT(), tm);
  char b[40]; snprintf(b, sizeof b, Lc("\n\nUpdated %02d:%02d:%02d", "\n\nОновлено %02d:%02d:%02d"), tm.tm_hour, tm.tm_min, tm.tm_sec);
  return b;
}

String tgStatusTxt() {
  String t;
  if (!linkOk) t += L("⚠️ No link to the unit\n", "⚠️ Немає зв'язку з установкою\n");
  if (regOk[R_POWER]) {
    t += unitOn() ? Lc("🟢 Unit ON", "🟢 Установка УВІМК") : Lc("⚪ Unit OFF", "⚪ Установка ВИМК");
    if (unitOn()) t += L(" · supply ", " · приплив ") + tgLvl(supLvl()) + Lc(" · exhaust ", " · витяжка ") + tgLvl(exhLvl());
  } else t += L("Unit: —", "Установка: —");
  t += L("\n🌡 Room ", "\n🌡 Кімната ") + tgTemp(R_RA) + Lc(" · Outdoor ", " · Надворі ") + tgTemp(R_FR);
  t += L("\n     Supply ", "\n     Приплив ") + tgTemp(R_SA) + Lc(" · Exhaust ", " · Витяжка ") + tgTemp(R_OA);
  if (regOk[R_STATUS] && (regs[R_STATUS] & ST_DEFROST)) t += L("\n❄️ Defrosting", "\n❄️ Відтавання");
  if (regOk[R_ERR] && regs[R_ERR]) t += L("\n⚠️ Unit error code ", "\n⚠️ Код помилки установки ") + String(regs[R_ERR]);
  if (prs.m == 1) t += L("\n🚀 Boost · ", "\n🚀 Турбо · ще ") + tgDur(prLeft()) + Lc(" left", "");
  else if (prs.m == 2) t += L("\n🏖 Away · until stopped", "\n🏖 Нема вдома · до зупинки");
  if (prs.m) t += L(", then back to ", ", потім назад до ") +
                  (prs.pOn ? L("ON · supply ", "УВІМК · приплив ") + String(prs.pS) + Lc(" · exhaust ", " · витяжка ") + String(prs.pE) : L("OFF", "ВИМК"));
  t += L("\n⚙️ Speed: ", "\n⚙️ Швидкість: ");
  if (prs.m) t += String(tgPrName(prs.m)) + Lc(" (rules paused)", " (правила на паузі)");
  else if (!cfg.rulesOn) t += Lc("manual", "вручну");
  else if (activeRule >= 0) t += L("temperature rule ", "температурне правило ") + String(activeRule + 1);
  else t += Lc("temperature rules (none matches)", "температурні правила (жодне не підходить)");
  if (cfg.timerOn) {
    t += L("\n⏱ Timer on", "\n⏱ Таймер увімкнено");
    bool on = false; int m;
    if (timeValid() && (m = timerNext(on)) >= 0) t += L(" · next ", " · далі ") + (on ? Lc("ON ", "УВІМК ") : Lc("OFF ", "ВИМК ")) + tgWhen(m);
    if (manualMs) {
      t += L("\n     changed by hand", "\n     змінено вручну");
      uint32_t el = (millis() - manualMs) / 1000;
      if (cfg.revertMin && el < cfg.revertMin * 60UL) t += L(", back to the schedule in ", ", повернення до розкладу через ") + tgDur(cfg.revertMin * 60UL - el);
    }
  } else t += L("\n⏱ Timer off", "\n⏱ Таймер вимкнено");
  t += "\n🌬 ByPass cond: " + tgAcState();
  if (bs.on) t += L("\n💧 Basement: ", "\n💧 Підвал: ") + tgBsLine();
  for (int i = 0; i < WPM_N; i++) { WpmUse u(i); if (wpm.on) t += "\n🔥 " + String(wpm.name) + ": " + tgHpLine(); }
  if (tn.evFilt) t += L("\n🧽 Filter: ", "\n🧽 Фільтр: ") + (trUk ? String(filt.runMin / 60) + " год з " + String(tn.filtH) + " год" : filtTxt());
  for (int i = 0; i < SPL_MAX; i++) if (splUsed(i)) t += String("\n❄️ ") + spl[i].name + ": " + tgSplLine(i);
  return t + tgUpdated();
}

// Reports are HTML: the figures go in a <pre> block so the columns line up (about 32 characters fit on a phone).
String tgPad(const String &v, int w) { String o = v; while ((int)o.length() < w) o = " " + o; return o; }
String tgF(float v, int dec, int w) { return tgPad(isnan(v) ? String("—") : String(v, dec), w); }

// Runtime, energy and min / avg / max temperatures for [d0, d1). title is plain text.
String tgReportDay(uint32_t d0, uint32_t d1, const String &title) {
  Agg a;
  eachHour(d0, d1, [&](const Sample &s) { a.add(s); });   // same figures as the Energy page
  String t = "<b>" + hEsc(title) + "</b>";
  if (a.w <= 0) return t + "\nThe unit has not run." + tgReportBs(d0, d1) + tgReportHp(d0, d1);
  float mn[3] = {NAN, NAN, NAN}, mx[3] = {NAN, NAN, NAN}; double sum[3] = {0, 0, 0}; int n[3] = {0, 0, 0};
  eachMin(d0, d1, [&](const Sample &s) {   // minute averages, so min / max are of those
    const float v[3] = {s.room, s.sup, s.out};
    for (int i = 0; i < 3; i++) {
      if (isnan(v[i])) continue;
      if (!n[i] || v[i] < mn[i]) mn[i] = v[i];
      if (!n[i] || v[i] > mx[i]) mx[i] = v[i];
      sum[i] += v[i]; n[i]++;
    }
  });
  t += "\n<pre>";
  t += "Runtime    " + tgDur(a.w * 60);
  t += "\nHeat kept  " + tgF(a.kept / 1000, 1, 5) + " kWh";
  t += "\nHeat lost  " + tgF(a.lost / 1000, 1, 5) + " kWh";
  t += "\nFans       " + tgF(a.fan / 1000, 2, 5) + " kWh";
  t += "\n\n°C           min   avg   max";
  const char *const L[3] = {"Room RA   ", "Supply SA ", "Outdoor FR"};
  for (int i = 0; i < 3; i++)
    t += String("\n") + L[i] + tgF(mn[i], 1, 6) + tgF(n[i] ? sum[i] / n[i] : NAN, 1, 6) + tgF(mx[i], 1, 6);
  return t + "</pre>" + tgReportBs(d0, d1) + tgReportHp(d0, d1);
}

// Heat pump part of the daily report (English, like the reports); "" without records
String tgReportHp(uint32_t d0, uint32_t d1) {
  String r;
  for (int i = 0; i < WPM_N; i++) { WpmUse u(i); r += tgReportHp1(d0, d1); }
  return r;
}
String tgReportHp1(uint32_t d0, uint32_t d1) {
  if (!FW.ok) return "";
  WpmDay a = {}; bool any = false;
  double o = 0; uint32_t on = 0;
  eachWpmDay(dayStartOf(d0), d1, [&](const WpmDay &d) {
    any = true; a.comp += d.comp; a.starts += d.starts; a.heat += d.heat; a.dhw += d.dhw; a.wh += d.wh; a.el += d.el; a.lock += d.lock;
    if (d.maxH > a.maxH) a.maxH = d.maxH;
    if (d.tp[0] != NOVAL) { o += (double)d.tp[0] * d.n; on += d.n; }
  });
  if (!any) return "";
  String t = "\n<b>🔥 " + hEsc(wpm.name) + "</b>\n<pre>Compressor " + tgDur(a.comp);
  t += "\nStarts     " + String(a.starts) + " (max " + String(a.maxH) + " / h)";
  t += "\nHeating    " + tgDur(a.heat) + "\nHot water  " + tgDur(a.dhw);
  if (a.lock) t += "\nLocked     " + tgDur(a.lock * 60UL);
  if (on) t += "\nOutdoor    " + String(o / on / 10.0, 1) + " °C avg";
  if (wpm.flow > 0) {
    t += "\n≈ Heat     " + tgF(a.wh / 1000.0f, 1, 5) + " kWh";
    t += "\n≈ Electric " + tgF(a.el / 1000.0f, 1, 5) + " kWh";
    if (a.el) t += "\n≈ COP      " + tgF((float)a.wh / a.el, 1, 5);
  }
  return t + "</pre>";
}

// Basement part of the daily report: fan time and min / avg / max of the 5-minute records; "" without records
String tgReportBs(uint32_t d0, uint32_t d1) {
  float mn[4] = {NAN, NAN, NAN, NAN}, mx[4] = {NAN, NAN, NAN, NAN}; double sum[4] = {0, 0, 0, 0}; int n[4] = {0, 0, 0, 0};
  uint32_t run = 0, cnt = 0;
  eachBsRec(d0, d1, [&](const BsRec &r) {
    cnt++; run += r.run;
    const int16_t v[4] = {r.hi, r.ti, r.ho, r.to};
    for (int i = 0; i < 4; i++) {
      if (v[i] == NOVAL) continue;
      float f = v[i] / 10.0f;
      if (!n[i] || f < mn[i]) mn[i] = f;
      if (!n[i] || f > mx[i]) mx[i] = f;
      sum[i] += f; n[i]++;
    }
  });
  if (!cnt) return "";
  String t = "\n<b>💧 Basement</b>\n<pre>Fan        " + (run ? tgDur(run) : String("did not run"));
  t += "\n\n             min   avg   max";
  const char *const L[4] = {"RH %      ", "Temp °C   ", "Out RH %  ", "Out °C    "};
  const int dec[4] = {0, 1, 0, 1};
  for (int i = 0; i < 4; i++)
    t += String("\n") + L[i] + tgF(mn[i], dec[i], 6) + tgF(n[i] ? sum[i] / n[i] : NAN, dec[i], 6) + tgF(mx[i], dec[i], 6);
  return t + "</pre>";
}

String tgReportToday() {
  if (!timeValid()) return "📊 Today\nThe controller time is not synced yet.";
  uint32_t now = nowT();
  return tgReportDay(dayStartOf(now), now + 1, "📊 Today") + hEsc(tgUpdated());
}

String tgReportWeek() {
  if (!timeValid()) return "📅 Last 7 days\nThe controller time is not synced yet.";
  uint32_t now = nowT(), d0 = dayStartOf(now);
  for (int i = 0; i < 6; i++) d0 = prevDay(d0);
  String t = "<b>📅 Last 7 days</b>\n<pre>Day      " + tgPad("Run", 5) + tgPad("Kept", 6) + tgPad("Lost", 6) + tgPad("Fans", 6);
  t += "\n         " + tgPad("h", 5) + tgPad("kWh", 6) + tgPad("kWh", 6) + tgPad("kWh", 6);
  Agg all; int n = 0;
  eachDay(d0, now + 1, [&](const Sample &s) {
    struct tm tm; localTm(s.t, tm);
    char b[16]; snprintf(b, sizeof b, "\n%s %02d.%02d", TG_DAY[tm.tm_wday], tm.tm_mday, tm.tm_mon + 1);
    t += b; t += tgF(s.w / 60, 1, 5) + tgF(s.kept / 1000, 1, 6) + tgF(s.lost / 1000, 1, 6) + tgF(s.fan / 1000, 2, 6);
    all.add(s); n++;
  });
  if (!n) return "<b>📅 Last 7 days</b>\nThe unit has not run." + hEsc(tgUpdated());
  t += "\nTotal    " + tgF(all.w / 60, 1, 5) + tgF(all.kept / 1000, 1, 6) + tgF(all.lost / 1000, 1, 6) + tgF(all.fan / 1000, 2, 6);
  return t + "</pre>" + hEsc(tgUpdated());
}

// Daily summary at tg.repAt to the chats with Report on. Once per day, also across restarts (repDay in NVS);
// skipped when the controller was not running during the hour after the set time.
void tgRepTick() {
  static uint32_t lastMs = 0;
  if (lastMs && millis() - lastMs < 20000) return;
  lastMs = millis();
  if (!tg.repOn || !tg.on || !tg.tok[0] || !(tn.rp & 0x3FF) || !timeValid()) return;
  uint32_t now = nowT(), d = dayStartOf(now);
  struct tm tm; localTm(now, tm);
  int mod = tm.tm_hour * 60 + tm.tm_min;
  if (repDay == d || mod < tg.repAt || mod >= tg.repAt + 60) return;
  repDay = d;
  prefs.putULong("trep", repDay);
  char b[40]; snprintf(b, sizeof b, "📊 Daily summary · %s %02d.%02d", TG_DAY[tm.tm_wday], tm.tm_mday, tm.tm_mon + 1);
  String t = utf8Cut(tgReportDay(d, now + 1, b), 4000), kb;
  kbRow(kb, tgB("📅 Week", "wk") + "," + tgB("📋 Status", "st"));
  for (int i = 0; i < TG_CHATS; i++) if (tg.chat[i] && (tn.rp & (1 << i))) tgScreenOutH(tg.chat[i], 0, t, kb, true);
  addLog("Telegram: daily summary queued");
}

const char TG_HELP[] =
  "Commands (also in the Menu button):\n"
  "/menu — main menu\n"
  "/status — unit, temperatures, ByPass cond, split ACs\n"
  "/on, /off — switch the unit\n"
  "/speed 5 or /speed 5 4 — fan speed (supply, exhaust), levels 0–10\n"
  "/boost, /away — high speed for a while / low speed until stopped; /stop goes back\n"
  "/bypass — ByPass cond (free cooling by bypass)\n"
  "/split — split ACs remote\n"
  "/basement — basement vent: humidity, fan Auto / Off / Run\n"
  "/heatpump — heat pumps (House HP, Garage HP): state, mode, hot water stop, heating curve shift\n"
  "/today, /week — energy reports\n"
  "/lang — Українська / English\n"
  "/weblogin — web login state; /weblogin off turns it off\n\n"
  "Adding ACs, the IR scan and recording commands are on the Split ACs tab of the web UI.";
const char TG_HELP_UK[] =
  "Команди (також у кнопці Menu):\n"
  "/menu — головне меню\n"
  "/status — установка, температури, ByPass cond, кондиціонери\n"
  "/on, /off — увімкнути / вимкнути установку\n"
  "/speed 5 або /speed 5 4 — швидкість вентиляторів (приплив, витяжка), рівні 0–10\n"
  "/boost, /away — висока швидкість на час / низька до зупинки; /stop повертає назад\n"
  "/bypass — ByPass cond (вільне охолодження через байпас)\n"
  "/split — пульт кондиціонерів\n"
  "/basement — вентиляція підвалу: вологість, вентилятор Авто / Вимк / Запуск\n"
  "/heatpump — теплові насоси (House HP, Garage HP): стан, режим, зупинка гарячої води, зсув кривої опалення\n"
  "/today, /week — звіти по енергії (англійською)\n"
  "/lang — English / Українська\n"
  "/weblogin — стан входу у веб-інтерфейс; /weblogin off вимикає його\n\n"
  "Додати кондиціонер, сканувати пульт і записати команди можна на вкладці Split ACs веб-інтерфейсу.";

void tgPendInit(int k, int i) {
  tgPend[k].ac = i; tgPend[k].st = spl[i].st;
  if (tgPend[k].st.temp < 16 || tgPend[k].st.temp > 30) tgPend[k].st.temp = 24;
  if (tgPend[k].st.mode > 4) tgPend[k].st.mode = 1;
  if (tgPend[k].st.fan > 5) tgPend[k].st.fan = 0;
}

String tgPrRow() {   // Boost / Away buttons, or Stop while one runs
  if (prs.m) return tgB(L("⏹ Stop ", "⏹ Зупинити ") + tgPrName(prs.m) + Lc(" and go back", " і повернутись"), "px");
  return tgB(L("🚀 Boost ", "🚀 Турбо ") + String(pr.bm) + Lc(" min", " хв"), "pb") + "," + tgB(L("🏖 Away", "🏖 Нема вдома"), "pa");
}

// Shows screen scr ("m", "st", "b", "bh", "sp", "sp:<i>", "bs", "hp", "td", "wk", "help") as a new message (msgId 0) or in place.
// Texts follow trUk (the user's language); the reports stay in English.
void tgShow(int k, int64_t chat, int32_t msgId, const String &scr, const String &note) {
  String t, kb, back = tgB(L("« Menu", "« Меню"), "m");
  bool html = scr == "td" || scr == "wk";
  if (scr == "st") {
    t = tgStatusTxt();
    kbRow(kb, tgB(L("On", "Увімк"), "on") + "," + tgB(L("Off", "Вимк"), "off"));
    kbRow(kb, tgB(L("Supply −", "Приплив −"), "s-") + "," + tgB(L("Supply +", "Приплив +"), "s+"));
    kbRow(kb, tgB(L("Exhaust −", "Витяжка −"), "e-") + "," + tgB(L("Exhaust +", "Витяжка +"), "e+"));
    kbRow(kb, tgPrRow());
    kbRow(kb, tgB("🌬 ByPass cond", "b") + "," + tgB(L("❄️ Split ACs", "❄️ Кондиціонери"), "sp"));
    if (bs.on || tgHpN())
      kbRow(kb, (bs.on ? tgB(L("💧 Basement", "💧 Підвал"), "bs") : String("")) + (bs.on && tgHpN() ? "," : "") +
                (tgHpN() ? tgHpBtn() : String("")));
    kbRow(kb, tgB(L("🔄 Refresh", "🔄 Оновити"), "st") + "," + back);
  } else if (scr == "b") {
    t = String("🌬 ByPass cond: ") + (ac.on ? Lc("enabled", "увімкнено") : Lc("disabled", "вимкнено"));
    if (ac.on) t += L("\nState: ", "\nСтан: ") + tgAcState();
    t += L("\nRelay 1: ", "\nРеле 1: ") + (relayState[AC_RELAY] ? Lc("closed (bypass on)", "замкнене (байпас увімк)") : Lc("open", "розімкнене"));
    t += L("\n\nDesired room: ", "\n\nБажана в кімнаті: ") + String(ac.tgt) + " °C";
    t += L("\nOutdoor cooler than room by: ≥ ", "\nНадворі холодніше, ніж у кімнаті, на: ≥ ") + String(ac.d) + " °C";
    t += L("\nHysteresis: ", "\nГістерезис: ") + String(ac.hyst) + " °C";
    t += L("\nMin hold time: ", "\nМін. час утримання: ") + String(ac.hold) + Lc(" min", " хв");
    t += L("\nAllowed hours: ", "\nДозволені години: ") + (ac.hrs ? tgHm(ac.from) + "–" + tgHm(ac.to) : L("any time", "будь-коли"));
    kbRow(kb, ac.on ? tgB(L("Disable", "Вимкнути"), "b:off") : tgB(L("Enable", "Увімкнути"), "b:on"));
    kbRow(kb, tgB(L("Desired −", "Бажана −"), "b:t-") + "," + tgB(L("Desired +", "Бажана +"), "b:t+"));
    kbRow(kb, tgB(L("Delta −", "Різниця −"), "b:d-") + "," + tgB(L("Delta +", "Різниця +"), "b:d+"));
    kbRow(kb, tgB(L("Hysteresis −", "Гістерезис −"), "b:h-") + "," + tgB(L("Hysteresis +", "Гістерезис +"), "b:h+"));
    kbRow(kb, tgB(L("Hold −5 min", "Утримання −5 хв"), "b:o-") + "," + tgB(L("Hold +5 min", "Утримання +5 хв"), "b:o+"));
    kbRow(kb, tgB(L("⏰ Allowed hours", "⏰ Дозволені години"), "bh"));
    kbRow(kb, tgB(L("🔄 Refresh", "🔄 Оновити"), "b") + "," + back);
    t += tgUpdated();
  } else if (scr == "bh") {
    t = L("⏰ ByPass cond allowed hours\nFrom ", "⏰ Дозволені години ByPass cond\nВід ") + tgHm(ac.from) + Lc(" to ", " до ") + tgHm(ac.to) +
        (ac.hrs ? L(" (in use)", " (діють)") : L(" (not in use: any time)", " (не діють: будь-коли)"));
    kbRow(kb, tgB(L("From −1 h", "Від −1 год"), "bh:f-") + "," + tgB(L("From +1 h", "Від +1 год"), "bh:f+"));
    kbRow(kb, tgB(L("To −1 h", "До −1 год"), "bh:u-") + "," + tgB(L("To +1 h", "До +1 год"), "bh:u+"));
    kbRow(kb, ac.hrs ? tgB(L("Any time", "Будь-коли"), "bh:x") : tgB(L("Only these hours", "Лише ці години"), "bh:x"));
    kbRow(kb, tgB("« ByPass cond", "b"));
  } else if (scr == "sp") {
    t = L("❄️ Split ACs", "❄️ Кондиціонери");
    int n = 0;
    for (int i = 0; i < SPL_MAX; i++) {
      if (!splUsed(i)) continue;
      n++;
      kbRow(kb, tgB(utf8Cut(String(spl[i].name) + " · " + tgSplLine(i), 100), "sp:" + String(i)));
    }
    t += n ? L("\nTap an AC to open its remote.", "\nНатисніть на кондиціонер, щоб відкрити пульт.")
           : L("\nNo split ACs yet. Add them on the Split ACs tab of the web UI.", "\nКондиціонерів ще немає. Додайте їх на вкладці Split ACs веб-інтерфейсу.");
    kbRow(kb, tgB(L("🔄 Refresh", "🔄 Оновити"), "sp") + "," + back);
  } else if (scr.startsWith("sp:")) {
    int i = scr.substring(3).toInt();
    const SplitUnit &u = spl[i];
    String c = "sp:" + String(i) + ":";
    t = String("❄️ ") + u.name + Lc(" (relay ", " (реле ") + u.relay + ")";
    t += tgCompTxt(i);
    if (u.kind == 1) {
      if (tgPend[k].ac != i) tgPendInit(k, i);
      const TgPend &p = tgPend[k];
      SplitSt s = p.st; s.on = 1;
      t += L("\nSent: ", "\nНадіслано: ") + splStateTxt(u.st);
      t += L("\nOn / Send sends: ", "\nУвімк / Надіслати надішле: ") + splStateTxt(s);
      kbRow(kb, tgB(L("On", "Увімк"), c + "on") + "," + tgB(L("Off", "Вимк"), c + "off"));
      kbRow(kb, tgB(L("Mode: ", "Режим: ") + Lc(SPL_MODE[p.st.mode], SPL_MODE_UK[p.st.mode]) + " ▸", c + "m") + "," +
                tgB(L("Fan: ", "Вент.: ") + Lc(SPL_FAN[p.st.fan], SPL_FAN_UK[p.st.fan]) + " ▸", c + "f"));
      kbRow(kb, tgB(L("Temp −", "Темп. −"), c + "t-") + "," + tgB(String(p.st.temp) + " °C", c + "x") + "," + tgB(L("Temp +", "Темп. +"), c + "t+"));
      kbRow(kb, tgB(L("Swing: ", "Гойдання: ") + (p.st.swing ? Lc("on", "увімк") : Lc("off", "вимк")) + " ▸", c + "w") + "," + tgB(L("📤 Send", "📤 Надіслати"), c + "go"));
    } else if (u.kind == 2) {
      if (splRun[i].last >= 0) t += L("\nLast sent: \"", "\nОстаннє надіслане: \"") + u.cmd[splRun[i].last] + "\"";
      String row; int inRow = 0;
      for (int j = 0; j < u.nCmd; j++) {
        if (inRow) row += ',';
        row += tgB(u.cmd[j], c + "c:" + String(j));
        if (++inRow == 2) { kbRow(kb, row); row = ""; inRow = 0; }
      }
      if (inRow) kbRow(kb, row);
    } else t += L("\nIR not set up. Scan the remote on the Split ACs tab of the web UI.", "\nІЧ не налаштовано. Відскануйте пульт на вкладці Split ACs веб-інтерфейсу.");
    if (u.kind && !splOffCheck(i).length()) {
      t += splRun[i].offSet ? L("\nOff timer: in ", "\nТаймер вимкнення: через ") + tgDur((splRun[i].offAtMs - millis()) / 1000)
                            : L("\nOff timer: not set", "\nТаймер вимкнення: не задано");
      kbRow(kb, tgB(L("Off in 30 min", "Вимк через 30 хв"), c + "o:30") + "," + tgB(L("1 h", "1 год"), c + "o:60") + "," +
                tgB(L("2 h", "2 год"), c + "o:120") + "," + tgB(L("4 h", "4 год"), c + "o:240"));
      if (splRun[i].offSet) kbRow(kb, tgB(L("Cancel off timer", "Скасувати таймер вимкнення"), c + "o:0"));
    }
    kbRow(kb, tgB(L("🔄 Refresh", "🔄 Оновити"), "sp:" + String(i)) + "," + tgB(L("« Split ACs", "« Кондиціонери"), "sp"));
  } else if (scr == "bs") {
    t = L("💧 Basement vent: ", "💧 Вентиляція підвалу: ") +
        (bs.on ? L("enabled", "увімкнено") : L("disabled (enable it on the Basement tab of the web UI)", "вимкнено (увімкніть на вкладці Basement веб-інтерфейсу)"));
    if (bs.on) {
      t += L("\nBasement ", "\nПідвал ") + tgBsSen(bsIn);
      t += L("\nOutdoor  ", "\nНадворі ") + tgBsSen(bsOut);
      t += L("\n\nFan: ", "\n\nВентилятор: ") + (relayState[BS_RELAY] ? Lc("ON", "УВІМК") : Lc("OFF", "ВИМК")) + " · " + tgBsSt(bsSt);
      if (bsSinceMs) t += L(" · for ", " · вже ") + tgDur((millis() - bsSinceMs) / 1000);
      t += "\n" + (trUk ? bsWhyU : bsWhy);
      t += L("\nToday: ", "\nСьогодні: ") + tgDur(bsDay.sec) + (bs.maxDay ? L(" (limit ", " (ліміт ") + tgDur(bs.maxDay * 60UL) + ")" : String(""));
      int m = bsRun ? 2 : bs.mode ? 1 : 0;   // 0 Auto, 1 Off, 2 Run
      const char *mn[] = {Lc("Auto", "Авто"), Lc("Off", "Вимк"), Lc("Run", "Запуск")};
      t += L("\nMode: ", "\nРежим: ") + mn[m];
      kbRow(kb, tgB(String(m == 0 ? "● " : "") + mn[0], "bs:a") + "," + tgB(String(m == 1 ? "● " : "") + mn[1], "bs:o") + "," +
                tgB(String(m == 2 ? "● " : "") + mn[2] + " " + String(bs.runMin) + Lc(" min", " хв"), "bs:r"));
    }
    kbRow(kb, tgB(L("🔄 Refresh", "🔄 Оновити"), "bs") + "," + back);
    t += tgUpdated();
  } else if (scr == "hp" && tgHpN() == 2) {   // both heat pumps read: pick one
    t = L("🔥 Heat pumps", "🔥 Теплові насоси");
    String row;
    for (int i = 0; i < WPM_N; i++) {
      WpmUse u(i);
      t += "\n\n" + String(wpm.name) + ": " + tgHpLine();
      row += String(i ? "," : "") + tgB("🔥 " + String(wpm.name), "hp" + String(i));
    }
    kbRow(kb, row);
    kbRow(kb, tgB(L("🔄 Refresh", "🔄 Оновити"), "hp") + "," + back);
    t += tgUpdated();
  } else if (scr == "hp" || scr == "hp0" || scr == "hp1") {
    int hi = scr == "hp1" ? 1 : scr == "hp0" ? 0 : (wpmP[1].cfg.on && !wpmP[0].cfg.on ? 1 : 0);
    WpmUse u(hi);
    String pre = "hp:" + String(hi) + ":";
    t = tgHpText();
    if (wpm.on && wpmLink) {
      int m = wpmReg(134);
      auto mb = [&](int i, const String &extra) { return tgB(String(m == i ? "● " : "") + Lc(WPM_MODE_TG[i], WPM_MODE_UK[i]) + extra, pre + "m:" + String(i)); };
      int vd = wpmROk[136] && wpmR[136] ? wpmR[136] : 14, ph = wpmROk[135] && wpmR[135] ? wpmR[135] : 4;
      kbRow(kb, mb(1, "") + "," + mb(0, ""));
      kbRow(kb, mb(3, " " + String(ph) + Lc(" h", " год")) + "," + mb(2, " " + String(vd) + Lc(" d", " дн")));
      kbRow(kb, wpmCoil(125) == 1 ? tgB(L("▶️ Resume hot water", "▶️ Відновити гарячу воду"), pre + "d:0") : tgB(L("⛔ Stop hot water", "⛔ Зупинити гарячу воду"), pre + "d:1"));
      kbRow(kb, tgB(L("Shift −1 K", "Зсув −1 K"), pre + "s-") + "," + tgB(L("Shift +1 K", "Зсув +1 K"), pre + "s+"));
      kbRow(kb, tgB(L("Hot water −1 °C", "Гаряча вода −1 °C"), pre + "w-") + "," + tgB(L("Hot water +1 °C", "Гаряча вода +1 °C"), pre + "w+"));
    }
    kbRow(kb, tgB(L("🔄 Refresh", "🔄 Оновити"), "hp" + String(hi)) + "," +
              (tgHpN() == 2 ? tgB(L("⬅️ Heat pumps", "⬅️ Теплові насоси"), "hp") : back));
    t += tgUpdated();
  } else if (scr == "td" || scr == "wk") {
    bool uk = trUk;
    trUk = false;   // the reports are in English only
    t = scr == "td" ? tgReportToday() : tgReportWeek();
    trUk = uk;
    kbRow(kb, tgB(L("📊 Today", "📊 Сьогодні"), "td") + "," + tgB(L("📅 Week", "📅 Тиждень"), "wk"));
    kbRow(kb, back);
  } else if (scr == "help") {
    t = trUk ? TG_HELP_UK : TG_HELP;
    kbRow(kb, back);
  } else {   // main menu
    t = L("🏠 HRV controller", "🏠 Контролер рекуператора");
    if (regOk[R_POWER]) t += unitOn() ? Lc(" · 🟢 on", " · 🟢 увімк") : Lc(" · ⚪ off", " · ⚪ вимк");
    else if (!linkOk) t += Lc(" · ⚠️ no link", " · ⚠️ немає зв'язку");
    t += L("\nRoom ", "\nКімната ") + tgTemp(R_RA) + Lc(" · Outdoor ", " · Надворі ") + tgTemp(R_FR);
    if (prs.m) t += "\n" + (prs.m == 1 ? L("🚀 Boost · ", "🚀 Турбо · ще ") + tgDur(prLeft()) + Lc(" left", "") : L("🏖 Away", "🏖 Нема вдома"));
    kbRow(kb, tgB(L("📋 Status", "📋 Стан"), "st"));
    kbRow(kb, tgPrRow());
    kbRow(kb, tgB("🌬 ByPass cond", "b") + "," + tgB(L("❄️ Split ACs", "❄️ Кондиціонери"), "sp"));
    if (bs.on || tgHpN())
      kbRow(kb, (bs.on ? tgB(L("💧 Basement", "💧 Підвал"), "bs") : String("")) + (bs.on && tgHpN() ? "," : "") +
                (tgHpN() ? tgHpBtn() : String("")));
    kbRow(kb, tgB(L("📊 Today", "📊 Сьогодні"), "td") + "," + tgB(L("📅 Week", "📅 Тиждень"), "wk"));
    kbRow(kb, tgB(L("❓ Help", "❓ Довідка"), "help") + "," + tgB(L("🇺🇦 Українська", "🇬🇧 English"), "lg"));
  }
  if (note.length()) t = (html ? hEsc(note) : note) + "\n\n" + t;
  tgScreenOutH(chat, msgId, utf8Cut(t, 4000), kb, html);
}

// ---- actions (buttons and commands). They return a short result for the button toast or the reply ("" = nothing to say).
String tgPower(bool on, const String &src) {
  if (!linkOk) return L("No link to the unit", "Немає зв'язку з установкою");
  if (!ctlPower(on, src.c_str())) return L("Failed: ", "Помилка: ") + mbLastErr;
  return on ? L("Unit switched on", "Установку увімкнено") : L("Unit switched off", "Установку вимкнено");
}

String tgSpeed(int s, int e, const String &src) {
  if (!linkOk) return L("No link to the unit", "Немає зв'язку з установкою");
  s = constrain(s, 0, 10); e = constrain(e, 0, 10);
  String v = L("supply ", "приплив ") + String(s) + Lc(" / exhaust ", " / витяжка ") + String(e);
  if (s == supLvl() && e == exhLvl()) return L("Already at ", "Вже ") + v;
  if (!ctlSpeeds(s, e, src.c_str())) return L("Failed: ", "Помилка: ") + mbLastErr;
  return L("Speed: ", "Швидкість: ") + v;
}

String tgPreset(int m, const String &src) {   // m 1 boost, 2 away, 0 stop
  if (!m) {
    if (!prs.m) return L("No Boost or Away running", "Турбо чи Нема вдома не працюють");
    if (!linkOk) return L("No link to the unit", "Немає зв'язку з установкою");
    int was = prs.m;
    prEnd(true, src.c_str());
    return String(tgPrName(was)) + Lc(" stopped, back to ", " зупинено, назад до ") + (prs.pOn ? Lc("ON", "УВІМК") : Lc("OFF", "ВИМК"));
  }
  String e = prStart(m, src.c_str());
  if (e.length()) return L("Failed: ", "Помилка: ") + e;
  return m == 1 ? L("Boost for ", "Турбо на ") + tgDur(pr.bm * 60UL) : L("Away: low speed until stopped", "Нема вдома: низька швидкість до зупинки");
}

String tgBypass(const String &d, const String &src) {   // d = "on", "off", "t+", ... "f+", "u-", "x"
  AcCfg a = ac;
  if (d == "on") a.on = 1;
  else if (d == "off") a.on = 0;
  else if (d == "t+") a.tgt++;
  else if (d == "t-") a.tgt--;
  else if (d == "d+") a.d++;
  else if (d == "d-") a.d = a.d > 0 ? a.d - 1 : 0;
  else if (d == "h+") a.hyst++;
  else if (d == "h-") a.hyst = a.hyst > 0 ? a.hyst - 1 : 0;
  else if (d == "o+") a.hold += 5;
  else if (d == "o-") a.hold = a.hold >= 5 ? a.hold - 5 : 0;
  else if (d == "f+") a.from = (a.from + 60) % 1440;
  else if (d == "f-") a.from = (a.from + 1380) % 1440;
  else if (d == "u+") a.to = (a.to + 60) % 1440;
  else if (d == "u-") a.to = (a.to + 1380) % 1440;
  else if (d == "x") a.hrs = !a.hrs;
  else return "";
  String e = acApply(a, src.c_str());
  return e.length() ? L("Not saved: ", "Не збережено: ") + e : L("Saved", "Збережено");
}

// d = "on", "off", "m", "f", "t+", "t-", "w", "go", "x", "c:<n>", "o:<min>"
String tgSplit(int k, int i, const String &d, const String &src) {
  SplitUnit &u = spl[i];
  if (tgPend[k].ac != i) tgPendInit(k, i);
  TgPend &p = tgPend[k];
  if (d.startsWith("o:")) {
    uint32_t m = d.substring(2).toInt();
    String e = m ? splOffCheck(i) : String("");
    if (e.length()) return L("Off timer: ", "Таймер вимкнення: ") + e;
    splOffTimer(i, m * 60, src.c_str());
    return m ? L("Off in ", "Вимкнення через ") + tgDur(m * 60) : L("Off timer cancelled", "Таймер вимкнення скасовано");
  }
  if (d.startsWith("c:")) {
    int c = d.substring(2).toInt();
    if (u.kind != 2 || c < 0 || c >= u.nCmd) return L("No such command", "Немає такої команди");
    return splSendCmd(i, c, src.c_str()) ? L("Sent \"", "Надіслано \"") + u.cmd[c] + "\"" : L("Recorded command cannot be read", "Не вдається прочитати записану команду");
  }
  if (u.kind != 1) return "";
  if (d == "m") p.st.mode = (p.st.mode + 1) % 5;
  else if (d == "f") p.st.fan = (p.st.fan + 1) % 6;
  else if (d == "t+") p.st.temp = min(30, p.st.temp + 1);
  else if (d == "t-") p.st.temp = max(16, p.st.temp - 1);
  else if (d == "w") p.st.swing = !p.st.swing;
  else if (d == "on" || d == "go" || d == "off") {
    SplitSt s = d == "off" ? u.st : p.st;
    s.on = d != "off";
    if (!splSendState(i, s, src.c_str())) return protoName(u.proto) + Lc(" cannot build this command", ": не вдається сформувати цю команду");
    return L("Sent: ", "Надіслано: ") + splStateTxt(s);
  }
  return "";
}

// ---- incoming
void tgCallback(int k, int64_t chat, int32_t msgId, const String &cbId, const String &d) {
  String src = String("TG ") + tg.name[k], toast, scr = d, note;
  bool late = false;
  if (d == "fr") {   // [Filter replaced] under the reminder
    filtReset(src.c_str());
    tgAnswer(cbId, L("Filter hours reset", "Лічильник фільтра скинуто"));
    tgScreenOut(chat, msgId, L("✅ Filter replaced, counting from zero (", "✅ Фільтр замінено, відлік з нуля (") + tg.name[k] + ")", "");
    return;
  }
  if (d == "lg") {   // language of this user
    bool uk = !trUk;
    if (!tgSetUk(tgUid, uk)) toast = "Too many users chose Ukrainian / Забагато користувачів з українською";
    else { trUk = uk; toast = L("Language: English", "Мова: українська"); }
    scr = "m";
  }
  if (d == "on" || d == "off") { toast = tgPower(d == "on", src); scr = "st"; }
  else if (d == "pb" || d == "pa" || d == "px") { toast = tgPreset(d == "pb" ? 1 : d == "pa" ? 2 : 0, src); scr = "st"; }
  else if (d.length() == 2 && (d[0] == 's' || d[0] == 'e') && (d[1] == '+' || d[1] == '-')) {
    int s = supLvl() >= 0 ? supLvl() : des.sup, e = exhLvl() >= 0 ? exhLvl() : des.exh, st = d[1] == '+' ? 1 : -1;
    if (d[0] == 's') s += st; else e += st;
    toast = (s < 0 || s > 10 || e < 0 || e > 10) ? L("Already at the limit", "Вже на межі") : tgSpeed(s, e, src);
    scr = "st";
  } else if (d.startsWith("b:")) { toast = tgBypass(d.substring(2), src); scr = "b"; }
  else if (d.startsWith("bh:")) { toast = tgBypass(d.substring(3), src); scr = "bh"; }
  else if (d.startsWith("bs:")) {
    char c = d.length() > 3 ? d[3] : 0;
    String e = c == 'a' || c == 'o' || c == 'r' ? bsSetMode(c == 'a' ? 0 : c == 'o' ? 1 : 2, 0, src.c_str()) : String("");
    if (!e.length()) { bool uk = trUk; trUk = false; bsTick(); trUk = uk; }   // apply now, so the screen shows the new state (alerts stay English)
    toast = e.length() ? L("Failed: ", "Помилка: ") + e : c == 'a' ? L("Basement fan: Auto", "Вентилятор підвалу: Авто") : c == 'o' ? L("Basement fan: Off", "Вентилятор підвалу: Вимк")
          : L("Basement fan on for ", "Вентилятор підвалу увімкнено на ") + String(bs.runMin) + Lc(" min", " хв");
    scr = "bs";
  }
  else if (d.startsWith("hp:")) {
    String a = d.substring(3);
    int hi = 0;
    if (a.length() > 1 && (a[0] == '0' || a[0] == '1') && a[1] == ':') { hi = a[0] - '0'; a = a.substring(2); }
    { WpmUse u(hi); toast = tgHp(a, src); }
    scr = "hp" + String(hi);
  }
  else if (d.startsWith("sp:")) {
    int c = d.indexOf(':', 3), i = d.substring(3, c < 0 ? d.length() : c).toInt();
    if (i < 0 || i >= SPL_MAX || !splUsed(i)) { toast = L("This AC is not set up any more", "Цей кондиціонер уже не налаштований"); scr = "sp"; }
    else {
      scr = "sp:" + String(i);
      if (c < 0) tgPendInit(k, i);   // opening the remote starts from the last sent state
      else {
        uint32_t tx = splRun[i].txMs; bool was = splRun[i].tx;
        toast = tgSplit(k, i, d.substring(c + 1), src);
        if (splRun[i].tx && (!was || splRun[i].txMs != tx)) {   // an IR command went out: keep it in the message
          note = "📤 " + toast;
          if (timeValid()) { struct tm tm; localTm(nowT(), tm); char b[16]; snprintf(b, sizeof b, " · %02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec); note += b; }
          late = true;
        }
      }
    }
  }
  tgAnswer(cbId, toast);
  tgShow(k, chat, msgId, scr, note);
  // after an IR send the message changes 1.5 s later, so the toast stays readable first
  if (late && tgQLen) tgQ[(tgQHead + tgQLen - 1) % TG_QN].dueMs = millis() + 1500;
}

void tgCommand(int k, const String &text) {   // k = index of the allowed chat
  addLog("TG %s: %s", tg.name[k], utf8Cut(text, 60).c_str());
  String t = text, cmd, arg, src = String("TG ") + tg.name[k];
  t.trim();
  int sp = t.indexOf(' ');
  cmd = sp > 0 ? t.substring(0, sp) : t;
  arg = sp > 0 ? t.substring(sp + 1) : String("");
  arg.trim();
  int at = cmd.indexOf('@');   // "/status@MyBot" in groups
  if (at > 0) cmd = cmd.substring(0, at);
  cmd.toLowerCase();
  int64_t chat = tg.chat[k];
  if (cmd == "/start") tgShow(k, chat, 0, "m", L("Hi ", "Привіт, ") + tg.name[k] + "!");
  else if (cmd == "/lang") {
    bool uk = !trUk;
    if (!tgSetUk(tgUid, uk)) tgShow(k, chat, 0, "m", "Too many users chose Ukrainian / Забагато користувачів з українською");
    else { trUk = uk; tgShow(k, chat, 0, "m", L("Language: English", "Мова: українська")); }
  }
  else if (cmd == "/menu") tgShow(k, chat, 0, "m", "");
  else if (cmd == "/status") tgShow(k, chat, 0, "st", "");
  else if (cmd == "/on" || cmd == "/off") tgShow(k, chat, 0, "st", tgPower(cmd == "/on", src));
  else if (cmd == "/speed") {
    int s = -1, e = -1;
    if (sscanf(arg.c_str(), "%d %d", &s, &e) < 1 || s < 0 || s > 10 || (e != -1 && (e < 0 || e > 10)))
      tgShow(k, chat, 0, "st", L("Use /speed 5 (both fans) or /speed 5 4 (supply, exhaust), levels 0–10.",
                                 "Пишіть /speed 5 (обидва вентилятори) або /speed 5 4 (приплив, витяжка), рівні 0–10."));
    else tgShow(k, chat, 0, "st", tgSpeed(s, e < 0 ? s : e, src));
  }
  else if (cmd == "/boost") tgShow(k, chat, 0, "st", tgPreset(1, src));
  else if (cmd == "/away") tgShow(k, chat, 0, "st", tgPreset(2, src));
  else if (cmd == "/stop") tgShow(k, chat, 0, "st", tgPreset(0, src));
  else if (cmd == "/bypass") tgShow(k, chat, 0, "b", "");
  else if (cmd == "/split") tgShow(k, chat, 0, "sp", "");
  else if (cmd == "/basement") tgShow(k, chat, 0, "bs", "");
  else if (cmd == "/heatpump") tgShow(k, chat, 0, "hp", "");
  else if (cmd == "/today") tgShow(k, chat, 0, "td", "");
  else if (cmd == "/week") tgShow(k, chat, 0, "wk", "");
  else if (cmd == "/help") tgShow(k, chat, 0, "help", "");
  else if (cmd == "/weblogin") {   // also the way back in after a forgotten password
    arg.toLowerCase();
    if (arg == "off" && auth.on) { auth.on = 0; saveAuth(); addLog("%s: web login disabled", src.c_str()); }
    String t = auth.on ? L("🔐 Web login is on (user ", "🔐 Вхід у веб-інтерфейс увімкнено (користувач ") + String(auth.user) +
                         L("). /weblogin off turns it off.", "). /weblogin off вимикає його.")
                       : L("🔓 Web login is off. Turn it on on the Advanced / Modbus tab of the web UI.",
                           "🔓 Вхід у веб-інтерфейс вимкнено. Увімкнути можна на вкладці Advanced / Modbus веб-інтерфейсу.");
    tgShow(k, chat, 0, "m", t);
  }
  else tgShow(k, chat, 0, "m", L("Use the buttons below or the Menu button.", "Користуйтеся кнопками нижче або кнопкою Menu."));
}

void tgUpdate(const String &r, int u) {
  int m = jKey(r, u, "message"), cq = -1;
  if (m < 0) { cq = jKey(r, u, "callback_query"); if (cq < 0) return; m = jKey(r, cq, "message"); }
  int64_t chat = jInt(r, jKey(r, jKey(r, m, "chat"), "id"));
  tgUpdMs = millis();
  int k = tgChatIdx(chat);
  if (k < 0) {
    if (cq >= 0) { tgAnswer(jStr(r, jKey(r, cq, "id")), "Not allowed"); return; }
    String from = jStr(r, jKey(r, jKey(r, m, "from"), "first_name"));
    if (chat != tgRejId) addLog("Telegram: ignored a message from %s (chat %s)", from.c_str(), i64s(chat).c_str());
    tgRejId = chat; tgRejName = utf8Cut(from.length() ? from : i64s(chat), TG_NAME - 1); tgRejMs = millis();
    return;
  }
  tgActiveMs = millis();
  // the user who wrote or pressed the button (a callback's message is the bot's own), for the language
  tgUid = jInt(r, jKey(r, jKey(r, cq >= 0 ? cq : m, "from"), "id"));
  trUk = tgIsUk(tgUid);
  if (cq >= 0) tgCallback(k, chat, (int32_t)jInt(r, jKey(r, m, "message_id")), jStr(r, jKey(r, cq, "id")), jStr(r, jKey(r, cq, "data")));
  else {
    String text = jStr(r, jKey(r, m, "text"));
    if (text.length()) tgCommand(k, text);
  }
  trUk = false; tgUid = 0;
}

void tgGetUpdates() {
  // After boot or a token change, take only the newest update and skip it: old commands must not run late.
  String r, q = String("?timeout=0&limit=") + (tgFresh ? "1&offset=-1" : "5&offset=" + i64s(tgOffset));
  int code = tgApi("getUpdates", q, "", r);
  if (!tgReplyOk(code, r, "getUpdates")) return;
  int a = jKey(r, 0, "result"), n = r.length();
  if (a >= 0 && r[a] == '[') {
    for (int i = jWs(r, a + 1); i < n && r[i] == '{';) {
      int e = jSkip(r, i);
      if (e < 0) break;
      int64_t id = jInt(r, jKey(r, i, "update_id"));
      if (id >= tgOffset) tgOffset = id + 1;
      if (!tgFresh) tgUpdate(r, i);
      i = jWs(r, e);
      if (i < n && r[i] == ',') i = jWs(r, i + 1);
    }
  }
  tgFresh = false;
}

void tgBegin() {
  tgTls.setCACert(TG_CA);
  tgTls.setHandshakeTimeout(5);   // s
  tgHttp.setReuse(true);
  tgHttp.setConnectTimeout(3000);
  tgHttp.setTimeout(3000);
  for (int i = 0; i < TG_CHATS; i++) tgPend[i].ac = -1;
}

void tgTick() {
  if (!tg.on) { tgSt = 0; return; }
  if (!tg.tok[0]) { tgSt = 1; return; }   // polls without chats too, so a first message shows up for Add
  if (tgSt < 2) tgSt = 2;
  uint32_t now = millis();
  if ((int32_t)(now - tgNextMs) < 0 || pollNow) return;   // backing off, or a Modbus poll / write goes first
  if (!ETH.linkUp() || !ETH.hasIP()) return;
  if (tgCmdsDue) { tgCmdsDue = false; tgRegisterCommands(); }
  if (tgQLen && (!tgQ[tgQHead].dueMs || (int32_t)(now - tgQ[tgQHead].dueMs) >= 0)) { tgSendNext(); return; }   // one request per pass
  // poll every second for a minute after the last message or button press, so buttons answer quickly
  uint32_t every = tgActiveMs && now - tgActiveMs < 60000 ? 1000 : tg.poll * 1000UL;
  if (now - tgPollMs >= every) { tgPollMs = now; tgGetUpdates(); }
}

// ============================================================ notifications (Telegram)
// Events add lines with tnAlert / tnClear / tnLine; lines that come within 3 s of each other go out as one message,
// only to the chats with Alerts on (tn.al). Nothing is collected while the bot is off.
bool tnReady() { return tg.on && tg.tok[0] && (tn.al & 0x3FF); }

void tgQueueAlerts(const String &text, const String &kb) {
  for (int i = 0; i < TG_CHATS; i++) if (tg.chat[i] && (tn.al & (1 << i))) tgScreenOut(tg.chat[i], 0, text, kb);
}

void tnLine(const String &line) {
  if (!tnReady()) return;
  String l = line;
  if (timeValid()) { struct tm tm; localTm(nowT(), tm); l += " · " + tgHm(tm.tm_hour * 60 + tm.tm_min); }
  if (tnBuf.length()) tnBuf += '\n';
  tnBuf += l;
  tnBufMs = millis();
  addLog("Notify: %s", utf8Cut(line, 80).c_str());
}

// An alert: at most once per tg.rate minutes for the same key (0 = no limit). Returns false when held back.
bool tnAlert(int key, const String &line) {
  uint32_t now = millis();
  if (!tnReady()) return false;
  if (tg.rate && tnLastMs[key] && now - tnLastMs[key] < tg.rate * 60000UL) return false;
  tnLastMs[key] = now; tnOpen[key] = true;
  tnLine(line);
  return true;
}

// The matching "back to normal" line, only after the alert itself went out
void tnClear(int key, const String &line) {
  if (!tnOpen[key]) return;
  tnOpen[key] = false;
  tnLine(line);
}

const char *resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_EXT: return "reset pin";
    case ESP_RST_SW: return "software restart";
    case ESP_RST_PANIC: return "crash (panic)";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout (supply voltage dropped)";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    default: return "unknown";
  }
}

String filtTxt() { return String(filt.runMin / 60) + " h of " + String(tn.filtH) + " h"; }

void filtReset(const char *src) {
  filt.runMin = 0; filt.resetT = timeValid() ? nowT() : 0;
  saveFilt();
  tnFiltMs = 0;
  addLog("%s: filter hours reset", src);
}

// After every poll: sensors and temperature thresholds
void tnPoll() {
  if (!linkOk) return;
  uint32_t now = millis();
  // sensor error: R12..R15 missing or out of range, or an error bit in R20
  String bad;
  const int R[] = {R_RA, R_OA, R_SA, R_FR};
  const char *const N[] = {"room RA", "exhaust OA", "supply SA", "outdoor FR"};
  for (int i = 0; i < 4; i++) {
    float v = tempOf(R[i]);
    if (isnan(v) || v <= -40 || v > 100) { if (bad.length()) bad += ", "; bad += N[i]; }
  }
  if (regOk[R_ERR] && regs[R_ERR]) {
    uint16_t e = regs[R_ERR];
    if (bad.length()) bad += ", ";
    bad += "unit reports";
    if (e & ERR_OUT) bad += " outdoor sensor";
    if (e & ERR_DEF) bad += " defrost sensor";
    if (e & ERR_ROOM) bad += " room sensor";
    if (e & ERR_EEPROM) bad += " EEPROM";
    bad += " (R20 = " + String(e) + ")";
  }
  if (bad.length()) {
    if (!tnSensBadMs) tnSensBadMs = now;
    if (tg.evSens && !tnOpen[TN_SENS] && now - tnSensBadMs >= tg.sensMin * 60000UL)
      tnAlert(TN_SENS, "⚠️ Sensor error for " + tgDur((now - tnSensBadMs) / 1000) + ": " + bad);
  } else {
    tnSensBadMs = 0;
    tnClear(TN_SENS, "✅ Temperature sensors OK again");
  }
  // thresholds, while the unit runs (with no airflow the sensors show the air standing in the unit); 1 °C hysteresis
  if (!unitOn()) return;
  float sa = tempOf(R_SA), ra = tempOf(R_RA);
  if (!isnan(sa) && sa > -40) {
    if (sa < tg.frostT) { if (tg.evFrost && !tnOpen[TN_FROST]) tnAlert(TN_FROST, "🥶 Frost risk: supply air " + tgTemp(R_SA) + " (below " + String(tg.frostT) + " °C)"); }
    else if (sa >= tg.frostT + 1) tnClear(TN_FROST, "✅ Supply air back to " + tgTemp(R_SA));
  }
  if (!isnan(ra) && ra > -40) {
    if (ra > tg.hotT) { if (tg.evHot && !tnOpen[TN_HOT]) tnAlert(TN_HOT, "🔥 Hot room: return air " + tgTemp(R_RA) + " (above " + String(tg.hotT) + " °C)"); }
    else if (ra <= tg.hotT - 1) tnClear(TN_HOT, "✅ Room back to " + tgTemp(R_RA));
  }
}

void tnTick() {
  uint32_t now = millis();
  tgRepTick();
  if (tnBootDue && tnReady() && (timeValid() || now > 90000)) {   // wait for NTP so the line has the right time
    tnBootDue = false;
    if (tg.evBoot) tnLine(String("🔄 Controller restarted: ") + resetReason() + " · firmware " + __DATE__ + " " + __TIME__);
  }
  if (now - tnMinMs >= 60000) {   // once a minute: filter hours, health
    tnMinMs = now;
    if (unitOn()) { filt.runMin++; if (filt.runMin % 30 == 0) saveFilt(); }
    if (tn.evFilt && tnReady() && filt.runMin >= tn.filtH * 60UL && (!tnFiltMs || now - tnFiltMs >= 86400000UL)) {
      tnFiltMs = now;
      String kb; kbRow(kb, tgB("✅ Filter replaced", "fr"));
      tgQueueAlerts("🧽 Time to change the filter: the unit ran " + filtTxt() + ".\nPress the button after changing it.", kb);
      addLog("Notify: filter reminder (%s)", filtTxt().c_str());
    }
    uint32_t heap = ESP.getFreeHeap();
    int fsPct = fsOk && LittleFS.totalBytes() ? (int)(LittleFS.usedBytes() * 100ULL / LittleFS.totalBytes()) : 0;
    if (heap < 30000 || fsPct > 90) {
      if (tn.evHealth && !tnOpen[TN_HEALTH])
        tnAlert(TN_HEALTH, "⚠️ Controller health: free memory " + String(heap / 1024) + " KB, storage " + String(fsPct) + " % full");
    } else if (heap > 40000 && fsPct < 85) tnClear(TN_HEALTH, "✅ Controller health OK: free memory " + String(heap / 1024) + " KB, storage " + String(fsPct) + " % full");
  }
  if (tnBuf.length() && now - tnBufMs >= 3000) {
    tgQueueAlerts(utf8Cut(tnBuf, 4000), "");
    tnBuf = "";
  }
}

// ============================================================ history storage
void pathMin(char *b, uint32_t t)  { struct tm tm; localTm(t, tm); sprintf(b, "/m/%04d%02d%02d.bin", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday); }
void pathHour(char *b, uint32_t t) { struct tm tm; localTm(t, tm); sprintf(b, "/h/%04d%02d.bin", tm.tm_year + 1900, tm.tm_mon + 1); }
void pathDay(char *b, uint32_t t)  { struct tm tm; localTm(t, tm); sprintf(b, "/d/%04d.bin", tm.tm_year + 1900); }

Sample fromMin(const MinRec &r) {
  return {r.t, fromI16(r.room), fromI16(r.out), fromI16(r.exh), fromI16(r.sup), 1, r.kept / 10.0f, r.lost / 10.0f, r.fan / 100.0f};
}
Sample fromHour(const HourRec &r) {
  return {r.t, fromI16(r.room), fromI16(r.out), fromI16(r.exh), fromI16(r.sup), (float)r.n, (float)r.kept, (float)r.lost, r.fan / 10.0f};
}
Sample fromDay(const DayRec &r) {
  return {r.t, fromI16(r.room), fromI16(r.out), fromI16(r.exh), fromI16(r.sup), (float)r.n, (float)r.kept, (float)r.lost, r.fan / 10.0f};
}

// Reads fixed-size records (first field uint32 t, sorted by t, at most 64 bytes) with t0 <= t < t1.
// Only whole records count (size / sz), so a partial record at the end of a damaged file is ignored.
void readRecs(HistFs &h, const char *path, size_t sz, uint32_t t0, uint32_t t1, const RecCb &cb) {
  if (sz > 64 || !h.ok || !h.fs->exists(path)) return;
  File f = h.fs->open(path, "r");
  if (!f) return;
  size_t cnt = f.size() / sz, lo = 0, hi = cnt;
  uint8_t one[64];
  while (lo < hi) {
    size_t mid = (lo + hi) / 2;
    f.seek(mid * sz);
    f.read(one, sz);
    uint32_t t; memcpy(&t, one, 4);
    if (t < t0) lo = mid + 1; else hi = mid;
  }
  f.seek(lo * sz);
  uint8_t buf[32 * 28];
  size_t per = sizeof buf / sz, left = cnt - lo;
  while (left) {
    size_t got = f.read(buf, min(per, left) * sz) / sz;
    if (!got) break;
    left -= got;
    for (size_t i = 0; i < got; i++) {
      uint32_t t; memcpy(&t, buf + i * sz, 4);
      if (t >= t1) { f.close(); return; }
      if (t >= t0) cb(buf + i * sz);
    }
  }
  f.close();
}

void eachMin(uint32_t t0, uint32_t t1, const SampleCb &cb) {
  if (fsOk) {
    char p[24];
    for (uint32_t d = dayStartOf(t0); d < t1; d = nextDay(d)) {
      pathMin(p, d);
      readRecs(FM, p, sizeof(MinRec), t0, t1, [&](const uint8_t *b) { MinRec r; memcpy(&r, b, sizeof r); if (r.flags & 1) cb(fromMin(r)); });
    }
  }
  // flags bit 0 = unit on; minutes with the unit off (only in records from before they stopped being written) are skipped
  for (int i = 0; i < minBufN; i++)
    if (minBuf[i].t >= t0 && minBuf[i].t < t1 && (minBuf[i].flags & 1)) cb(fromMin(minBuf[i]));
}

void eachHourFiles(uint32_t t0, uint32_t t1, const SampleCb &cb) {
  if (!fsOk) return;
  char p[24];
  for (uint32_t m = monthStartOf(t0); m < t1; m = nextMonth(m)) {
    pathHour(p, m);
    readRecs(FM, p, sizeof(HourRec), t0, t1, [&](const uint8_t *b) { HourRec r; memcpy(&r, b, sizeof r); cb(fromHour(r)); });
  }
}

// Hours from files, plus the hours not yet rolled up (built from minute records)
void eachHour(uint32_t t0, uint32_t t1, const SampleCb &cb) {
  eachHourFiles(t0, t1, cb);
  uint32_t now = nowT(), curH = now - now % 3600;
  uint32_t h = lastHourDone ? lastHourDone + 3600 : curH;
  if (h < curH - 2 * 3600) h = curH - 2 * 3600;
  for (; h <= curH; h += 3600) {
    if (h < t0 || h >= t1) continue;
    Agg a;
    eachMin(h, h + 3600, [&](const Sample &s) { a.add(s); });
    if (a.w > 0) cb(a.get(h));
  }
}

// Days from files, plus today (built from hours)
void eachDay(uint32_t t0, uint32_t t1, const SampleCb &cb) {
  if (fsOk) {
    char p[24];
    for (uint32_t y = yearStartOf(t0); y < t1; y = nextYear(y)) {
      pathDay(p, y);
      readRecs(FM, p, sizeof(DayRec), t0, t1, [&](const uint8_t *b) { DayRec r; memcpy(&r, b, sizeof r); cb(fromDay(r)); });
    }
  }
  uint32_t today = dayStartOf(nowT());
  uint32_t d = lastDayDone ? nextDay(lastDayDone) : today;
  for (; d <= today; d = nextDay(d)) {
    if (d < t0 || d >= t1) continue;
    Agg a;
    eachHour(d, nextDay(d), [&](const Sample &s) { a.add(s); });
    if (a.w > 0) cb(a.get(d));
  }
}

void flushMin() {
  if (fsOk) {
    char p[24];
    for (int i = 0; i < minBufN; i++) { pathMin(p, minBuf[i].t); appendRec(FM, p, &minBuf[i], sizeof(MinRec)); }
  }
  minBufN = 0;
}

// Free bytes on a file system; usedBytes() walks the file system, so it is cached for a minute
size_t fsFree(HistFs &h) {
  if (!h.freeMs || millis() - h.freeMs > 60000) {
    size_t tot = h.fs->totalBytes(), used = h.fs->usedBytes();
    h.freeB = tot > used ? tot - used : 0; h.freeMs = millis();
  }
  return h.freeB;
}

// Appends one record. Below STO_STOP free nothing is written (logged once an hour): a partial record would
// misalign every later record in the file. A short write is cut back to whole records.
bool appendRec(HistFs &h, const char *path, const void *r, size_t sz) {
  if (!h.ok) return false;
  if (fsFree(h) < STO_STOP) {
    if (!h.stopLogMs || millis() - h.stopLogMs >= 3600000UL) {
      h.stopLogMs = millis();
      addLog("Storage: only %u KB free on %s flash, history is not written", (unsigned)(fsFree(h) / 1024), h.name);
    }
    return false;
  }
  File f = h.fs->open(path, "a");
  if (!f) { addLog("Cannot write %s (%s flash)", path, h.name); return false; }
  size_t before = f.size(), w = f.write((const uint8_t *)r, sz);
  f.close();
  h.freeB -= min(h.freeB, sz);
  if (w == sz) return true;
  addLog("Storage: short write to %s (%u of %u bytes)", path, (unsigned)w, (unsigned)sz);
  if (w && truncate((String(h.base) + path).c_str(), before - before % sz) != 0) addLog("Storage: cannot cut back %s", path);
  return false;
}

uint32_t lastRecT(HistFs &h, const char *dir, size_t sz) {
  if (!h.ok) return 0;
  File root = h.fs->open(dir);
  if (!root || !root.isDirectory()) return 0;
  String best;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    String nm = f.name();
    if (nm > best) best = nm;
  }
  if (!best.length()) return 0;
  String p = String(dir) + "/" + best;
  File f = h.fs->open(p, "r");
  if (!f || f.size() < sz) return 0;
  f.seek((f.size() / sz - 1) * sz);
  uint32_t t = 0; f.read((uint8_t *)&t, 4); f.close();
  return t;
}

// Removes files whose name (as a number) is below keepFrom; keepFrom < 0 = low-space mode: removes only the oldest
// file, and never the newest (the one being written). Returns the number removed; last = path of the last one.
int deleteOlder(HistFs &h, const char *dir, long keepFrom, String &last) {
  File root = h.fs->open(dir);
  if (!root || !root.isDirectory()) return 0;
  std::vector<String> names;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) names.push_back(f.name());
  root.close();
  std::sort(names.begin(), names.end());
  int n = 0;
  for (size_t i = 0; i < names.size(); i++) {
    if (keepFrom < 0 && i + 1 == names.size()) break;
    if (keepFrom >= 0 && names[i].toInt() >= keepFrom) continue;
    last = String(dir) + "/" + names[i];
    h.fs->remove(last);
    addLog("History: removed %s", last.c_str());
    n++;
    if (keepFrom < 0) break;
  }
  return n;
}

void rmFiles(HistFs &h, const char *dir) {
  if (!h.ok) return;
  File root = h.fs->open(dir);
  std::vector<String> names;
  if (root && root.isDirectory())
    for (File f = root.openNextFile(); f; f = root.openNextFile()) names.push_back(f.name());
  root.close();
  for (auto &nm : names) h.fs->remove(String(dir) + "/" + nm);
  h.freeMs = 0;
}

long histKey(uint32_t t, uint8_t kind) {   // file name number of the file that holds time t
  struct tm tm; localTm(t, tm);
  long y = tm.tm_year + 1900;
  return kind == 0 ? y * 10000L + (tm.tm_mon + 1) * 100 + tm.tm_mday : kind == 1 ? y * 100L + tm.tm_mon + 1 : y;
}

// Storage guard, every hour and at boot. Retention first (needs the time), then while less than STO_LOW is free
// the oldest file of the history with the lowest prio goes (never the file being written). If that is not enough:
// log and the Telegram health alert. Day records and IR commands are never deleted here.
void stoGuardFs(HistFs &fs) {
  if (!fs.ok) return;
  String act;
  if (timeValid()) {
    uint32_t now = nowT();
    for (int k = 0; k < fs.nDirs; k++) {
      const HistDir &h = fs.dirs[k];
      if (!h.keep) continue;
      String last;
      int n = deleteOlder(fs, h.dir, histKey(now - h.keep * 86400UL, h.kind), last);
      if (n) act += String(act.length() ? ", " : "retention: deleted ") + (n == 1 ? last : String(n) + " files in " + h.dir);
    }
  }
  fs.freeMs = 0;
  String low;
  for (int i = 0; i < 60 && fsFree(fs) < STO_LOW; i++) {
    bool did = false;
    for (int p = 0; p <= fs.prioMax && !did; p++)
      for (int k = 0; k < fs.nDirs; k++) {
        String last;
        if (fs.dirs[k].prio == p && deleteOlder(fs, fs.dirs[k].dir, -1, last)) { did = true; low = last; break; }
      }
    fs.freeMs = 0;
    if (!did) break;
    if (!i) act += String(act.length() ? "; " : "") + "low space: deleted " + low;
    else if (i == 1) act += " and more";
  }
  if (act.length()) { fs.guardMs = millis(); fs.guardTxt = act; }
  bool full = fsFree(fs) < STO_LOW;
  String kb = String((unsigned)(fsFree(fs) / 1024)) + " KB";
  if (full && !fs.full) addLog("Storage: %s flash has only %s free and no history is left to delete", fs.name, kb.c_str());
  if (full && tn.evHealth && !tnOpen[TN_STO]) tnAlert(TN_STO, "⚠️ Storage: " + String(fs.name) + " flash has only " + kb + " free, no history left to delete");
  fs.full = full;
}
void stoGuard() {
  stoGuardFs(FM);
  stoGuardFs(FW);
  if (!FM.full && !FW.full && (FM.ok || FW.ok)) tnClear(TN_STO, "✅ Storage: enough free space again");
}

void rollup() {
  if (!fsOk || !timeValid()) return;
  uint32_t now = nowT(), curH = now - now % 3600, today = dayStartOf(now);
  if (!histInit) {
    histInit = true;
    lastHourDone = lastRecT(FM, "/h", sizeof(HourRec));
    lastDayDone = lastRecT(FM, "/d", sizeof(DayRec));
  }
  char p[24];
  uint32_t h = lastHourDone ? lastHourDone + 3600 : curH - 8 * 86400UL;
  if (h + 8 * 86400UL < curH) h = curH - 8 * 86400UL;
  for (int guard = 0; h < curH && guard < 200; h += 3600, guard++) {
    Agg a;
    eachMin(h, h + 3600, [&](const Sample &s) { a.add(s); });
    if (a.w > 0) {
      Sample s = a.get(h);
      HourRec r = {h, toI16(s.room), toI16(s.out), toI16(s.exh), toI16(s.sup),
                   (uint16_t)min(65535L, lround(s.kept)), (uint16_t)min(65535L, lround(s.lost)),
                   (uint16_t)min(65535L, lround(s.fan * 10)), (uint16_t)lround(s.w)};
      pathHour(p, h);
      appendRec(FM, p, &r, sizeof r);
    }
    lastHourDone = h;
  }
  uint32_t d = lastDayDone ? nextDay(lastDayDone) : dayStartOf(now - 8 * 86400UL);
  if (d + 40 * 86400UL < today) d = dayStartOf(now - 40 * 86400UL);
  for (int guard = 0; d < today && guard < 45; d = nextDay(d), guard++) {
    Agg a;
    eachHourFiles(d, nextDay(d), [&](const Sample &s) { a.add(s); });
    if (a.w > 0) {
      Sample s = a.get(d);
      DayRec r = {d, toI16(s.room), toI16(s.out), toI16(s.exh), toI16(s.sup),
                  (uint32_t)lround(s.kept), (uint32_t)lround(s.lost), (uint32_t)lround(s.fan * 10), (uint16_t)lround(s.w)};
      pathDay(p, d);
      appendRec(FM, p, &r, sizeof r);
    }
    lastDayDone = d;
  }
}

void finishMinute() {
  if (macc.n == 0) return;
  MinRec r;
  r.t = macc.t;
  r.room = toI16(macc.room / macc.n);
  r.out = toI16(macc.out / macc.n);
  r.exh = macc.exhN ? toI16(macc.exh / macc.exhN) : NOVAL;
  r.sup = toI16(macc.sup / macc.n);
  r.kept = (uint16_t)min(65535L, lround(macc.kept * 10));
  r.lost = (uint16_t)min(65535L, lround(macc.lost * 10));
  r.fan = (uint16_t)min(65535L, lround(macc.fan * 100));
  r.flags = macc.flags; r.spd = macc.spd;
  if (minBufN >= 16) flushMin();
  minBuf[minBufN++] = r;
  memset(&macc, 0, sizeof macc);
  if (minBufN >= 10) flushMin();
}

void clearHistory() {
  minBufN = 0;
  memset(&macc, 0, sizeof macc);
  rmFiles(FM, "/m"); rmFiles(FM, "/h"); rmFiles(FM, "/d");
  lastHourDone = lastDayDone = 0;
  histInit = true;
  addLog("History cleared by user");
}

// ============================================================ energy
void energySample() {
  uint32_t ms = millis();
  float dt = lastEnergyMs ? (ms - lastEnergyMs) / 1000.0f : 0;
  lastEnergyMs = ms;
  dt = min(dt, cfg.pollSec * 3.0f);

  float ra = tempOf(R_RA), oa = tempOf(R_OA), sa = tempOf(R_SA), fr = tempOf(R_FR);   // fr = outdoor, oa = exhaust
  bool on = unitOn();
  int ls = on ? max(0, supLvl()) : 0, le = on ? max(0, exhLvl()) : 0;
  float qs = cfg.flow[ls];
  uint16_t st = regOk[R_STATUS] ? regs[R_STATUS] : 0;
  bool defrost = st & ST_DEFROST, bypass = st & ST_BYPASS_ON;
  bool sensorsOk = !isnan(ra) && !isnan(fr) && !isnan(sa) &&
                   !(regOk[R_ERR] && (regs[R_ERR] & (ERR_OUT | ERR_ROOM)));

  // supply side: the outdoor air is warmed from FR to SA by the exchanger (kept); heating has to cover SA -> RA (lost)
  live.heating = on && sensorsOk && !defrost && !bypass && fr < ra && qs > 0;
  live.kept = live.heating ? max(0.0f, 0.335f * qs * (sa - fr)) : 0;
  live.lost = live.heating ? max(0.0f, 0.335f * qs * (ra - sa)) : 0;
  live.fan = on ? (cfg.fanW[ls] + cfg.fanW[le]) / 2.0f : 0;
  live.cool = on && sensorsOk && bypass && qs > 0 ? max(0.0f, 0.335f * qs * (ra - fr)) : 0;   // live only, not in history

  if (!timeValid() || !sensorsOk || !on) return;   // no history while the unit is off: the charts show a gap
  uint32_t now = nowT(), key = now - now % 60;
  if (macc.n && macc.t != key) finishMinute();
  macc.t = key;
  macc.room += ra; macc.out += fr; macc.sup += sa; macc.n++;
  if (!isnan(oa)) { macc.exh += oa; macc.exhN++; }
  macc.kept += live.kept * dt / 3600; macc.lost += live.lost * dt / 3600; macc.fan += live.fan * dt / 3600;
  macc.flags = (on ? 1 : 0) | (defrost ? 2 : 0) | (bypass ? 4 : 0) | (live.heating ? 8 : 0);
  macc.spd = (ls << 4) | le;
}

void minuteTick() {
  static uint32_t lastKey = 0;
  if (!timeValid()) return;
  if (!timeWasValid) { timeWasValid = true; addLog("Time synced (NTP)"); applyTimerNow("Timer (time synced)"); }
  uint32_t now = nowT(), key = now - now % 60;
  if (key == lastKey) return;
  lastKey = key;
  if (macc.n && macc.t < key) finishMinute();
  rollup();
  for (int i = 0; i < WPM_N; i++) { WpmUse u(i); wpmRollup(); }
  timerTick();
  if (key / 3600 != stoHour) { stoHour = key / 3600; stoGuard(); }   // every hour, and at the first minute with the time
}

// ============================================================ debug inputs (X1..X8, NTCs on ADC01 / ADC02)
// All 8 inputs are read every 100 ms (a change counts after 2 equal reads), each used NTC every 2 s. Recorded while the
// time is valid, whatever the HRV does. Records are per hardware source: minutes hold the share of time ON (scaled to
// 60 s) and starts of every input, and the temperature of the NTC channels (NOVAL for an ADC input without a channel).
void pathDbgMin(char *b, uint32_t t)  { struct tm tm; localTm(t, tm); sprintf(b, "/dbm/%04d%02d%02d.bin", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday); }
void pathDbgHour(char *b, uint32_t t) { struct tm tm; localTm(t, tm); sprintf(b, "/dbh/%04d%02d.bin", tm.tm_year + 1900, tm.tm_mon + 1); }
void pathDbgEv(char *b, uint32_t t)   { struct tm tm; localTm(t, tm); sprintf(b, "/dbe/%04d%02d.bin", tm.tm_year + 1900, tm.tm_mon + 1); }

bool dbgAnUsed(int a) { return dbg.ch[8 + a].used; }

void dbgFlush() {
  if (fsOk) {
    char p[24];
    for (int i = 0; i < dbgBufN; i++) { pathDbgMin(p, dbgBuf[i].t); appendRec(FM, p, &dbgBuf[i], sizeof(DbgMin)); }
  }
  dbgBufN = 0;
}

void dbgFinishMin() {
  DbgMin r;
  r.t = dbgAcc.t;
  for (int a = 0; a < 2; a++) {
    r.tavg[a] = dbgAcc.tn[a] ? toI16(dbgAcc.tsum[a] / dbgAcc.tn[a]) : NOVAL;
    r.tmax[a] = dbgAcc.tn[a] ? toI16(dbgAcc.tmax[a]) : NOVAL;
  }
  for (int i = 0; i < 8; i++) {
    r.xs[i] = dbgAcc.ms ? (uint8_t)min(60L, lround(60.0 * dbgAcc.xms[i] / dbgAcc.ms)) : 0;
    r.xn[i] = dbgAcc.xn[i];
  }
  dbgBuf[dbgBufN++] = r;
  if (dbgBufN >= 5) dbgFlush();
}

// Starts a new minute when the clock moved on (finishing the previous one). Call only while timeValid().
void dbgMinKey() {
  uint32_t now = nowT(), key = now - now % 60;
  if (dbgAcc.t == key) return;
  if (dbgAcc.t && (dbgAcc.ms || dbgAcc.tn[0] || dbgAcc.tn[1])) dbgFinishMin();
  memset(&dbgAcc, 0, sizeof dbgAcc);
  dbgAcc.t = key;
}

void eachDbgMin(uint32_t t0, uint32_t t1, const DbgMinCb &cb) {
  if (fsOk) {
    char p[24];
    for (uint32_t d = dayStartOf(t0); d < t1; d = nextDay(d)) {
      pathDbgMin(p, d);
      readRecs(FM, p, sizeof(DbgMin), t0, t1, [&](const uint8_t *b) { DbgMin r; memcpy(&r, b, sizeof r); cb(r); });
    }
  }
  for (int i = 0; i < dbgBufN; i++) if (dbgBuf[i].t >= t0 && dbgBuf[i].t < t1) cb(dbgBuf[i]);
}

bool dbgHourOf(uint32_t h, DbgHour &o) {
  uint32_t n = 0, tn[2] = {0, 0}, xs[8] = {0}, xn[8] = {0}; double ts[2] = {0, 0}; int16_t mx[2] = {NOVAL, NOVAL};
  eachDbgMin(h, h + 3600, [&](const DbgMin &r) {
    n++;
    for (int i = 0; i < 8; i++) { xs[i] += r.xs[i]; xn[i] += r.xn[i]; }
    for (int a = 0; a < 2; a++) {
      if (r.tavg[a] != NOVAL) { ts[a] += r.tavg[a]; tn[a]++; }
      if (r.tmax[a] > mx[a]) mx[a] = r.tmax[a];   // NOVAL is the smallest int16
    }
  });
  if (!n) return false;
  o.t = h; o.n = n;
  for (int a = 0; a < 2; a++) { o.tavg[a] = tn[a] ? (int16_t)lround(ts[a] / tn[a]) : NOVAL; o.tmax[a] = mx[a]; }
  for (int i = 0; i < 8; i++) { o.xs[i] = (uint16_t)min(65535UL, (unsigned long)xs[i]); o.xn[i] = (uint16_t)min(65535UL, (unsigned long)xn[i]); }
  return true;
}

// Hours from files, plus the hours not yet rolled up (built from minute records)
void eachDbgHour(uint32_t t0, uint32_t t1, const DbgHourCb &cb) {
  if (fsOk) {
    char p[24];
    for (uint32_t m = monthStartOf(t0); m < t1; m = nextMonth(m)) {
      pathDbgHour(p, m);
      readRecs(FM, p, sizeof(DbgHour), t0, t1, [&](const uint8_t *b) { DbgHour r; memcpy(&r, b, sizeof r); cb(r); });
    }
  }
  uint32_t now = nowT(), curH = now - now % 3600;
  uint32_t h = dbgLastHour ? dbgLastHour + 3600 : curH;
  if (h < curH - 2 * 3600) h = curH - 2 * 3600;
  for (; h <= curH; h += 3600) {
    if (h < t0 || h >= t1) continue;
    DbgHour r;
    if (dbgHourOf(h, r)) cb(r);
  }
}

void dbgRollup() {
  if (!fsOk || !timeValid()) return;
  uint32_t now = nowT(), curH = now - now % 3600;
  if (!dbgHistInit) { dbgHistInit = true; dbgLastHour = lastRecT(FM, "/dbh", sizeof(DbgHour)); }
  uint32_t h = dbgLastHour ? dbgLastHour + 3600 : curH - 8 * 86400UL;
  if (h + 8 * 86400UL < curH) h = curH - 8 * 86400UL;
  char p[24];
  for (int g = 0; h < curH && g < 200; h += 3600, g++) {
    DbgHour r;
    if (dbgHourOf(h, r)) { pathDbgHour(p, h); appendRec(FM, p, &r, sizeof r); }
    dbgLastHour = h;
  }
}

// Input change: a start for the minute record, and a line in the change log (at most DBG_EV_DAY a day,
// so a bouncing contact cannot fill the flash)
void dbgEdge(int i, uint8_t st) {
  if (!timeValid()) return;
  if (st && dbgAcc.xn[i] < 255) dbgAcc.xn[i]++;
  if (!fsOk) return;
  uint32_t now = nowT(), d = dayStartOf(now);
  char p[24];
  pathDbgEv(p, now);
  if (d != dbgEvDay) {             // new day or after boot: count what today already has
    dbgEvDay = d; dbgEvN = 0;
    readRecs(FM, p, sizeof(DbgEv), d, nextDay(d), [&](const uint8_t *) { dbgEvN++; });
  }
  if (dbgEvN >= DBG_EV_DAY) {
    if (dbgEvN++ == DBG_EV_DAY) addLog("Debug: %d input changes today, the change log stops until midnight", DBG_EV_DAY);
    return;
  }
  dbgEvN++;
  DbgEv e = {now, (uint8_t)(i + 1), st};
  appendRec(FM, p, &e, sizeof e);
}

String dbgInputsTxt() {
  String s;
  for (int i = 0; i < 8; i++) {
    if (!dbg.ch[i].used) continue;
    if (s.length()) s += ", ";
    s += DBG_SRC[i]; s += ' '; s += dbg.ch[i].name; s += dbgX[i] ? " ON" : " OFF";
  }
  return s;
}

void dbgInTick(uint32_t ms) {
  if (ms - dbgInMs < 100) return;
  uint32_t dt = dbgInMs ? ms - dbgInMs : 0;
  if (dt > 1000) dt = 1000;
  dbgInMs = ms;
  uint8_t b = 0;
  bool ok = Wire.requestFrom((int)DBG_IN_ADDR, 1) == 1;
  if (ok) b = Wire.read();
  if (!ok) {
    if (dbgInFails < 255) dbgInFails++;
    if (dbgInFails == 5 && dbgInOk) { dbgInOk = false; addLog("Debug: input expander (I2C 0x26) does not answer"); }
    return;
  }
  dbgInFails = 0;
  uint8_t r[8];
  for (int i = 0; i < 8; i++) r[i] = (uint8_t)(!((b >> i) & 1) ^ (dbg.ch[i].used ? dbg.ch[i].inv : 0));   // pin low = contact closed
  if (!dbgInOk) {                    // first read (boot, expander back, polarity changed): take the state as it is
    dbgInOk = true;
    for (int i = 0; i < 8; i++) { dbgX[i] = r[i]; dbgPend[i] = 0; dbgChgMs[i] = ms; }
    String t = dbgInputsTxt();
    if (t.length()) addLog("Debug inputs: %s", t.c_str());
    return;
  }
  if (timeValid()) {                 // time ON with the state that held since the last read
    dbgMinKey();
    dbgAcc.ms += dt;
    for (int i = 0; i < 8; i++) if (dbgX[i]) dbgAcc.xms[i] += dt;
  }
  for (int i = 0; i < 8; i++) {
    if (r[i] == dbgX[i]) { dbgPend[i] = 0; continue; }
    if (++dbgPend[i] < 2) continue;  // debounce: 2 equal reads
    dbgX[i] = r[i]; dbgPend[i] = 0; dbgChgMs[i] = ms;
    dbgEdge(i, r[i]);
    for (int a = 0; a < SPL_MAX; a++)
      if (splHasFb(a) && spl[a].relay == i + 1) addLog("Split AC %s: compressor %s (X%d)", spl[a].name, splComp(a) ? "started" : "stopped", i + 1);
  }
}

bool adsWrite(uint8_t reg, uint16_t v) {
  Wire.beginTransmission(DBG_ADC_ADDR);
  Wire.write(reg); Wire.write((uint8_t)(v >> 8)); Wire.write((uint8_t)(v & 0xFF));
  return Wire.endTransmission() == 0;
}

bool adsRead(uint8_t reg, int16_t &v) {
  Wire.beginTransmission(DBG_ADC_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((int)DBG_ADC_ADDR, 2) != 2) return false;
  uint8_t hi = Wire.read(), lo = Wire.read();
  v = (int16_t)((hi << 8) | lo);
  return true;
}

void dbgAnReset(int a) {             // channel added, changed or deleted: forget the reading, measure again soon
  dbgAn[a] = {NAN, NAN, NAN, "not read yet", dbgAn[a].pga};
  if (!dbgConv) { dbgAdcCh = a; dbgAdcRetry = true; dbgAdcMs = millis() - 2000; }
}

void dbgAdcFail() {
  if (dbgAdcFails < 255) dbgAdcFails++;
  if (dbgAdcFails == 3) {
    dbgAdcOk = false;
    for (int a = 0; a < 2; a++) dbgAn[a] = {NAN, NAN, NAN, "ADC not answering", dbgAn[a].pga};
    addLog("Debug: ADS1115 (I2C 0x48) does not answer");
  }
}

// NTC between the supply and the input, rl from the input to GND: R = rl * (vs - V) / V, then the Beta equation
void dbgSetTemp(int a, float v) {
  const DbgCh &c = dbg.ch[8 + a];
  DbgAn &n = dbgAn[a];
  n.v = v; n.ohm = n.t = NAN;
  if (v < 0.002f) { n.err = "open circuit"; return; }
  if (v > c.vs * 0.995f) { n.err = "short circuit"; return; }
  n.ohm = c.rl * (c.vs - v) / v;
  float t = 1.0f / (1.0f / 298.15f + logf(n.ohm / c.r25) / c.beta) - 273.15f + c.ofs;
  if (t < -50 || t > 200) { n.err = "out of range"; return; }
  n.t = t; n.err = "";
  if (timeValid()) {
    dbgMinKey();
    if (!dbgAcc.tn[a] || t > dbgAcc.tmax[a]) dbgAcc.tmax[a] = t;
    dbgAcc.tsum[a] += t; dbgAcc.tn[a]++;
  }
}

// ADS1115 single-shot, the used NTC channels in turn, each every 2 s: start a conversion, read it ~12 ms later
// (128 SPS), so the loop never waits. The range follows the signal per channel (ADC02 gives only 0.1-1 V);
// a clipped reading is repeated at once on a wider range.
void dbgAdcTick(uint32_t ms) {
  int nUsed = dbgAnUsed(0) + dbgAnUsed(1);
  if (!nUsed) { dbgConv = false; return; }
  uint32_t every = 2000 / nUsed;
  if (!dbgConv) {
    if (ms - dbgAdcMs < every) return;
    dbgAdcMs = ms;
    if (!dbgAdcRetry || !dbgAnUsed(dbgAdcCh)) { dbgAdcCh ^= 1; if (!dbgAnUsed(dbgAdcCh)) dbgAdcCh ^= 1; }
    dbgAdcRetry = false;
    uint16_t c = 0x8000 | ((6 + dbgAdcCh) << 12) | (dbgAn[dbgAdcCh].pga << 9) | 0x0100 | 0x0080 | 0x0003;   // start, AIN2/AIN3 vs GND, single-shot, 128 SPS, no comparator
    if (adsWrite(1, c)) { dbgConv = true; dbgConvMs = ms; } else dbgAdcFail();
    return;
  }
  if (ms - dbgConvMs < 12) return;
  dbgConv = false;
  int a = dbgAdcCh;
  int16_t raw;
  if (!adsRead(0, raw)) { dbgAdcFail(); return; }
  if (!dbgAdcOk) addLog("Debug: ADS1115 answers again");
  dbgAdcFails = 0; dbgAdcOk = true;
  uint8_t &pga = dbgAn[a].pga;
  float v = raw * ADS_FS[pga] / 32768.0f;
  if (raw >= 32700 && pga > 0) { pga--; dbgAdcRetry = true; dbgAdcMs = ms - every; return; }
  int want = 0;
  for (int i = 5; i >= 0; i--) if (ADS_FS[i] >= fabsf(v) * 1.2f) { want = i; break; }
  pga = want;
  if (dbgAnUsed(a)) dbgSetTemp(a, v);
}

void dbgBegin() {
  Wire.beginTransmission(DBG_IN_ADDR);
  Wire.write(0xFF);                  // all pins high = inputs (quasi-bidirectional)
  if (Wire.endTransmission() != 0) Serial.println("WARNING: input expander (PCF8574 0x26) did not answer.");
  Wire.beginTransmission(DBG_ADC_ADDR);
  if (Wire.endTransmission() != 0) Serial.println("WARNING: ADS1115 (0x48) did not answer.");
}

void dbgTick() {
  uint32_t ms = millis();
  if (timeValid()) {
    uint32_t now = nowT();
    if (now - now % 60 != dbgAcc.t) { dbgMinKey(); dbgRollup(); }
  }
  dbgInTick(ms);
  dbgAdcTick(ms);
}

void dbgClear() {
  dbgBufN = 0;
  memset(&dbgAcc, 0, sizeof dbgAcc);
  rmFiles(FM, "/dbm"); rmFiles(FM, "/dbh"); rmFiles(FM, "/dbe");
  dbgLastHour = 0; dbgHistInit = true; dbgEvDay = 0;
  addLog("Debug history cleared by user");
}

// ============================================================ basement vent (#12)
// Two RS485 T/RH sensors (basement, outdoor) read every 10 s on the HRV bus, the fan on relay 8. Goals:
//   drying:  basement RH > rhTgt and outdoor AH <= basement AH - dAH (keep: RH > rhTgt - rhHyst, AH_out <= AH_in - dAH + dHyst)
//   cooling: basement T > tHi and outdoor T <= basement T - dT;  warming: basement T < tLo and outdoor T >= basement T + dT
// Moisture guard: cooling / warming need outdoor AH <= basement AH - dHyst (keep: <= basement AH). Drying stops when
// the air would push the basement out of tLo..tHi. Guards: outdoor T >= toMin, allowed hours, max run per day,
// min on / off time. The relay opens on sensor error, when disabled and at boot.
float absHum(float t, float rh) {   // g/m³ (Magnus)
  return 216.7f * (rh / 100.0f * 6.112f * expf(17.62f * t / (243.12f + t))) / (273.15f + t);
}
float dewPt(float t, float rh) {
  if (rh < 1) return NAN;
  float g = logf(rh / 100.0f) + 17.62f * t / (243.12f + t);
  return 243.12f * g / (17.62f - g);
}
bool bsOk(const BsSen &s) { return !isnan(s.t) && !isnan(s.rh); }

// One sensor read; the HRV link counters and last error stay as they were (a dead sensor is not an HRV link error)
void bsReadOne(BsSen &s, uint8_t addr, const char *name) {
  MbSnap sn = mbSnap();
  uint16_t v[2];
  MbErr e = mbReadAt(addr, bs.fc, bs.reg, 2, v);
  String err = mbErrText(e);
  mbRestore(sn);
  if (e == MB_OK) {
    float t = (int16_t)v[0] / 10.0f, rh = v[1] / 10.0f;
    if (t < -40 || t > 80 || rh > 100) err = "value out of range";
    else {
      if (s.fails >= 3) addLog("Basement: %s sensor (addr %u) answers again", name, addr);
      s.t = t; s.rh = rh; s.fails = 0; s.okMs = millis(); s.okCnt++; s.err = "";
      return;
    }
  }
  s.errCnt++;
  s.err = err;
  if (s.fails < 255) s.fails++;
  if (s.fails == 3) { s.t = s.rh = NAN; addLog("Basement: %s sensor (addr %u) does not answer: %s", name, addr, err.c_str()); }
}

void bsRelay(bool on, const char *src) {
  if (relayState[BS_RELAY] == on) return;
  setRelay(BS_RELAY, on);
  bsSinceMs = bsSwitchMs = millis();
  addLog("%s: relay 8 %s", src, on ? "closed (basement fan on)" : "open (basement fan off)");
}

void bsStop(uint8_t st, const String &why, const String &whyU, const char *src) {
  bsSt = st; bsWhy = why; bsWhyU = whyU;
  bsRelay(false, src);
}

bool bsInHours() {
  if (!bs.hrs) return true;
  time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
  int m = tm.tm_hour * 60 + tm.tm_min;
  return bs.from < bs.to ? (m >= bs.from && m < bs.to) : (m >= bs.from || m < bs.to);
}

// Run time of the day (for maxDay), kept across restarts; saved every 10 min of running
void bsCount(uint32_t dtMs) {
  if (timeValid()) {
    uint32_t d = dayStartOf(nowT());
    if (bsDay.day != d) { bsDay.day = d; bsDay.sec = 0; saveBsDay(); tnOpen[TN_BSLIM] = false; }
  }
  static uint32_t rest = 0;
  if (relayState[BS_RELAY]) { rest += dtMs; bsDay.sec += rest / 1000; rest %= 1000; }
  if (bsDay.sec - bsDaySavedSec >= 600) saveBsDay();
}

void bsEval() {
  if (!bs.on) { if (bsSt) bsStop(0, "disabled", "вимкнено", "Basement vent disabled"); return; }
  if (bsRun) {
    int32_t left = (int32_t)(bsRunEndMs - millis());
    if (left > 0) {
      String m = String((left + 59999) / 60000);
      bsSt = 7; bsWhy = "manual run, " + m + " min left"; bsWhyU = "ручний запуск, ще " + m + " хв";
      bsRelay(true, "Basement vent (manual run)");
      return;
    }
    bsRun = false;
    bsSwitchMs = 0;   // back to Auto: no hold time after a manual run
    addLog("Basement vent: manual run ended");
  }
  if (bs.mode == 1) { bsStop(1, "switched off by hand", "вимкнено вручну", "Basement vent off"); return; }
  if (!bsOk(bsIn) || !bsOk(bsOut)) {
    String w = !bsOk(bsIn) ? "basement sensor: " + bsIn.err : "outdoor sensor: " + bsOut.err;
    String wu = !bsOk(bsIn) ? "датчик підвалу: " + bsIn.err : "вуличний датчик: " + bsOut.err;
    bsStop(6, w, wu, "Basement vent: sensor error"); return;
  }
  if (bs.hrs && !timeValid()) { bsStop(6, "time not synced (allowed hours are set)", "час не синхронізовано (задано дозволені години)", "Basement vent"); return; }
  if (!bsInHours()) {
    char b[60], bu[100];
    snprintf(b, sizeof b, "outside allowed hours %02d:%02d–%02d:%02d", bs.from / 60, bs.from % 60, bs.to / 60, bs.to % 60);
    snprintf(bu, sizeof bu, "поза дозволеними годинами %02d:%02d–%02d:%02d", bs.from / 60, bs.from % 60, bs.to / 60, bs.to % 60);
    bsStop(6, b, bu, "Basement vent: end of allowed hours"); return;
  }
  bool running = relayState[BS_RELAY];
  if (bs.maxDay && bsDay.sec >= bs.maxDay * 60UL) {
    if (running && bsn.evLim && !tnOpen[TN_BSLIM])
      tnAlert(TN_BSLIM, "⏱ Basement fan stopped at its daily limit of " + tgDur(bs.maxDay * 60UL) + ", it was " + BS_ST[bsSt] + ": " + bsWhy);
    bsStop(6, "ran " + String(bsDay.sec / 60) + " min today, limit " + String(bs.maxDay) + " min",
           "сьогодні працював " + String(bsDay.sec / 60) + " хв, ліміт " + String(bs.maxDay) + " хв", "Basement vent: daily limit"); return;
  }
  float ti = bsIn.t, hi = bsIn.rh, to = bsOut.t, ho = bsOut.rh;
  float ai = absHum(ti, hi), ao = absHum(to, ho);
  float h = bs.tHyst;
  uint8_t cur = running ? bsSt : 0;   // goal that runs now (keep thresholds apply to it)
  char why[150], whyU[240];
  uint8_t want = 0;
  bool blk = to < bs.toMin - (running ? h : 0);   // outdoor too cold
  // drying
  bool dKeep = cur == 3;
  bool dRh = hi > bs.rhTgt - (dKeep ? bs.rhHyst : 0);
  bool dAh = ao <= ai - bs.dAH + (dKeep ? bs.dHyst : 0);
  bool dRange = !((to < ti && ti < bs.tLo + (dKeep ? 0 : h)) || (to > ti && ti > bs.tHi - (dKeep ? 0 : h)));
  bool moist = ao <= ai - (cur == 4 || cur == 5 ? 0 : bs.dHyst);   // moisture guard for cooling / warming
  bool cKeep = cur == 4, wKeep = cur == 5;
  bool cool = ti > bs.tHi - (cKeep ? h : 0) && to <= ti - bs.dT + (cKeep ? h : 0);
  bool warm = ti < bs.tLo + (wKeep ? h : 0) && to >= ti + bs.dT - (wKeep ? h : 0);
  if (blk) {}
  else if (bs.dry && dRh && dAh && dRange) want = 3;
  else if (bs.temp && cool && moist) want = 4;
  else if (bs.temp && warm && moist) want = 5;
#define BS_WHY(en, uk, ...) do { snprintf(why, sizeof why, en, __VA_ARGS__); snprintf(whyU, sizeof whyU, uk, __VA_ARGS__); } while (0)
  if (want == 3) BS_WHY("RH %.0f %% > %d %% · AH %.1f, outdoor %.1f g/m³", "RH %.0f %% > %d %% · AH %.1f, надворі %.1f г/м³", hi, bs.rhTgt, ai, ao);
  else if (want == 4) BS_WHY("basement %.1f °C > %d °C · outdoor %.1f °C", "підвал %.1f °C > %d °C · надворі %.1f °C", ti, bs.tHi, to);
  else if (want == 5) BS_WHY("basement %.1f °C < %d °C · outdoor %.1f °C", "підвал %.1f °C < %d °C · надворі %.1f °C", ti, bs.tLo, to);
  else if (blk) BS_WHY("outdoor too cold (%.1f °C, min %d °C)", "надворі занадто холодно (%.1f °C, мін. %d °C)", to, bs.toMin);
  else if (bs.dry && dRh && !dAh)
    BS_WHY("RH %.0f %% · outdoor air too humid (AH %.1f, basement %.1f g/m³)", "RH %.0f %% · надворі занадто волого (AH %.1f, підвал %.1f г/м³)", hi, ao, ai);
  else if (bs.dry && dRh && !dRange)
    BS_WHY("RH %.0f %% · outdoor air would take the basement out of %d–%d °C", "RH %.0f %% · вуличне повітря виведе підвал за межі %d–%d °C", hi, bs.tLo, bs.tHi);
  else if (bs.temp && (cool || warm) && !moist)
    BS_WHY("basement %.1f °C · outdoor air too humid (AH %.1f, basement %.1f g/m³)", "підвал %.1f °C · надворі занадто волого (AH %.1f, підвал %.1f г/м³)", ti, ao, ai);
  else BS_WHY("RH %.0f %%, %.1f °C · nothing to do", "RH %.0f %%, %.1f °C · немає чого робити", hi, ti);
#undef BS_WHY
  bool need = want != 0;
  uint32_t holdMs = bs.hold * 60000UL;
  if (need != running && bsSwitchMs && millis() - bsSwitchMs < holdMs) {
    if (!running) bsSt = blk ? 6 : 2;
    String m = String((holdMs - (millis() - bsSwitchMs) + 59999) / 60000);
    bsWhy = String(why) + " · min hold time, can switch in " + m + " min";
    bsWhyU = String(whyU) + " · мін. час утримання, перемкне через " + m + " хв";
    return;
  }
  bsRelay(need, "Basement vent");
  bool wanted = blk || (bs.dry && dRh) || (bs.temp && (cool || warm));   // something to do, but a guard holds it
  bsSt = need ? want : wanted ? 6 : 2;
  bsWhy = why; bsWhyU = whyU;
}

// ---- history: one record per 5 minutes while enabled and the time is valid
void pathBsMin(char *b, uint32_t t) { struct tm tm; localTm(t, tm); sprintf(b, "/bsm/%04d%02d%02d.bin", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday); }
void pathBsDay(char *b, uint32_t t) { struct tm tm; localTm(t, tm); sprintf(b, "/bsd/%04d.bin", tm.tm_year + 1900); }

void bsFlush() {
  if (fsOk) {
    char p[24];
    for (int i = 0; i < bsBufN; i++) { pathBsMin(p, bsBuf[i].t); appendRec(FM, p, &bsBuf[i], sizeof(BsRec)); }
  }
  bsBufN = 0;
}

void bsFinishSlot() {
  const BsAcc &a = bsAcc;
  if (!a.ms) return;
  BsRec r;
  r.t = a.t;
  int16_t *f[4] = {&r.ti, &r.hi, &r.to, &r.ho};
  for (int k = 0; k < 4; k++) *f[k] = a.n[k] ? toI16(a.s[k] / a.n[k]) : NOVAL;
  r.run = (uint16_t)min(300L, lround(300.0 * a.runMs / a.ms));
  r.st = a.st;
  bsBuf[bsBufN++] = r;
  if (bsBufN >= 4) bsFlush();
}

void bsSample(uint32_t dtMs) {
  if (!bs.on || !timeValid()) {   // disabled: keep the slot recorded so far
    if (bsAcc.t) { bsFinishSlot(); memset(&bsAcc, 0, sizeof bsAcc); }
    return;
  }
  uint32_t now = nowT(), key = now - now % 300;
  if (bsAcc.t != key) {
    if (bsAcc.t) bsFinishSlot();
    memset(&bsAcc, 0, sizeof bsAcc);
    bsAcc.t = key;
  }
  float v[4] = {bsIn.t, bsIn.rh, bsOut.t, bsOut.rh};
  for (int k = 0; k < 4; k++) if (!isnan(v[k])) { bsAcc.s[k] += v[k]; bsAcc.n[k]++; }
  bsAcc.ms += dtMs;
  if (relayState[BS_RELAY]) bsAcc.runMs += dtMs;
  bsAcc.st = bsSt;
}

void eachBsRec(uint32_t t0, uint32_t t1, const BsRecCb &cb) {
  if (fsOk) {
    char p[24];
    for (uint32_t d = dayStartOf(t0); d < t1; d = nextDay(d)) {
      pathBsMin(p, d);
      readRecs(FM, p, sizeof(BsRec), t0, t1, [&](const uint8_t *b) { BsRec r; memcpy(&r, b, sizeof r); cb(r); });
    }
  }
  for (int i = 0; i < bsBufN; i++) if (bsBuf[i].t >= t0 && bsBuf[i].t < t1) cb(bsBuf[i]);
}

bool bsDayOf(uint32_t d, BsDay &o) {
  double s[4] = {0, 0, 0, 0}; uint32_t n[4] = {0, 0, 0, 0}, run = 0, cnt = 0;
  int16_t mn = NOVAL, mx = NOVAL;
  eachBsRec(d, nextDay(d), [&](const BsRec &r) {
    cnt++; run += r.run;
    const int16_t v[4] = {r.ti, r.hi, r.to, r.ho};
    for (int k = 0; k < 4; k++) if (v[k] != NOVAL) { s[k] += v[k]; n[k]++; }
    if (r.hi != NOVAL) { if (mn == NOVAL || r.hi < mn) mn = r.hi; if (r.hi > mx) mx = r.hi; }
  });
  if (!cnt) return false;
  o.t = d;
  int16_t *f[4] = {&o.ti, &o.hi, &o.to, &o.ho};
  for (int k = 0; k < 4; k++) *f[k] = n[k] ? (int16_t)lround(s[k] / n[k]) : NOVAL;
  o.hMin = mn; o.hMax = mx; o.run = (uint16_t)((run + 30) / 60); o.n = (uint16_t)cnt;
  return true;
}

// Days from files, plus the days not rolled up yet (built from the 5-minute records)
void eachBsDay(uint32_t t0, uint32_t t1, const std::function<void(const BsDay &)> &cb) {
  if (fsOk) {
    char p[24];
    for (uint32_t y = yearStartOf(t0); y < t1; y = nextYear(y)) {
      pathBsDay(p, y);
      readRecs(FM, p, sizeof(BsDay), t0, t1, [&](const uint8_t *b) { BsDay r; memcpy(&r, b, sizeof r); cb(r); });
    }
  }
  uint32_t today = dayStartOf(nowT());
  uint32_t d = bsLastDay ? nextDay(bsLastDay) : today;
  if (d + 3 * 86400UL < today) d = dayStartOf(today - 2 * 86400UL);
  for (; d <= today; d = nextDay(d)) {
    if (d < t0 || d >= t1) continue;
    BsDay r;
    if (bsDayOf(d, r)) cb(r);
  }
}

void bsRollup() {
  if (!fsOk || !timeValid()) return;
  uint32_t today = dayStartOf(nowT());
  if (!bsHistInit) { bsHistInit = true; bsLastDay = lastRecT(FM, "/bsd", sizeof(BsDay)); }
  uint32_t d = bsLastDay ? nextDay(bsLastDay) : dayStartOf(today - 31 * 86400UL);
  if (d + 32 * 86400UL < today) d = dayStartOf(today - 31 * 86400UL);
  char p[24];
  for (int g = 0; d < today && g < 40; d = nextDay(d), g++) {
    BsDay r;
    if (bsDayOf(d, r)) { pathBsDay(p, d); appendRec(FM, p, &r, sizeof r); }
    bsLastDay = d;
  }
}

void bsClear() {
  bsBufN = 0;
  memset(&bsAcc, 0, sizeof bsAcc);
  rmFiles(FM, "/bsm"); rmFiles(FM, "/bsd");
  bsLastDay = 0; bsHistInit = true;
  addLog("Basement history cleared by user");
}

// Telegram alerts, after every sensor read. RH and cold have 3 % / 1 °C hysteresis.
void bsNotify() {
  static uint32_t rhHighMs = 0, senBadMs = 0;
  uint32_t now = millis();
  if (!bs.on) { rhHighMs = senBadMs = 0; return; }
  bool bi = !bsOk(bsIn), bo = !bsOk(bsOut);
  if (bi || bo) {
    if (!senBadMs) senBadMs = now;
    if (bsn.evSen && !tnOpen[TN_BSSEN] && now - senBadMs >= tg.sensMin * 60000UL)
      tnAlert(TN_BSSEN, String("⚠️ Basement: ") + (bi && bo ? "both sensors" : bi ? "basement sensor" : "outdoor sensor") +
              " not answering for " + tgDur((now - senBadMs) / 1000) + " (" + (bi ? bsIn.err : bsOut.err) + "), the fan is off");
  } else {
    senBadMs = 0;
    tnClear(TN_BSSEN, "✅ Basement sensors answer again");
  }
  if (bi) return;
  float rh = bsIn.rh, t = bsIn.t;
  if (rh > bsn.rhMax) {
    if (!rhHighMs) rhHighMs = now;
    if (bsn.evRh && !tnOpen[TN_BSRH] && now - rhHighMs >= bsn.rhH * 3600000UL)
      tnAlert(TN_BSRH, "💧 Basement humidity " + String(rh, 0) + " % for " + tgDur((now - rhHighMs) / 1000) +
              " (above " + String(bsn.rhMax) + " %) · fan " + BS_ST[bsSt] + ": " + bsWhy);
  } else if (rh <= bsn.rhMax - 3) {
    rhHighMs = 0;
    tnClear(TN_BSRH, "✅ Basement humidity back to " + String(rh, 0) + " %");
  }
  if (t < bsn.coldT) { if (bsn.evCold && !tnOpen[TN_BSCOLD]) tnAlert(TN_BSCOLD, "🥶 Basement cold: " + String(t, 1) + " °C (below " + String(bsn.coldT) + " °C)"); }
  else if (t >= bsn.coldT + 1) tnClear(TN_BSCOLD, "✅ Basement back to " + String(t, 1) + " °C");
}

// In the loop: sensors every 10 s (only while enabled), then the control; history and run time on every call
void bsTick() {
  uint32_t ms = millis();
  static uint32_t lastDay = 0;
  if (bsTickMs && ms - bsTickMs < 1000) return;
  uint32_t dt = bsTickMs ? ms - bsTickMs : 0;
  bsTickMs = ms;
  bsCount(dt);
  bsSample(dt);   // the state that held since the last call (finishes the last slot of a day first)
  if (timeValid()) { uint32_t d = dayStartOf(nowT()); if (d != lastDay) { lastDay = d; bsRollup(); } }
  if (bs.on && (!bsReadMs || ms - bsReadMs >= 10000)) {
    bsReadMs = ms;
    bsReadOne(bsIn, bs.aIn, "basement");
    bsReadOne(bsOut, bs.aOut, "outdoor");
    bsEval();
    bsNotify();
    return;
  }
  bsEval();
}

// Checks and stores new settings (web, later Telegram). Returns an error text, empty when saved.
String bsApply(BsCfg b, const char *src) {
  b.mode = b.mode ? 1 : 0;
  if (b.fc != 3) b.fc = 4;
  b.aIn = constrain(b.aIn, 1, 247); b.aOut = constrain(b.aOut, 1, 247);
  b.rhTgt = constrain(b.rhTgt, 30, 90); b.rhHyst = constrain(b.rhHyst, 1, 20);
  b.dAH = constrain(b.dAH, 0.2f, 5.0f); b.dHyst = constrain(b.dHyst, 0.1f, 3.0f);
  b.tLo = constrain(b.tLo, 0, 25); b.tHi = constrain(b.tHi, 5, 35); b.dT = constrain(b.dT, 1, 15);
  b.tHyst = constrain(b.tHyst, 0, 5); b.toMin = constrain(b.toMin, -30, 20);
  b.hold = constrain(b.hold, 0, 240); b.maxDay = constrain(b.maxDay, 0, 1440); b.runMin = constrain(b.runMin, 5, 480);
  b.from %= 1440; b.to %= 1440;
  if (b.aIn == b.aOut) return "the two sensors need different addresses";
  if (b.aIn == cfg.addr || b.aOut == cfg.addr) return "address " + String(cfg.addr) + " is the HRV unit";
  for (const WpmState &w : wpmP)
    if (w.cfg.on && (b.aIn == w.cfg.addr || b.aOut == w.cfg.addr)) return "address " + String(w.cfg.addr) + " is " + String(w.cfg.name);
  if (b.tHi <= b.tLo) return "the upper temperature must be above the lower one";
  if (b.hrs && b.from == b.to) return "start and end time must differ";
  int s = splOfRelay(BS_RELAY);
  if (b.on && s >= 0) return String("relay 8 is used by split AC ") + spl[s].name;
  bool sens = b.aIn != bs.aIn || b.aOut != bs.aOut || b.fc != bs.fc || b.reg != bs.reg || (b.on && !bs.on);
  bs = b;
  saveBs();
  if (sens) {   // read again at once, forget the old values
    bsIn = {NAN, NAN, 0, 0, 0, 0, "not read yet"}; bsOut = {NAN, NAN, 0, 0, 0, 0, "not read yet"};
    bsReadMs = 0;
  }
  if (!bs.on) bsRun = false;
  addLog("%s: Basement vent saved (%s, RH %d %%, %d–%d °C)", src, bs.on ? "enabled" : "disabled", bs.rhTgt, bs.tLo, bs.tHi);
  bsTickMs = 0;   // evaluate in this loop pass
  return "";
}

// mode: 0 auto, 1 off, 2 run for min minutes. Returns an error text, empty when done.
String bsSetMode(int m, int mins, const char *src) {
  if (!bs.on) return L("the basement vent is disabled", "вентиляцію підвалу вимкнено");
  if (m == 2) {
    mins = constrain(mins > 0 ? mins : bs.runMin, 1, 480);
    bsRun = true; bsRunEndMs = millis() + mins * 60000UL;
    addLog("%s: basement fan run for %d min", src, mins);
  } else {
    if (bsRun) { bsRun = false; bsSwitchMs = 0; }
    if (bs.mode != m) { bs.mode = m; saveBs(); }
    addLog("%s: basement vent %s", src, m ? "off" : "auto");
  }
  bsTickMs = 0;
  return "";
}

// ============================================================ heat pump manager (WPM, #10)
// Read-only. Every wpm.poll s: status, fault, temperatures, inputs / outputs; every 5 min: run hours, heat amounts,
// settings. Own link state: a silent WPM does not mark the HRV link down, and the HRV counters are not touched.
// A block answered with an exception is read one by one; registers that answer "exception" alone are skipped after that.
float wpmTemp(int r) {
  if (r < 0 || r >= WPM_NR || !wpmROk[r]) return NAN;
  float v = (int16_t)wpmR[r] * (wpm.ts ? 1.0f : 0.1f);
  return (v < -60 || v > 150) ? NAN : v;
}
int wpmReg(int r) { return r >= 0 && r < WPM_NR && wpmROk[r] ? (int)wpmR[r] : -1; }
int wpmCoil(int c) { return c >= 0 && c < WPM_NC && wpmCOk[c] ? wpmC[c] : -1; }
const char *wpmName(const char *const *t, int n, int v) { return v >= 0 && v < n && t[v] ? t[v] : ""; }
String wpmStTxt() {
  int s = wpmReg(14);
  if (s < 0) return "";
  String r = wpmName(WPM_ST, sizeof WPM_ST / sizeof *WPM_ST, s);
  if (!r.length()) r = "status " + String(s);
  int l = wpmReg(94);
  if (s == 10 && l > 0) { String n = wpmName(WPM_LOCK, sizeof WPM_LOCK / sizeof *WPM_LOCK, l); r += ": " + (n.length() ? n : String(l)); }
  return r;
}
String wpmFltTxt() {
  int f = wpmReg(13);
  if (f <= 0) return "";
  String n = wpmName(WPM_FLT, sizeof WPM_FLT / sizeof *WPM_FLT, f);
  return n.length() ? n : "fault " + String(f);
}

void wpmForget() {
  memset(wpmROk, 0, sizeof wpmROk); memset(wpmCOk, 0, sizeof wpmCOk);
}

// One request; stores the values or marks them not read. reg is the documented number.
MbErr wpmRead(bool coil, int reg, int q) {
  int a = reg + wpm.ofs;
  if (a < 0) return MB_BAD;
  MbErr e;
  for (int t = 0; t < 2; t++) {   // a timeout is retried once (the pCO2 misses a request now and then)
    if (coil) { uint8_t b[64]; e = mbReadBitsAt(wpm.addr, 1, a, q, b); if (e == MB_OK) memcpy(wpmC + reg, b, q); }
    else { uint16_t b[20]; e = mbReadAt(wpm.addr, wpm.fc, a, q, b); if (e == MB_OK) memcpy(wpmR + reg, b, 2 * q); }
    if (e != MB_TIMEOUT || (!wpmLink && reg == WPM_RANGES[0].lo)) break;   // no retry for the probe while the link is down
  }
  bool *ok = coil ? wpmCOk : wpmROk;
  for (int i = 0; i < q; i++) ok[reg + i] = e == MB_OK;
  if (e == MB_OK) wpmOkCnt++;
  else { wpmErrCnt++; wpmErr = mbErrText(e); wpmErrMs = millis(); }
  return e;
}

// Returns false when the first request of the range got no valid answer (used for the probe)
bool wpmReadRange(int gi) {
  const WpmRange &g = WPM_RANGES[gi];
  bool *abs = g.coil ? wpmCAbs : wpmRAbs;
  const int maxQ = g.coil ? 64 : constrain(wpm.blk, 1, 20);
  bool firstOk = true, first = true;
  for (int a = g.lo; a <= g.hi;) {
    if (abs[a]) { a++; continue; }
    int q = 1;
    while (a + q <= g.hi && !abs[a + q] && q < maxQ) q++;
    MbErr e = wpmRead(g.coil, a, q);
    if (first) { first = false; firstOk = e == MB_OK || e == MB_EXCEPTION; }
    if (e == MB_EXCEPTION && q > 1) {   // something in the block is not there: find it
      for (int k = a; k < a + q; k++) {
        if (wpmRead(g.coil, k, 1) == MB_EXCEPTION) {
          abs[k] = true;
          addLog("%s: %s %d not available (%s), skipped", wpm.name, g.coil ? "coil" : "R", k, wpmErr.c_str());
        }
      }
    } else if (e == MB_EXCEPTION) {
      abs[a] = true;
      addLog("%s: %s %d not available (%s), skipped", wpm.name, g.coil ? "coil" : "R", a, wpmErr.c_str());
    } else if (e != MB_OK && q > 1 && !(wpmTimeoutLog & (1 << gi))) {
      wpmTimeoutLog |= 1 << gi;
      addLog("%s: %s %d-%d: %s (block of %d; try a smaller block size)", wpm.name, g.coil ? "coils" : "R", a, a + q - 1, wpmErr.c_str(), q);
    }
    if (gi == 0 && e != MB_OK && e != MB_EXCEPTION) return false;   // probe: stop at once
    a += q;
  }
  return firstOk;
}

void wpmPoll() {
  MbSnap sn = mbSnap();
  uint32_t ms = millis();
  wpmPollMs = ms;
  bool ok = wpmReadRange(0);
  if (ok) {
    bool slow = !wpmSlowMs || ms - wpmSlowMs >= 300000;
    if (slow) wpmSlowMs = ms;
    for (int i = 1; i < WPM_NRANGE; i++) if (!WPM_RANGES[i].slow || slow) wpmReadRange(i);
    wpmFails = 0; wpmOkMs = millis();
    if (!wpmLink) {
      wpmLink = true; addLog("%s link up: addr %u", wpm.name, wpm.addr);
      tnClear(WTN(TN_HPLINK), "✅ " + String(wpm.name) + ": link restored (lost for " + tgDur((millis() - wpmLostMs) / 1000) + ")");
    }
  } else {
    if (wpmFails < 255) wpmFails++;
    if (wpmFails >= 3) {
      wpmForget(); wpmSlowMs = 0;
      if (wpmLink) {
        wpmLink = false; addLog("%s link lost: %s", wpm.name, wpmErr.c_str());
        wpmLostMs = millis(); wpmNtFlt = wpmNtLock = wpmNtPres = -1;
        if (hpn.evLink) tnAlert(WTN(TN_HPLINK), "⚠️ " + String(wpm.name) + ": no link (" + wpmErr + ")");
      }
    }
  }
  mbRestore(sn);
  wpmSample(ok);
}

// One heat pump per loop pass at most, and at least 3 s after the other one, so the web server never waits for both
bool wpmTick() {
  if (!wpm.on || pollNow) return false;   // an HRV write wants the bus first
  if (wpmPollMs && millis() - wpmPollMs < wpm.poll * 1000UL) return false;
  const WpmState &o = wpmP[1 - wpmI];
  if (o.cfg.on && o.pollMs && millis() - o.pollMs < 3000) return false;
  wpmPoll();
  wpmNotify();
  return true;
}
void wpmTickAll() {
  for (int i = 0; i < WPM_N; i++) { WpmUse u(i); if (wpmTick()) break; }
}

// Telegram alerts after every poll (texts in English, like all alerts)
void wpmNotify() {
  if (!wpmLink) return;
  int st = wpmReg(14), flt = wpmReg(13), lk = wpmReg(94);
  if (st < 0 || flt < 0) return;
  if (flt != wpmNtFlt) {
    if (flt > 0 && hpn.evFlt) {
      String l = "🚨 " + String(wpm.name) + " fault " + String(flt) + ": " + wpmFltTxt();
      if (tnOpen[WTN(TN_HPFLT)]) tnLine(l); else tnAlert(WTN(TN_HPFLT), l);
    } else if (flt == 0 && wpmNtFlt > 0) tnClear(WTN(TN_HPFLT), "✅ " + String(wpm.name) + " fault " + String(wpmNtFlt) + " cleared");
    wpmNtFlt = flt;
  }
  int pres = st >= 12 && st <= 14 ? st : 0;
  if (pres != wpmNtPres) {
    if (pres && hpn.evPres) {
      String l = "⚠️ " + String(wpm.name) + ": " + String(WPM_ST[pres]);
      if (tnOpen[WTN(TN_HPPRES)]) tnLine(l); else tnAlert(WTN(TN_HPPRES), l);
    } else if (!pres && wpmNtPres > 0) tnClear(WTN(TN_HPPRES), "✅ " + String(wpm.name) + ": pressure back to normal");
    wpmNtPres = pres;
  }
  int lock = st == 10 ? max(0, lk) : 0;
  if (lock != wpmNtLock) {
    if (lock) {
      wpmLockMs = millis();
      if (hpn.evLock && (lock != 7 || hpn.evEvu)) {
        String l = "🔒 " + String(wpm.name) + " locked: " + String(wpmName(WPM_LOCK, sizeof WPM_LOCK / sizeof *WPM_LOCK, lock));
        if (tnOpen[WTN(TN_HPLOCK)]) tnLine(l); else tnAlert(WTN(TN_HPLOCK), l);
      }
    } else if (wpmNtLock > 0) tnClear(WTN(TN_HPLOCK), "🔓 " + String(wpm.name) + " lock ended after " + tgDur((millis() - wpmLockMs) / 1000));
    wpmNtLock = lock;
  }
  int n = 0;
  for (int i = 0; i < min(wpmStartN, 24); i++) if (millis() - wpmStarts[i] < 3600000UL) n++;
  if (n > hpn.cycN) { if (hpn.evCyc && !tnOpen[WTN(TN_HPCYC)]) tnAlert(WTN(TN_HPCYC), "♻️ " + String(wpm.name) + " short-cycling: " + String(n) + " compressor starts in the last hour (limit " + String(hpn.cycN) + ")"); }
  else if (n <= hpn.cycN / 2) tnClear(WTN(TN_HPCYC), "✅ " + String(wpm.name) + " starts back to " + String(n) + " in the last hour");
}

// Checks and stores new settings. Returns an error text, empty when saved.
String wpmApply(WpmCfg w, const char *src) {
  w.on = w.on ? 1 : 0;
  if (w.fc != 4) w.fc = 3;
  w.ofs = w.ofs < 0 ? -1 : 0;
  w.ts = w.ts ? 1 : 0;
  w.blk = constrain(w.blk, 1, 20); w.poll = constrain(w.poll, 5, 120);
  w.flow = isnan(w.flow) ? 0 : constrain(roundf(w.flow * 10) / 10, 0.0f, 10.0f);
  w.kw = isnan(w.kw) ? 3 : constrain(roundf(w.kw * 10) / 10, 0.1f, 20.0f);
  if (w.addr < 1 || w.addr > 247) return "address must be 1..247";
  if (w.addr == cfg.addr) return "address " + String(cfg.addr) + " is the HRV unit";
  if (bs.on && (w.addr == bs.aIn || w.addr == bs.aOut)) return "address " + String(w.addr) + " is a basement sensor";
  const WpmCfg &oc = wpmP[1 - wpmI].cfg;
  if ((w.on || oc.on) && w.addr == oc.addr) return "address " + String(w.addr) + " is " + String(oc.name);
  w.name[sizeof w.name - 1] = 0;
  String nm = w.name; nm.trim();
  if (!nm.length()) return "name: 1–15 characters";
  strlcpy(w.name, nm.c_str(), sizeof w.name);
  if (w.flow != wpm.flow || w.kw != wpm.kw) wpmTdMs = 0;
  bool reset = w.on != wpm.on || w.addr != wpm.addr || w.fc != wpm.fc || w.ofs != wpm.ofs || w.blk != wpm.blk;
  wpm = w;
  saveWpm();
  if (reset) {   // read everything again with the new settings
    wpmForget(); memset(wpmRAbs, 0, sizeof wpmRAbs); memset(wpmCAbs, 0, sizeof wpmCAbs);
    wpmLink = false; wpmFails = 0; wpmPollMs = wpmSlowMs = 0; wpmTimeoutLog = 0; wpmErr = "not read yet";
  }
  wpmDirsUpdate();
  addLog("%s: %s saved (%s, addr %u, FC%u, offset %d, block %u)", src, wpm.name, wpm.on ? "enabled" : "disabled",
         wpm.addr, wpm.fc, wpm.ofs, wpm.blk);
  return "";
}

// ---- heat pump control (#10 phase 3): every write goes through wpmWrite()
// One register with FC06 (the WPM has no FC16), then read back. Returns an error text, empty when the value is in.
String wpmWrite(int reg, uint16_t raw) {
  if (!wpm.on || !wpmLink) return "no link to " + String(wpm.name);
  int a = reg + wpm.ofs;
  if (a < 0) return "bad register";
  MbSnap sn = mbSnap();
  String err;
  MbErr e = mbWriteSingleAt(wpm.addr, a, raw);
  if (e != MB_OK) err = "write R" + String(reg) + ": " + mbErrText(e);
  else {
    uint16_t back;
    e = mbReadAt(wpm.addr, wpm.fc, a, 1, &back);
    if (e != MB_OK) err = "read-back R" + String(reg) + ": " + mbErrText(e);
    else if (back != raw) err = "R" + String(reg) + " reads " + String(back) + " after writing " + String(raw);
    if (e == MB_OK && reg < WPM_NR) { wpmR[reg] = back; wpmROk[reg] = true; }
  }
  mbRestore(sn);
  return err;
}

float wpmSetDec(const WpmSet &s, uint16_t raw) {   // register value -> shown value
  if (s.kind == 1) return (int)raw - 19;
  if (s.kind == 2) return (int16_t)raw / (wpm.ds ? 10.0f : 1.0f);
  return (int16_t)raw;
}

// One setting by key (WPM_SETS). Refuses when the value the WPM holds now is outside the expected range: then the
// scale or the address offset is not what we think, and a write would put nonsense in.
String wpmSetOne(const WpmSet &s, float v, const char *src) {
  if (isnan(v) || v < s.lo || v > s.hi) return String(s.name) + ": out of range " + String(s.lo, s.kind == 2 ? 1 : 0) + "…" + String(s.hi, s.kind == 2 ? 1 : 0);
  if (!wpm.on || !wpmLink) return "no link to " + String(wpm.name);
  if (!wpmROk[s.reg]) {   // settings are read every 5 min: read this one now
    MbSnap sn = mbSnap();
    if (wpmRead(false, s.reg, 1) != MB_OK) { mbRestore(sn); return String(s.name) + ": cannot read R" + String(s.reg) + " (" + wpmErr + ")"; }
    mbRestore(sn);
  }
  float cur = wpmSetDec(s, wpmR[s.reg]);
  float clo = s.reg == 134 ? 0 : s.lo, chi = s.reg == 134 ? 5 : s.hi;   // the mode may be cooling (5) now
  if (cur < clo || cur > chi)
    return String(s.name) + ": R" + String(s.reg) + " reads " + String(wpmR[s.reg]) + ", outside " + String(clo, 0) + "…" + String(chi, 0) +
           " - check the address offset and the scale settings, nothing written";
  uint16_t raw = s.kind == 1 ? (uint16_t)(lroundf(v) + 19) : s.kind == 2 ? (uint16_t)(int16_t)lroundf(v * (wpm.ds ? 10 : 1)) : (uint16_t)(int16_t)lroundf(v);
  String e = wpmWrite(s.reg, raw);
  if (e.length()) { addLog("%s: %s %s not set: %s", src, wpm.name, s.name, e.c_str()); return String(s.name) + ": " + e; }
  if (s.reg == 134) addLog("%s: %s operating mode set to %s", src, wpm.name, WPM_MODE[(int)lroundf(v)]);
  else addLog("%s: %s %s (R%d) set to %s", src, wpm.name, s.name, s.reg, String(v, s.kind == 2 ? 1 : 0).c_str());
  return "";
}

// Hot water stop = a hot water block (time function 7) over the whole day, every day. The WPM's block (193..207) is
// saved first (once: a second Stop does not overwrite it with our own block) and written back on Resume.
String wpmDhwSet(bool stop, const char *src) {
  if (!wpm.on || !wpmLink) return "no link to " + String(wpm.name);
  String e = wpmWrite(192, 7);   // select time function 7 (hot water block)
  if (e.length()) return e;
  if (stop) {
    if (!wpmDhw.valid) {
      uint16_t v[15];
      MbSnap sn = mbSnap();
      int q = constrain(wpm.blk, 1, 15);
      for (int i = 0; i < 15; i += q) {
        int n = min(q, 15 - i);
        MbErr r = mbReadAt(wpm.addr, wpm.fc, 193 + i + wpm.ofs, n, v + i);
        if (r != MB_OK) { mbRestore(sn); return "cannot read the hot water block (R" + String(193 + i) + "): " + mbErrText(r); }
      }
      mbRestore(sn);
      memcpy(wpmDhw.v, v, sizeof v); wpmDhw.valid = 1; saveWpmDhw();
    }
    const uint16_t blk[][2] = {{193, 0}, {194, 0}, {195, 23}, {196, 59}, {201, 2}, {202, 2}, {203, 2}, {204, 2}, {205, 2}, {206, 2}, {207, 2}};
    for (auto &b : blk) {
      e = wpmWrite(b[0], b[1]);
      if (e.length()) { addLog("%s: %s hot water stop failed: %s", src, wpm.name, e.c_str()); return e; }
    }
    addLog("%s: %s hot water stopped (block 00:00-23:59 every day, old block saved)", src, wpm.name);
  } else {
    if (wpmDhw.valid) {
      for (int i = 0; i < 15; i++) {
        e = wpmWrite(193 + i, wpmDhw.v[i]);
        if (e.length()) { addLog("%s: %s hot water resume failed: %s", src, wpm.name, e.c_str()); return e; }
      }
      wpmDhw.valid = 0; saveWpmDhw();
      addLog("%s: %s hot water resumed (saved block written back)", src, wpm.name);
    } else {
      for (int r = 201; r <= 207; r++) {
        e = wpmWrite(r, 1);
        if (e.length()) { addLog("%s: %s hot water resume failed: %s", src, wpm.name, e.c_str()); return e; }
      }
      addLog("%s: %s hot water resumed (no saved block: block off on all days)", src, wpm.name);
    }
  }
  wpmPollMs = 0;   // read coil 125 (block active) again soon
  return "";
}

// ---- heat pump history (wpm partition)
// dir m (YYYYMMDD), h / e (YYYYMM), d (YYYY); in the current pump's folders (/m... or /2m...)
void pathWpm(char *b, char dir, uint32_t t) {
  struct tm tm; localTm(t, tm);
  const char *px = wpmI ? "/2" : "/";
  if (dir == 'm') sprintf(b, "%sm/%04d%02d%02d.bin", px, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
  else if (dir == 'd') sprintf(b, "%sd/%04d.bin", px, tm.tm_year + 1900);
  else sprintf(b, "%s%c/%04d%02d.bin", px, dir, tm.tm_year + 1900, tm.tm_mon + 1);
}
bool wpmCompOn() { return wpmCoil(80) == 1 || wpmCoil(81) == 1; }
bool wpmIsDhw(int st) { return st == 4 || st == 7; }
bool wpmIsHeat(int st) { return st == 1 || st == 2 || st == 5; }

void wpmFlush() {
  char p[24];
  for (int i = 0; i < wpmBufN; i++) { pathWpm(p, 'm', wpmBuf[i].t); appendRec(FW, p, &wpmBuf[i], sizeof(WpmMin)); }
  wpmBufN = 0;
}

void wpmFinishMin() {
  WpmAcc &a = wpmAcc;
  if (!a.t) return;
  WpmMin r;
  r.t = a.t;
  for (int k = 0; k < WPM_NT; k++) r.tp[k] = a.tn[k] ? toI16(a.ts[k] / a.tn[k]) : NOVAL;
  auto sec = [](float v) { return (uint8_t)constrain(lroundf(v), 0L, 60L); };
  r.st = a.st; r.comp = sec(a.comp); r.starts = a.starts; r.heat = sec(a.heat); r.dhw = sec(a.dhw); r.lock = sec(a.lock);
  r.wh = (uint16_t)min(65535L, (long)llround(a.wh * 10));
  memset(&a, 0, sizeof a);
  if (wpmBufN >= 5) wpmFlush();
  wpmBuf[wpmBufN++] = r;
  if (wpmBufN >= 5) wpmFlush();
  wpmTdMs = 0;   // today's numbers changed
}

// State change log: one record whenever status, fault or lock reason changes (255 = link lost)
void wpmEvent(int st, int flt, int lock) {
  if (st == wpmEvSt && flt == wpmEvFlt && lock == wpmEvLock) return;
  wpmEvSt = st; wpmEvFlt = flt; wpmEvLock = lock;
  if (!FW.ok || !timeValid()) return;
  uint32_t now = nowT(), d = dayStartOf(now);
  if (d != wpmEvDay) { wpmEvDay = d; wpmEvN = 0; }
  if (++wpmEvN > 200) { if (wpmEvN == 201) addLog("%s: more than 200 state changes today, the rest is not logged", wpm.name); return; }
  WpmEv e = {now, (uint8_t)st, (uint8_t)max(0, flt), (uint8_t)max(0, lock), 0};
  char p[24]; pathWpm(p, 'e', now);
  appendRec(FW, p, &e, sizeof e);
}

// After every poll: what held since the previous one goes into the minute being built
void wpmSample(bool ok) {
  uint32_t ms = millis();
  float dt = wpmSampleMs ? (ms - wpmSampleMs) / 1000.0f : 0;
  wpmSampleMs = ms;
  if (!ok) {
    wpmCompPrev = -1; wpmSampleMs = 0;
    if (!wpmLink && wpmEvSt != 255 && wpmEvSt != -1) wpmEvent(255, 0, 0);
    return;
  }
  dt = min(dt, wpm.poll * 3.0f);
  int st = wpmReg(14), flt = wpmReg(13), lk = wpmReg(94);
  bool comp = wpmCompOn(), start = false;
  if (wpmCoil(80) >= 0) { start = comp && wpmCompPrev == 0; wpmCompPrev = comp ? 1 : 0; }
  if (st >= 0) wpmEvent(st, max(0, flt), st == 10 ? max(0, lk) : 0);
  if (!timeValid() || !FW.ok) return;
  uint32_t now = nowT(), key = now - now % 60;
  WpmAcc &a = wpmAcc;
  if (a.t && a.t != key) wpmFinishMin();
  a.t = key;
  for (int k = 0; k < WPM_NT; k++) { float v = wpmTemp(WPM_TREG[k]); if (!isnan(v)) { a.ts[k] += v; a.tn[k]++; } }
  if (st >= 0) a.st = st;
  if (start) { wpmStarts[wpmStartN % 24] = ms; wpmStartN++; }
  if (start && a.starts < 255) a.starts++;
  if (comp) {
    a.comp += dt;
    if (wpmIsDhw(st)) a.dhw += dt; else if (wpmIsHeat(st)) a.heat += dt;
    float fl = wpmTemp(31), rt = wpmTemp(29);
    if (wpm.flow > 0 && !isnan(fl) && !isnan(rt)) a.wh += 1.163f * wpm.flow * max(0.0f, fl - rt) * dt / 3.6f;   // kW * s -> Wh
  }
  if (st == 10 || flt > 0) a.lock += dt;
}

void eachWpmMin(uint32_t t0, uint32_t t1, const WpmMinCb &cb) {
  char p[24];
  for (uint32_t d = dayStartOf(t0); d < t1; d = nextDay(d)) {
    pathWpm(p, 'm', d);
    readRecs(FW, p, sizeof(WpmMin), t0, t1, [&](const uint8_t *b) { WpmMin r; memcpy(&r, b, sizeof r); cb(r); });
  }
  for (int i = 0; i < wpmBufN; i++) if (wpmBuf[i].t >= t0 && wpmBuf[i].t < t1) cb(wpmBuf[i]);
}

// Hour h from its minute records; false when there are none
bool wpmHourOf(uint32_t h, WpmHour &r) {
  double ts[WPM_NT] = {0}; uint32_t tn[WPM_NT] = {0}, comp = 0, heat = 0, dhw = 0, lock = 0, wh = 0, n = 0, starts = 0;
  eachWpmMin(h, h + 3600, [&](const WpmMin &m) {
    for (int k = 0; k < WPM_NT; k++) if (m.tp[k] != NOVAL) { ts[k] += m.tp[k]; tn[k]++; }
    comp += m.comp; heat += m.heat; dhw += m.dhw; lock += m.lock; wh += m.wh; starts += m.starts; n++;
  });
  if (!n) return false;
  r.t = h;
  for (int k = 0; k < WPM_NT; k++) r.tp[k] = tn[k] ? (int16_t)lround(ts[k] / tn[k]) : NOVAL;
  r.comp = comp; r.heat = heat; r.dhw = dhw; r.lock = lock; r.starts = min((uint32_t)255, starts); r.n = n; r.wh = min((uint32_t)65535, (wh + 5) / 10);
  return true;
}

void eachWpmHourFiles(uint32_t t0, uint32_t t1, const WpmHourCb &cb) {
  char p[24];
  for (uint32_t m = monthStartOf(t0); m < t1; m = nextMonth(m)) {
    pathWpm(p, 'h', m);
    readRecs(FW, p, sizeof(WpmHour), t0, t1, [&](const uint8_t *b) { WpmHour r; memcpy(&r, b, sizeof r); cb(r); });
  }
}
// Hours from files, plus the ones not rolled up yet (from minutes)
void eachWpmHour(uint32_t t0, uint32_t t1, const WpmHourCb &cb) {
  eachWpmHourFiles(t0, t1, cb);
  uint32_t now = nowT(), curH = now - now % 3600, h = wpmLastHour ? wpmLastHour + 3600 : curH;
  if (h < curH - 2 * 3600) h = curH - 2 * 3600;
  for (; h <= curH; h += 3600) {
    if (h < t0 || h >= t1) continue;
    WpmHour r;
    if (wpmHourOf(h, r)) cb(r);
  }
}

// Day d from its hours (files only for the rollup); false when there are none
bool wpmDayOf(uint32_t d, WpmDay &r, bool filesOnly) {
  double ts[WPM_NT] = {0}; uint32_t tn[WPM_NT] = {0};
  memset(&r, 0, sizeof r);
  r.t = d; r.oMin = r.oMax = NOVAL;
  for (int k = 0; k < 4; k++) r.hrs[k] = 0xFFFF;
  auto add = [&](const WpmHour &h) {
    for (int k = 0; k < WPM_NT; k++) if (h.tp[k] != NOVAL) { ts[k] += (double)h.tp[k] * h.n; tn[k] += h.n; }
    if (h.tp[0] != NOVAL) {
      if (r.oMin == NOVAL || h.tp[0] < r.oMin) r.oMin = h.tp[0];
      if (h.tp[0] > r.oMax) r.oMax = h.tp[0];   // NOVAL is the smallest int16
    }
    r.comp += h.comp; r.heat += h.heat; r.dhw += h.dhw; r.lock += (h.lock + 30) / 60; r.starts += h.starts;
    if (h.starts > r.maxH) r.maxH = h.starts;
    r.wh += h.wh; r.n += h.n;
  };
  if (filesOnly) eachWpmHourFiles(d, nextDay(d), add); else eachWpmHour(d, nextDay(d), add);
  if (!r.n) return false;
  for (int k = 0; k < WPM_NT; k++) r.tp[k] = tn[k] ? (int16_t)lround(ts[k] / tn[k]) : NOVAL;
  r.el = (uint32_t)lroundf(wpm.kw * r.comp / 3.6f);
  return true;
}

void eachWpmDay(uint32_t t0, uint32_t t1, const WpmDayCb &cb) {
  char p[24];
  for (uint32_t y = yearStartOf(t0); y < t1; y = nextYear(y)) {
    pathWpm(p, 'd', y);
    readRecs(FW, p, sizeof(WpmDay), t0, t1, [&](const uint8_t *b) { WpmDay r; memcpy(&r, b, sizeof r); cb(r); });
  }
  uint32_t today = dayStartOf(nowT()), d = wpmLastDay ? nextDay(wpmLastDay) : today;
  if (d + 3 * 86400UL < today) d = dayStartOf(today - 2 * 86400UL);
  for (; d <= today; d = nextDay(d)) {
    if (d < t0 || d >= t1) continue;
    WpmDay r;
    if (wpmDayOf(d, r, false)) cb(r);
  }
}

// Every minute: finished hours and days into their files. The day record keeps the run hour counters when it is
// written within 30 min after midnight (the counters then belong to that day).
void wpmRollup() {
  if (!FW.ok || !timeValid()) return;
  uint32_t now = nowT(), key = now - now % 60, curH = now - now % 3600, today = dayStartOf(now);
  if (wpmAcc.t && wpmAcc.t < key) wpmFinishMin();   // a minute without polls (link lost)
  if (!wpmHistInit) {
    wpmHistInit = true;
    wpmLastHour = lastRecT(FW, WPM_DIRN[wpmI][1], sizeof(WpmHour));
    wpmLastDay = lastRecT(FW, WPM_DIRN[wpmI][2], sizeof(WpmDay));
  }
  char p[24];
  uint32_t h = wpmLastHour ? wpmLastHour + 3600 : curH - 8 * 86400UL;
  if (h + 8 * 86400UL < curH) h = curH - 8 * 86400UL;
  if (h < curH) wpmFlush();
  for (int guard = 0; h < curH && guard < 200; h += 3600, guard++) {
    WpmHour r;
    if (wpmHourOf(h, r)) { pathWpm(p, 'h', h); appendRec(FW, p, &r, sizeof r); }
    wpmLastHour = h;
  }
  uint32_t d = wpmLastDay ? nextDay(wpmLastDay) : dayStartOf(now - 8 * 86400UL);
  if (d + 40 * 86400UL < today) d = dayStartOf(now - 40 * 86400UL);
  for (int guard = 0; d < today && guard < 45; d = nextDay(d), guard++) {
    WpmDay r;
    if (wpmDayOf(d, r, true)) {
      if (nextDay(d) == today && now - today < 1800 && wpmLink)
        for (int k = 0; k < 4; k++) if (wpmROk[WPM_HREG[k]]) r.hrs[k] = wpmR[WPM_HREG[k]];
      pathWpm(p, 'd', d); appendRec(FW, p, &r, sizeof r);
    }
    wpmLastDay = d;
  }
}

// Today's totals and the run hours of today / this month, for /api/wpm (cached for a minute)
void wpmTodayCalc() {
  if (wpmTdMs && millis() - wpmTdMs < 60000) return;
  wpmTdMs = millis();
  for (int k = 0; k < 4; k++) wpmHrsD[k] = wpmHrsM[k] = -1;
  wpmTdOk = false;
  if (!FW.ok || !timeValid()) return;
  uint32_t today = dayStartOf(nowT()), month = monthStartOf(today);
  wpmTdOk = wpmDayOf(today, wpmTd, false);
  auto snap = [&](uint32_t d, int32_t *out) {   // counters at the end of day d
    char p[24]; pathWpm(p, 'd', d);
    readRecs(FW, p, sizeof(WpmDay), d, nextDay(d), [&](const uint8_t *b) {
      WpmDay r; memcpy(&r, b, sizeof r);
      for (int k = 0; k < 4; k++) {
        int c = wpmReg(WPM_HREG[k]);
        out[k] = r.hrs[k] != 0xFFFF && c >= r.hrs[k] ? c - r.hrs[k] : -1;
      }
    });
  };
  snap(prevDay(today), wpmHrsD);
  snap(prevDay(month), wpmHrsM);
}

void wpmClear() {
  wpmBufN = 0; memset(&wpmAcc, 0, sizeof wpmAcc);
  for (const char *d : WPM_DIRN[wpmI]) rmFiles(FW, d);
  wpmLastHour = wpmLastDay = 0; wpmHistInit = true; wpmTdMs = 0; wpmEvN = 0;
  addLog("%s history cleared by user", wpm.name);
}

// ============================================================ polling
void onPoll(bool ok) {
  if (ok) {
    failStreak = 0; lastOkMs = millis();
    if (!linkOk) {
      linkOk = true; addLog("Link up: addr %u, %lu %s", cfg.addr, (unsigned long)cfg.baud, FMT_NAME[cfg.fmt]);
      tnClear(TN_LINK, "✅ Link to the unit restored (lost for " + tgDur((millis() - tnLinkLostMs) / 1000) + ")");
    }
    if (hadFailure) { hadFailure = false; restorePending = true; restoreAtMs = millis() + cfg.restoreDelay * 1000UL; }
    energySample();
    adoptState();
    if (!restorePending && cfg.rulesOn && !prs.m) evalRules();   // rules pause during Boost / Away
  } else {
    failStreak++;
    hadFailure = true;
    if (linkOk && failStreak >= 3) {
      linkOk = false; addLog("Link lost: %s", mbLastErr.c_str());
      tnLinkLostMs = millis();
      if (tg.evLink) tnAlert(TN_LINK, "⚠️ No link to the unit (" + mbLastErr + ")");
    }
    if (failStreak >= 3) { for (int i = 0; i < NREG; i++) regOk[i] = false; lastSlowMs = 0; }
  }
}

// Single-register read with skip logic for registers that keep failing
void readSingle(int r) {
  if (regSkipUntil[r] && (int32_t)(millis() - regSkipUntil[r]) < 0) return;   // known-bad register, retry later
  uint16_t v;
  if (mbRead(3, r, 1, &v) == MB_OK) { regs[r] = v; regOk[r] = true; regFails[r] = 0; regSkipUntil[r] = 0; return; }
  regOk[r] = false;
  if (++regFails[r] >= 3) {
    regSkipUntil[r] = millis() + 60000;
    if (regFails[r] == 3) addLog("R%d does not answer (%s), retrying every 60 s", r, mbLastErr.c_str());
  }
}

void pollUnit() {
  lastPollMs = millis();
  uint16_t buf[NREG];
  bool ok = false;
  bool slowDue = !lastSlowMs || millis() - lastSlowMs >= 30000;   // settings registers every 30 s
  if (slowDue) lastSlowMs = millis();

  if (!singleMode) {
    // The unit answers at most 20 registers per request: R2..R21 in one read, R22 separately
    const int q = REG_BLOCK_LAST - REG_FIRST + 1;
    MbErr e = mbRead(3, REG_FIRST, q, buf);
    if (e == MB_OK) {
      for (int i = 0; i < q; i++) { regs[REG_FIRST + i] = buf[i]; regOk[REG_FIRST + i] = true; }
      ok = true;
      if (slowDue) for (int r = REG_BLOCK_LAST + 1; r <= REG_LAST; r++) readSingle(r);
    } else {
      // If a single read of the room temperature works, the link is fine and only block reads fail
      String blockErr = mbLastErr;
      if (mbRead(3, R_RA, 1, buf) == MB_OK) {
        singleMode = true;
        slowDue = true;
        addLog("Block read R%d-R%d failed (%s), switching to single-register reads", REG_FIRST, REG_BLOCK_LAST, blockErr.c_str());
      }
    }
  }
  if (singleMode) {
    // R12 is the link probe: if it does not answer, the unit is not reachable
    if (mbRead(3, R_RA, 1, buf) == MB_OK) {
      regs[R_RA] = buf[0]; regOk[R_RA] = true; ok = true;
      // live registers (R9..R20) every poll, settings (R2..R8, R21, R22) every 30 s
      for (int r = REG_FIRST; r <= REG_LAST; r++) {
        if (r == R_RA) continue;
        bool slow = r <= R_ADDR || r >= R_MODEL;
        if (slow && !slowDue) continue;
        readSingle(r);
      }
    }
  }
  // R0/R1 sit outside the R2..R21 block; read them on their own with the settings registers
  if (ok && slowDue) for (int r = R_RELOAD; r < REG_FIRST; r++) readSingle(r);
  onPoll(ok);
}

// ============================================================ web: helpers
void sendJson(const String &j) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}
void sendOk() { sendJson("{\"ok\":true}"); }
void sendErr(const String &e) { sendJson("{\"ok\":false,\"err\":\"" + jsonEsc(e) + "\"}"); }

// ============================================================ web: state
void handleState() {
  String j; j.reserve(1500);
  j += "{\"t\":"; j += timeValid() ? nowT() : 0;
  j += ",\"tv\":"; j += timeValid() ? "true" : "false";
  j += ",\"up\":"; j += millis() / 1000;
  j += ",\"link\":{\"ok\":"; j += linkOk ? "true" : "false";
  j += ",\"ago\":"; j += lastOkMs ? (long)((millis() - lastOkMs) / 1000) : -1L;
  j += ",\"okc\":"; j += mbOkCnt; j += ",\"errc\":"; j += mbFailCnt;
  j += ",\"err\":\""; j += jsonEsc(mbLastErr); j += "\",\"errAgo\":"; j += mbLastErrMs ? (long)((millis() - mbLastErrMs) / 1000) : -1L;
  j += ",\"echo\":"; j += echoSeen ? "true" : "false";
  j += ",\"single\":"; j += singleMode ? "true" : "false";
  j += ",\"addr\":"; j += cfg.addr; j += ",\"baud\":"; j += cfg.baud; j += ",\"fmt\":\""; j += FMT_NAME[cfg.fmt]; j += "\"}";
  j += ",\"r\":[";
  for (int i = 0; i < NREG; i++) { if (i) j += ','; if (regOk[i]) j += regs[i]; else j += "null"; }
  j += "],\"live\":{\"kept\":"; jNum(j, live.kept, 0);
  j += ",\"lost\":"; jNum(j, live.lost, 0);
  j += ",\"fan\":"; jNum(j, live.fan, 0);
  j += ",\"cool\":"; jNum(j, live.cool, 0);
  j += ",\"heating\":"; j += live.heating ? "true" : "false";
  j += "},\"des\":{\"valid\":"; j += des.valid; j += ",\"on\":"; j += des.on; j += ",\"s\":"; j += des.sup; j += ",\"e\":"; j += des.exh;
  j += "},\"rst\":{\"last\":"; j += lastRestore;
  j += ",\"pend\":"; j += restorePending ? max(0L, (long)(restoreAtMs - millis()) / 1000) : -1L;
  j += "},\"rule\":{\"on\":"; j += cfg.rulesOn; j += ",\"act\":"; j += activeRule;
  j += "},\"tmr\":{\"on\":"; j += cfg.timerOn; j += ",\"manual\":"; j += manualMs ? (long)((millis() - manualMs) / 1000) : -1L;
  j += ",\"last\":\""; j += jsonEsc(timerLast); j += '"';
  j += "},\"ac\":{\"on\":"; j += ac.on; j += ",\"st\":"; j += acSt;
  j += ",\"why\":\""; j += jsonEsc(acWhy); j += "\",\"relay\":"; j += relayState[AC_RELAY] ? 1 : 0;
  j += ",\"ago\":"; j += (long)((millis() - acSinceMs) / 1000);
  j += "},\"pr\":{\"m\":"; j += prs.m; j += ",\"s\":"; j += prs.m == 1 ? pr.bs : pr.as; j += ",\"e\":"; j += prs.m == 1 ? pr.be : pr.ae;
  j += ",\"left\":"; j += prs.m == 1 ? (long)prLeft() : -1L;
  j += ",\"prev\":{\"on\":"; j += prs.pOn; j += ",\"s\":"; j += prs.pS; j += ",\"e\":"; j += prs.pE;
  j += "}}";
  // heat pump manager, for the header pill: on, link, s since the last answer, status (+ text), fault, compressor
  j += ",\"wpm\":[";   // one entry per heat pump (header pills)
  for (int i = 0; i < WPM_N; i++) {
    WpmUse u(i);
    if (i) j += ',';
    j += "{\"hp\":"; j += i; j += ",\"name\":\""; j += jsonEsc(wpm.name); j += "\",\"on\":"; j += wpm.on; j += ",\"ok\":"; j += wpmLink ? "true" : "false";
    j += ",\"ago\":"; j += wpmOkMs ? (long)((millis() - wpmOkMs) / 1000) : -1L;
    j += ",\"err\":\""; j += jsonEsc(wpmErr); j += "\",\"st\":"; { int v = wpmReg(14); if (v < 0) j += "null"; else j += v; }
    j += ",\"stn\":\""; j += jsonEsc(wpmStTxt()); j += "\",\"flt\":"; j += max(0, wpmReg(13)); j += ",\"comp\":"; j += wpmCompOn() ? 1 : 0;
    j += '}';
  }
  j += "]}";
  sendJson(j);
}

void handleLog() {
  String j; j.reserve(6000);
  j += '[';
  for (int i = 0; i < logCount; i++) {
    int idx = (logHead - logCount + i + LOG_N) % LOG_N;
    if (i) j += ',';
    j += '"'; j += jsonEsc(logLines[idx]); j += '"';
  }
  j += ']';
  sendJson(j);
}

// ============================================================ web: control
// Manual power / speed change (web and Telegram): a manual OFF makes ByPass cond wait, and the timer revert starts
bool ctlPower(bool on, const char *src) {
  prEnd(false, src);
  if (!setPower(on, src)) return false;
  acManOff = !on;
  if (cfg.timerOn) manualMs = millis();
  return true;
}
bool ctlSpeeds(int s, int e, const char *src) {
  prEnd(false, src);
  if (!setSpeeds(s, e, src)) return false;
  if (cfg.timerOn) manualMs = millis();
  return true;
}

void handlePower() {
  if (!ctlPower(server.arg("on").toInt() == 1, "Web")) { sendErr(mbLastErr); return; }
  sendOk();
}

void handleSpeed() {
  if (!ctlSpeeds(server.arg("s").toInt(), server.arg("e").toInt(), "Web")) { sendErr(mbLastErr); return; }
  sendOk();
}

// Unit settings: /api/write?r2=19&r5=-1 ...  (registers 2..7 only)
void handleWrite() {
  const int lo[8] = {0, 0, 5, 2, 15, -9, 2, 0x28}, hi[8] = {0, 0, 30, 15, 99, 5, 20, 0xC8};
  String j = "{\"res\":[";
  bool all = true, first = true;
  for (int a = 0; a < server.args(); a++) {
    String nm = server.argName(a);
    if (nm.length() < 2 || nm[0] != 'r') continue;
    int reg = nm.substring(1).toInt(), v = server.arg(a).toInt();
    if (!first) j += ',';
    first = false;
    j += "{\"r\":"; j += reg;
    if (reg < 2 || reg > 7 || v < lo[reg] || v > hi[reg]) { j += ",\"ok\":false,\"err\":\"out of range\"}"; all = false; continue; }
    uint16_t raw = (uint16_t)(int16_t)v, back = 0;
    bool ok = writeReg(reg, raw);
    String err = ok ? "" : mbLastErr;
    if (ok) {
      if (mbRead(3, reg, 1, &back) != MB_OK) { ok = false; err = "read-back: " + mbLastErr; }
      else if (back != raw) { ok = false; err = "read-back value " + String((int16_t)back); }
    }
    if (ok) addLog("Web: R%d set to %d", reg, v);
    all &= ok;
    j += ",\"ok\":"; j += ok ? "true" : "false";
    j += ",\"err\":\""; j += jsonEsc(err); j += "\"}";
  }
  j += "],\"ok\":"; j += all ? "true" : "false"; j += '}';
  sendJson(j);
}

void handleAddr() {
  int v = server.arg("v").toInt();
  if (v < 1 || v > 16) { sendErr("address must be 1..16"); return; }
  MbErr e = mbWrite(R_ADDR, v);
  if (e == MB_EXCEPTION || e == MB_CRC) { sendErr(mbLastErr); return; }
  uint8_t old = cfg.addr;
  cfg.addr = v;
  uint16_t t;
  if (mbRead(3, R_ADDR, 1, &t) != MB_OK) {
    cfg.addr = old;
    sendErr("unit does not answer on address " + String(v) + " (" + mbLastErr + "), kept " + String(old));
    return;
  }
  saveConfig();
  addLog("Modbus address changed %u -> %d", old, v);
  sendOk();
}

// Raw access: op=r1|r2 reg cnt (coils / discrete inputs, up to 64) ; op=r3|r4 reg cnt ; op=w5 reg val (0 / 1) ;
// op=w6 reg val ; op=w16 reg vals=a,b,c. slave = Modbus address (default: the HRV); other slaves leave the HRV
// link counters alone (commissioning scans of the WPM or the basement sensors).
void handleRaw() {
  String op = server.arg("op");
  int reg = server.arg("reg").toInt();
  if (reg < 0 || reg > 65535) { sendErr("bad register"); return; }
  int slave = server.hasArg("slave") && server.arg("slave").length() ? server.arg("slave").toInt() : cfg.addr;
  if (slave < 1 || slave > 247) { sendErr("bad slave address"); return; }
  const bool hrv = slave == cfg.addr;
  MbSnap sn = mbSnap();
  MbErr e = MB_BAD;
  String vals;
  if (op == "r1" || op == "r2") {
    int cnt = constrain(server.arg("cnt").toInt(), 1, 64);
    uint8_t buf[64];
    e = mbReadBitsAt(slave, op == "r1" ? 1 : 2, reg, cnt, buf);
    if (e == MB_OK) for (int i = 0; i < cnt; i++) { if (i) vals += ','; vals += buf[i]; }
  } else if (op == "r3" || op == "r4") {
    int cnt = constrain(server.arg("cnt").toInt(), 1, 30);
    uint16_t buf[30];
    e = mbReadAt(slave, op == "r3" ? 3 : 4, reg, cnt, buf);
    if (e == MB_OK) for (int i = 0; i < cnt; i++) { if (i) vals += ','; vals += buf[i]; }
  } else if (op == "w5") {
    e = mbWriteCoilAt(slave, reg, server.arg("val").toInt() != 0);
  } else if (op == "w6") {
    e = mbWriteSingleAt(slave, reg, (uint16_t)server.arg("val").toInt());
  } else if (op == "w16") {
    String parts[30]; uint16_t buf[30];
    int n = splitCsv(server.arg("vals"), parts, 30);
    for (int i = 0; i < n; i++) buf[i] = (uint16_t)parts[i].toInt();
    e = mbWriteMultiAt(slave, reg, n, buf);
  } else { sendErr("bad op"); return; }
  String err = mbErrText(e), tx = mbTxHex, rx = mbRxHex;
  if (!hrv) mbRestore(sn);
  if (op[0] == 'w') {
    addLog("Raw %s addr %d %s%d: %s", op.c_str(), slave, op == "w5" ? "coil " : "R", reg, MB_ERR_NAME[e]);
    if (hrv) { ownWriteMs = millis(); pollNow = true; }
  }
  String j = "{\"ok\":"; j += e == MB_OK ? "true" : "false";
  j += ",\"slave\":"; j += slave;
  j += ",\"vals\":["; j += vals; j += "],\"err\":\""; j += jsonEsc(err);
  j += "\",\"tx\":\""; j += tx; j += "\",\"rx\":\""; j += rx; j += "\"}";
  sendJson(j);
}

// ============================================================ web: config
void authOff(const char *src) {
  if (auth.on) { auth.on = 0; saveAuth(); addLog("%s: web login disabled", src); }
  else Serial.println("Web login is already off.");
}

// The ways back in without the password, besides Telegram /weblogin off: the USB serial command "weblogin off"
// (115200 baud) and the BOOT button held for 10 s while running (held at power-up it starts the flash mode instead).
void authRecoverTick() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\r' && c != '\n') { if (serLine.length() < 40) serLine += c; continue; }
    serLine.trim(); serLine.toLowerCase();
    if (serLine == "weblogin off") authOff("USB serial");
    else if (serLine == "weblogin") Serial.printf("Web login is %s (user %s).\n", auth.on ? "on" : "off", auth.user);
    else if (serLine.length()) Serial.println("Commands: weblogin, weblogin off");
    serLine = "";
  }
  static uint32_t lastMs = 0;
  if (millis() - lastMs < 50) return;
  lastMs = millis();
  if (digitalRead(BOOT_BTN) == HIGH) { bootDownMs = 0; return; }
  if (!bootDownMs) { bootDownMs = millis() ? millis() : 1; return; }
  if (bootDownMs != 1 && millis() - bootDownMs >= 10000) { authOff("BOOT button"); bootDownMs = 1; }   // 1 = done, wait for release
}

// Web login: HTTP digest (RFC 7616, MD5, qop=auth), checked here and not with WebServer::authenticate(): older
// cores keep one nonce for all clients, so a second browser or any unauthenticated request logs the first one out.
// A nonce = 4 bytes millis + 4 random + MD5(key | both) (key random per boot), so every client
// can use its own for AUTH_NONCE_MS; after that (or from before a restart) the challenge says stale=true and the
// browser renews it without asking. Basic logins are refused (the password would travel in clear).
// Only a wrong password with a valid nonce counts: 10 within 2 min lock logins for 2 min.
// Not covered by digest: replay of a captured request within the nonce lifetime, and the POST body.
const uint32_t AUTH_NONCE_MS = 300000;
uint8_t authKey[32];
String authOpaque;

String hexOf(const uint8_t *b, size_t n) {
  static const char *H = "0123456789abcdef";
  String r; r.reserve(n * 2);
  for (size_t i = 0; i < n; i++) { r += H[b[i] >> 4]; r += H[b[i] & 15]; }
  return r;
}

String md5Hex(const String &t) { MD5Builder m; m.begin(); m.add(t); m.calculate(); return m.toString(); }

// MD5(key | msg): msg has a fixed length, so length extension cannot forge a nonce; MD5Builder exists in every core
String authMac(const uint8_t *msg, size_t n) {
  MD5Builder m; m.begin(); m.add(authKey, sizeof authKey); m.add((uint8_t *)msg, n); m.calculate();
  return m.toString();
}

bool sameText(const String &a, const String &b) {   // constant time for equal lengths
  if (a.length() != b.length()) return false;
  uint8_t d = 0;
  for (size_t i = 0; i < a.length(); i++) d |= (uint8_t)(a[i] ^ b[i]);
  return d == 0;
}

void authInit() {
  for (size_t i = 0; i < sizeof authKey; i += 4) { uint32_t r = esp_random(); memcpy(authKey + i, &r, 4); }
  uint8_t o[16];
  for (size_t i = 0; i < sizeof o; i += 4) { uint32_t r = esp_random(); memcpy(o + i, &r, 4); }
  authOpaque = hexOf(o, sizeof o);
}

String authNonce() {
  uint8_t m[8];
  uint32_t t = millis(), r = esp_random();
  for (int i = 0; i < 4; i++) { m[i] = t >> (24 - 8 * i); m[4 + i] = r >> (24 - 8 * i); }
  return hexOf(m, 8) + authMac(m, 8);
}

// age of a nonce we issued in ms, -1 = not ours (bad format, bad signature, before a restart)
int32_t authNonceAge(const String &n) {
  if (n.length() != 48) return -1;
  uint8_t m[8];
  for (int i = 0; i < 8; i++) {
    char hx[3] = {n[2 * i], n[2 * i + 1], 0}, *e;
    m[i] = (uint8_t)strtoul(hx, &e, 16);
    if (*e) return -1;
  }
  if (!sameText(authMac(m, 8), n.substring(16))) return -1;
  uint32_t t = ((uint32_t)m[0] << 24) | ((uint32_t)m[1] << 16) | ((uint32_t)m[2] << 8) | m[3];
  uint32_t age = millis() - t;
  return age > 0x7FFFFFFF ? -1 : (int32_t)age;
}

// value of key="…" or key=… in a digest header; the key must start the header or follow a space or comma
String authParam(const String &h, const char *key) {
  size_t kl = strlen(key);
  for (int i = h.indexOf(key); i >= 0; i = h.indexOf(key, i + 1)) {
    if (i > 0 && h[i - 1] != ' ' && h[i - 1] != ',') continue;
    int v = i + kl;
    while (v < (int)h.length() && h[v] == ' ') v++;
    if (v >= (int)h.length() || h[v] != '=') continue;
    v++;
    while (v < (int)h.length() && h[v] == ' ') v++;
    if (v < (int)h.length() && h[v] == '"') { int e = h.indexOf('"', v + 1); return e < 0 ? String("") : h.substring(v + 1, e); }
    int e = h.indexOf(',', v);
    String r = e < 0 ? h.substring(v) : h.substring(v, e);
    r.trim();
    return r;
  }
  return "";
}

const char *methodName(HTTPMethod m) {
  switch (m) {
    case HTTP_GET: return "GET";
    case HTTP_POST: return "POST";
    case HTTP_PUT: return "PUT";
    case HTTP_DELETE: return "DELETE";
    case HTTP_PATCH: return "PATCH";
    case HTTP_HEAD: return "HEAD";
    case HTTP_OPTIONS: return "OPTIONS";
    default: return "";
  }
}

bool authCheck(WebServer &s, Middleware::Callback next) {
  if (!auth.on || !auth.pass[0]) return next();
  uint32_t now = millis();
  if (authLockMs && now - authLockMs < 120000UL) { s.send(429, "text/plain", "Too many wrong logins, try again in 2 minutes"); return true; }
  authLockMs = 0;
  bool stale = false, wrong = false;
  String h = s.header("Authorization");
  if (h.startsWith("Digest ")) {
    h = h.substring(7);
    String user = authParam(h, "username"), realm = authParam(h, "realm"), nonce = authParam(h, "nonce");
    String uri = authParam(h, "uri"), resp = authParam(h, "response"), qop = authParam(h, "qop");
    String nc = authParam(h, "nc"), cnonce = authParam(h, "cnonce"), opaque = authParam(h, "opaque");
    String path = uri;
    int q = path.indexOf('?');
    if (q >= 0) path = path.substring(0, q);
    int32_t age = authNonceAge(nonce);
    if (age < 0 || !sameText(opaque, authOpaque)) stale = true;   // not our nonce (e.g. from before a restart): renew, no count
    else if (realm != AUTH_REALM || path != s.uri() || resp.length() != 32 || (qop.length() && qop != "auth")) wrong = true;
    else {
      String ha1 = md5Hex(user + ':' + realm + ':' + auth.pass);
      String ha2 = md5Hex(String(methodName(s.method())) + ':' + uri);
      String exp = qop.length() ? md5Hex(ha1 + ':' + nonce + ':' + nc + ':' + cnonce + ":auth:" + ha2) : md5Hex(ha1 + ':' + nonce + ':' + ha2);
      resp.toLowerCase();
      if (!sameText(user, auth.user) || !sameText(exp, resp)) wrong = true;
      else if ((uint32_t)age < AUTH_NONCE_MS) return next();
      else stale = true;
    }
  } else if (h.length()) wrong = true;   // Basic or another scheme
  if (wrong) {
    authFailMs[authFailN] = now ? now : 1; authFailN = (authFailN + 1) % 10;
    uint32_t oldest = authFailMs[authFailN];   // the 10th last wrong login, this one included
    if (oldest && now - oldest < 120000UL) {
      authLockMs = now ? now : 1;
      memset(authFailMs, 0, sizeof authFailMs);
      addLog("Web: 10 wrong logins within 2 min (last from %s), logins locked for 2 min", s.client().remoteIP().toString().c_str());
    }
  }
  String c = String("Digest realm=\"") + AUTH_REALM + "\", qop=\"auth\", algorithm=MD5, nonce=\"" + authNonce() + "\", opaque=\"" + authOpaque + "\"";
  if (stale) c += ", stale=true";
  s.sendHeader("WWW-Authenticate", c);
  s.send(401, "text/plain", "Login required");
  return true;
}

void handleConfigGet() {
  String j; j.reserve(2500);
  j += "{\"link\":{\"addr\":"; j += cfg.addr; j += ",\"baud\":"; j += cfg.baud; j += ",\"fmt\":"; j += cfg.fmt;
  j += ",\"poll\":"; j += cfg.pollSec; j += ",\"to\":"; j += cfg.timeoutMs;
  j += ",\"wfc\":"; j += cfg.writeFc;
  j += "},\"rst\":{\"on\":"; j += cfg.autoRestart; j += ",\"delay\":"; j += cfg.restoreDelay;
  j += "},\"rules\":{\"on\":"; j += cfg.rulesOn; j += ",\"hyst\":"; jNum(j, cfg.hyst, 1);
  j += ",\"hold\":"; j += cfg.holdMin; j += ",\"fb\":"; j += cfg.fallback; j += ",\"list\":[";
  for (int i = 0; i < cfg.nRules; i++) {
    const Rule &r = cfg.rules[i];
    if (i) j += ',';
    j += '['; j += r.en; j += ','; jNum(j, r.outMin, 1); j += ','; jNum(j, r.outMax, 1); j += ',';
    jNum(j, r.roomMin, 1); j += ','; jNum(j, r.roomMax, 1); j += ','; j += r.cmp; j += ','; jNum(j, r.d, 1);
    j += ','; j += r.sup; j += ','; j += r.exh; j += ']';
  }
  j += "]},\"tmr\":{\"on\":"; j += cfg.timerOn; j += ",\"rev\":"; j += cfg.revertMin; j += ",\"d\":[";
  for (int d = 0; d < 7; d++) {
    if (d) j += ',';
    j += '[';
    for (int k = 0; k < 2; k++) {
      const Period &p = cfg.tmr[d][k];
      if (k) j += ',';
      j += '['; j += p.en; j += ','; j += p.on; j += ','; j += p.off; j += ']';
    }
    j += ']';
  }
  j += "]},\"en\":{\"hp\":"; jNum(j, cfg.heatPrice, 2); j += ",\"ep\":"; jNum(j, cfg.elPrice, 2);
  j += ",\"flow\":[";
  for (int i = 0; i < 11; i++) { if (i) j += ','; j += cfg.flow[i]; }
  j += "],\"fanw\":[";
  for (int i = 0; i < 11; i++) { if (i) j += ','; j += cfg.fanW[i]; }
  j += "]},\"ac\":{\"on\":"; j += ac.on; j += ",\"tgt\":"; j += ac.tgt; j += ",\"d\":"; j += ac.d;
  j += ",\"hyst\":"; j += ac.hyst; j += ",\"hold\":"; j += ac.hold; j += ",\"hrs\":"; j += ac.hrs;
  j += ",\"from\":"; j += ac.from; j += ",\"to\":"; j += ac.to;
  j += "},\"pr\":{\"bs\":"; j += pr.bs; j += ",\"be\":"; j += pr.be; j += ",\"bm\":"; j += pr.bm;
  j += ",\"as\":"; j += pr.as; j += ",\"ae\":"; j += pr.ae;
  j += "},\"auth\":{\"on\":"; j += auth.on; j += ",\"user\":\""; j += jsonEsc(auth.user);
  j += "\",\"set\":"; j += auth.pass[0] ? 1 : 0;
  j += "},\"tg\":{\"on\":"; j += tg.on; j += ",\"tok\":\""; j += jsonEsc(tgMasked()); j += "\",\"poll\":"; j += tg.poll;
  j += ",\"chats\":[";
  bool first = true;
  for (int i = 0; i < TG_CHATS; i++) {
    if (!tg.chat[i]) continue;
    if (!first) j += ',';
    first = false;
    j += "[\""; j += i64s(tg.chat[i]); j += "\",\""; j += jsonEsc(tg.name[i]); j += "\",";
    j += (tn.al >> i) & 1; j += ','; j += (tn.rp >> i) & 1; j += ']';
  }
  j += "],\"ev\":{\"link\":"; j += tg.evLink; j += ",\"boot\":"; j += tg.evBoot; j += ",\"sens\":"; j += tg.evSens;
  j += ",\"sensMin\":"; j += tg.sensMin; j += ",\"wall\":"; j += tg.evWall; j += ",\"frost\":"; j += tg.evFrost;
  j += ",\"frostT\":"; j += tg.frostT; j += ",\"hot\":"; j += tg.evHot; j += ",\"hotT\":"; j += tg.hotT;
  j += ",\"byp\":"; j += tg.evByp; j += ",\"spl\":"; j += tg.evSpl; j += ",\"filt\":"; j += tn.evFilt;
  j += ",\"filtH\":"; j += tn.filtH; j += ",\"health\":"; j += tn.evHealth; j += ",\"rate\":"; j += tg.rate;
  j += ",\"bsRh\":"; j += bsn.evRh; j += ",\"bsRhMax\":"; j += bsn.rhMax; j += ",\"bsRhH\":"; j += bsn.rhH;
  j += ",\"bsCold\":"; j += bsn.evCold; j += ",\"bsColdT\":"; j += bsn.coldT; j += ",\"bsLim\":"; j += bsn.evLim; j += ",\"bsSen\":"; j += bsn.evSen;
  j += ",\"hpFlt\":"; j += hpn.evFlt; j += ",\"hpPres\":"; j += hpn.evPres; j += ",\"hpLock\":"; j += hpn.evLock; j += ",\"hpEvu\":"; j += hpn.evEvu;
  j += ",\"hpCyc\":"; j += hpn.evCyc; j += ",\"hpCycN\":"; j += hpn.cycN; j += ",\"hpLink\":"; j += hpn.evLink;
  j += "},\"rep\":{\"on\":"; j += tg.repOn; j += ",\"at\":"; j += tg.repAt;
  j += "}}}";
  sendJson(j);
}

void handleConfigSet() {
  String sec = server.arg("section");
  if (sec == "link") {
    const uint32_t okBaud[] = {1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200};
    uint32_t b = server.arg("baud").toInt();
    bool good = false;
    for (uint32_t x : okBaud) if (x == b) good = true;
    if (!good) { sendErr("bad baud"); return; }
    cfg.addr = constrain(server.arg("addr").toInt(), 1, 247);
    cfg.baud = b;
    cfg.fmt = constrain(server.arg("fmt").toInt(), 0, 3);
    cfg.pollSec = constrain(server.arg("poll").toInt(), 1, 60);
    cfg.timeoutMs = constrain(server.arg("to").toInt(), 50, 2000);
    cfg.writeFc = server.arg("wfc").toInt() == 16 ? 16 : 6;
    uartApply();
    singleMode = false; echoSeen = false; pollNow = true;
    memset(regFails, 0, sizeof regFails); memset(regSkipUntil, 0, sizeof regSkipUntil);
    addLog("Link settings: addr %u, %lu %s, write FC%02u", cfg.addr, (unsigned long)cfg.baud, FMT_NAME[cfg.fmt], cfg.writeFc);
  } else if (sec == "rst") {
    cfg.autoRestart = server.arg("on").toInt() ? 1 : 0;
    cfg.restoreDelay = constrain(server.arg("delay").toInt(), 0, 600);
  } else if (sec == "rules") {
    int n = constrain(server.arg("n").toInt(), 0, MAX_RULES);
    for (int i = 0; i < n; i++) {
      String f[9];
      if (splitCsv(server.arg("r" + String(i)), f, 9) != 9) { sendErr("rule " + String(i + 1) + ": bad format"); return; }
      Rule r;
      r.en = f[0].toInt() ? 1 : 0;
      r.outMin = parseF(f[1]); r.outMax = parseF(f[2]); r.roomMin = parseF(f[3]); r.roomMax = parseF(f[4]);
      r.cmp = constrain(f[5].toInt(), 0, 2);
      r.d = isnan(parseF(f[6])) ? 0 : parseF(f[6]);
      r.sup = constrain(f[7].toInt(), 0, 10); r.exh = constrain(f[8].toInt(), 0, 10);
      cfg.rules[i] = r;
    }
    cfg.nRules = n;
    cfg.rulesOn = server.arg("on").toInt() ? 1 : 0;
    cfg.hyst = constrain(parseF(server.arg("hyst")), 0.0f, 5.0f);
    if (isnan(cfg.hyst)) cfg.hyst = 1;
    cfg.holdMin = constrain(server.arg("hold").toInt(), 0, 240);
    cfg.fallback = server.arg("fb").toInt() == 1 ? 1 : 0;
    activeRule = RULE_UNSET;
    addLog("Temperature rules saved (%d rules, %s)", n, cfg.rulesOn ? "enabled" : "disabled");
  } else if (sec == "tmr") {
    Period t[7][2];
    for (int d = 0; d < 7; d++) {
      String f[6];   // en,on,off,en,on,off
      if (splitCsv(server.arg("d" + String(d)), f, 6) != 6) { sendErr("day " + String(d + 1) + ": bad format"); return; }
      for (int k = 0; k < 2; k++) {
        Period p = {(uint8_t)(f[3 * k].toInt() ? 1 : 0), (uint16_t)constrain(f[3 * k + 1].toInt(), 0, 1439),
                    (uint16_t)constrain(f[3 * k + 2].toInt(), 0, 1439), 0};
        if (p.en && p.off == p.on) { sendErr("day " + String(d + 1) + " period " + String(k + 1) + ": OFF must differ from ON"); return; }
        t[d][k] = p;
      }
    }
    memcpy(cfg.tmr, t, sizeof t);
    cfg.timerOn = server.arg("on").toInt() ? 1 : 0;
    cfg.revertMin = constrain(server.arg("rev").toInt(), 0, 1440);
    lastTimerKey = -1;
    addLog("Weekly timer saved (%s)", cfg.timerOn ? "enabled" : "disabled");
    saveConfig();
    applyTimerNow("Timer (saved)");
  } else if (sec == "en") {
    float hp = parseF(server.arg("hp")), ep = parseF(server.arg("ep"));
    if (!isnan(hp)) cfg.heatPrice = hp;
    if (!isnan(ep)) cfg.elPrice = ep;
    String f[11];
    if (server.hasArg("flow") && splitCsv(server.arg("flow"), f, 11) == 11)
      for (int i = 0; i < 11; i++) cfg.flow[i] = constrain(f[i].toInt(), 0, 2000);
    if (server.hasArg("fanw") && splitCsv(server.arg("fanw"), f, 11) == 11)
      for (int i = 0; i < 11; i++) cfg.fanW[i] = constrain(f[i].toInt(), 0, 2000);
    cfg.flow[0] = cfg.fanW[0] = 0;
  } else if (sec == "ac") {   // integers only; stored under its own key, not in cfg
    auto num = [](const char *k, int lo, int hi, int def) {
      String v = server.arg(k); v.trim();
      return v.length() ? constrain((int)lroundf(v.toFloat()), lo, hi) : def;
    };
    AcCfg a = ac;
    a.on = server.arg("on").toInt() ? 1 : 0;
    a.tgt = num("tgt", 10, 35, 23); a.d = num("d", 0, 15, 2); a.hyst = num("hyst", 0, 5, 1);
    a.hold = num("hold", 0, 240, 5);
    a.hrs = server.arg("hrs").toInt() ? 1 : 0;
    a.from = num("from", 0, 1439, 1320); a.to = num("to", 0, 1439, 480);
    String e = acApply(a, "Web");
    if (e.length()) { sendErr(e); return; }
    sendOk();
    return;
  } else if (sec == "auth") {   // own key, not in cfg
    String u = server.arg("user"), p = server.arg("pass");
    u.trim();
    bool on = server.arg("on").toInt() != 0;
    if (!u.length() || u.length() >= sizeof auth.user || u.indexOf('"') >= 0 || u.indexOf(':') >= 0) { sendErr("user name: 1–23 characters, no \" or :"); return; }
    if (p.length() && (p.length() < 6 || p.length() >= sizeof auth.pass)) { sendErr("password: 6–31 characters"); return; }
    if (on && !p.length() && !auth.pass[0]) { sendErr("enter a password"); return; }
    auth.on = on;
    strlcpy(auth.user, u.c_str(), sizeof auth.user);
    if (p.length()) strlcpy(auth.pass, p.c_str(), sizeof auth.pass);
    saveAuth();
    addLog("Web: login %s (user %s%s)", on ? "enabled" : "disabled", auth.user, p.length() ? ", new password" : "");
    sendOk();
    return;
  } else if (sec == "pr") {   // own key, not in cfg
    auto num = [](const char *k, int lo, int hi, int def) {
      String v = server.arg(k); v.trim();
      return v.length() ? constrain((int)lroundf(v.toFloat()), lo, hi) : def;
    };
    pr.bs = num("bs", 1, 10, 10); pr.be = num("be", 1, 10, 10); pr.bm = num("bm", 5, 240, 30);
    pr.as = num("as", 1, 10, 2); pr.ae = num("ae", 1, 10, 2);
    savePr();
    addLog("Web: Boost S%d / E%d for %d min, Away S%d / E%d saved", pr.bs, pr.be, pr.bm, pr.as, pr.ae);
    sendOk();
    return;
  } else if (sec == "tg") {   // own key, not in cfg
    auto num = [](const char *k, int lo, int hi, int def) {
      String v = server.arg(k); v.trim();
      return v.length() ? constrain((int)lroundf(v.toFloat()), lo, hi) : def;
    };
    auto flag = [](const char *k) -> uint8_t { return server.arg(k).toInt() ? 1 : 0; };
    TgCfg t = tg;
    String tok = server.arg("tok"); tok.trim();
    if (tok.length()) {   // empty keeps the saved token
      int c = tok.indexOf(':');
      bool good = c >= 5 && (int)tok.length() - c - 1 >= 30 && (int)tok.length() < TG_TOK;
      for (int i = 0; good && i < (int)tok.length(); i++) {
        char x = tok[i];
        good = i < c ? isdigit((uint8_t)x) : i == c || isalnum((uint8_t)x) || x == '_' || x == '-';
      }
      if (!good) { sendErr("this does not look like a bot token (123456789:AA…)"); return; }
      strlcpy(t.tok, tok.c_str(), TG_TOK);
    }
    t.on = flag("on");
    t.poll = num("poll", 2, 60, 5);
    memset(t.chat, 0, sizeof t.chat); memset(t.name, 0, sizeof t.name);
    TnCfg n2 = tn; n2.al = n2.rp = 0;
    for (int i = 0, n = 0; i < TG_CHATS; i++) {
      String id = server.arg("id" + String(i)), raw = server.arg("nm" + String(i)), nm;
      id.trim(); raw.trim();
      for (unsigned k = 0; k < raw.length(); k++) if ((uint8_t)raw[k] >= 32) nm += raw[k];
      if (!id.length() && !nm.length()) continue;
      bool good = id.length() > 0 && id.length() <= 16;
      for (unsigned k = 0; good && k < id.length(); k++) good = isdigit((uint8_t)id[k]) || (k == 0 && id[k] == '-' && id.length() > 1);
      int64_t v = good ? strtoll(id.c_str(), nullptr, 10) : 0;
      if (!v) { sendErr("chat " + String(i + 1) + ": the ID must be a number"); return; }
      if (nm.length() > TG_NAME - 1) { sendErr("chat " + String(i + 1) + ": name is too long"); return; }
      for (int k = 0; k < n; k++) if (t.chat[k] == v) { sendErr("chat " + id + " is listed twice"); return; }
      t.chat[n] = v;
      strlcpy(t.name[n], nm.length() ? nm.c_str() : id.c_str(), TG_NAME);
      if (flag(("al" + String(i)).c_str())) n2.al |= 1 << n;
      if (flag(("rp" + String(i)).c_str())) n2.rp |= 1 << n;
      n++;
    }
    t.evLink = flag("link"); t.evBoot = flag("boot"); t.evSens = flag("sens"); t.evWall = flag("wall");
    t.evFrost = flag("frost"); t.evHot = flag("hot"); t.evByp = flag("byp"); t.evSpl = flag("spl");
    t.sensMin = num("sensMin", 1, 120, 10); t.rate = num("rate", 0, 240, 30);
    t.frostT = num("frostT", -20, 20, 5); t.hotT = num("hotT", 15, 40, 28);
    t.repOn = flag("rep"); t.repAt = num("at", 0, 1439, 1260);
    n2.evFilt = flag("filt"); n2.evHealth = flag("health"); n2.filtH = num("filtH", 100, 9000, 2000);
    BsTn b2 = bsn;   // basement alerts: own key "bsn"; older pages without these fields keep them
    if (server.hasArg("bsRh")) {
      b2.evRh = flag("bsRh"); b2.rhMax = num("bsRhMax", 40, 99, 75); b2.rhH = num("bsRhH", 1, 48, 6);
      b2.evCold = flag("bsCold"); b2.coldT = num("bsColdT", -10, 20, 5); b2.evLim = flag("bsLim"); b2.evSen = flag("bsSen");
    }
    HpTn h2 = hpn;   // heat pump alerts: own key "hpn"; older pages without these fields keep them
    if (server.hasArg("hpFlt")) {
      h2.evFlt = flag("hpFlt"); h2.evPres = flag("hpPres"); h2.evLock = flag("hpLock"); h2.evEvu = flag("hpEvu");
      h2.evCyc = flag("hpCyc"); h2.cycN = num("hpCycN", 2, 20, 4); h2.evLink = flag("hpLink");
    }
    if (memcmp(&h2, &hpn, sizeof hpn)) { hpn = h2; saveHpn(); }
    bool newTok = strcmp(t.tok, tg.tok) != 0;
    tg = t;
    saveTg();
    tn = n2;
    saveTn();
    if (memcmp(&b2, &bsn, sizeof bsn)) { bsn = b2; saveBsn(); }
    if (newTok) { tgTls.stop(); tgFresh = true; tgOffset = 0; tgQLen = 0; tgErr = ""; tgErrMs = 0; tgOkMs = 0; tgCmdsDue = true; }
    if (tgRejId && tgChatIdx(tgRejId) >= 0) tgRejId = 0;
    tgBackoff = 0; tgNextMs = millis(); tgPollMs = 0;
    addLog("Telegram saved (%s, %d chat%s)", tg.on ? "enabled" : "disabled", tgChatCount(), tgChatCount() == 1 ? "" : "s");
    sendOk();
    return;
  } else if (sec == "dbg") {       // op add | edit | del, src 0..9; name, inv (digital); vs, rl, r25, beta, ofs (NTC)
    int src = server.hasArg("src") ? server.arg("src").toInt() : -1;
    String op = server.arg("op");
    if (src < 0 || src >= DBG_NSRC) { sendErr("bad input"); return; }
    DbgCh &c = dbg.ch[src];
    if (op == "del") {
      if (!c.used) { sendErr("no such channel"); return; }
      addLog("Debug channel deleted: %s (%s)", c.name, DBG_SRC[src]);
      bool inv = c.inv;
      memset(&c, 0, sizeof c);
      saveDbg();
      if (src < 8) { if (inv) dbgInOk = false; } else dbgAnReset(src - 8);
      sendOk();
      return;
    }
    if (op != "add" && op != "edit") { sendErr("bad op"); return; }
    if (op == "add" && c.used) { sendErr(String(DBG_SRC[src]) + " is already used"); return; }
    if (op == "edit" && !c.used) { sendErr("no such channel"); return; }
    String name = server.arg("name"); name.trim();
    int chars = 0;
    for (unsigned i = 0; i < name.length(); i++) if (((uint8_t)name[i] & 0xC0) != 0x80) chars++;
    if (!name.length()) { sendErr("name is empty"); return; }
    if (chars > DBG_NAME_CH || name.length() >= (unsigned)DBG_NAME) { sendErr("name is too long (15 max)"); return; }
    auto num = [](const char *k, float lo, float hi, float d) { float v = parseF(server.arg(k)); return isnan(v) ? d : constrain(v, lo, hi); };
    DbgCh n;
    memset(&n, 0, sizeof n);
    n.used = 1;
    strlcpy(n.name, name.c_str(), DBG_NAME);
    if (src < 8) n.inv = server.arg("inv").toInt() ? 1 : 0;
    else {
      n.vs = roundf(num("vs", 1, 6, 5) * 100) / 100; n.rl = roundf(num("rl", 10, 1e6, src == 9 ? 200 : 10000));
      n.r25 = roundf(num("r25", 100, 1e6, 10000)); n.beta = roundf(num("beta", 1000, 10000, 3950));
      n.ofs = roundf(num("ofs", -20, 20, 0) * 10) / 10;
    }
    bool inv = src < 8 && n.inv != c.inv;
    c = n;
    saveDbg();
    if (inv) dbgInOk = false;        // the next read takes the new polarity without counting a change
    if (src >= 8) dbgAnReset(src - 8);
    addLog("Debug channel %s: %s (%s)", op == "add" ? "added" : "saved", c.name, DBG_SRC[src]);
    sendOk();
    return;
  } else if (sec == "wpm") {       // own key "wpm" / "wpm2", not in cfg; only the fields it gets; hp=0|1
    WpmUse u(wpmArg());
    auto num = [](const char *k, int d) { return server.hasArg(k) && server.arg(k).length() ? (int)server.arg(k).toInt() : d; };
    WpmCfg w = wpm;
    if (server.hasArg("name")) { String n = server.arg("name"); n.trim(); if (!n.length() || n.length() >= sizeof w.name) { sendErr("name: 1–15 characters"); return; } strlcpy(w.name, n.c_str(), sizeof w.name); }
    w.on = num("on", w.on) ? 1 : 0; w.addr = constrain(num("addr", w.addr), 0, 255); w.fc = num("fc", w.fc);
    w.ofs = num("ofs", w.ofs); w.ts = num("ts", w.ts); w.blk = constrain(num("blk", w.blk), 1, 20);
    w.poll = constrain(num("poll", w.poll), 5, 120);
    w.ds = num("ds", w.ds) ? 1 : 0;
    if (server.hasArg("flow")) w.flow = parseF(server.arg("flow"));
    if (server.hasArg("kw")) w.kw = parseF(server.arg("kw"));
    String e = wpmApply(w, "Web");
    if (e.length()) { sendErr(e); return; }
    sendOk();
    return;
  } else if (sec == "bs") {        // own key "bs", not in cfg
    auto num = [](const char *k, float lo, float hi, float d) { float v = parseF(server.arg(k)); return isnan(v) ? d : constrain(v, lo, hi); };
    auto flag = [](const char *k, uint8_t d) -> uint8_t { return server.hasArg(k) ? (server.arg(k).toInt() ? 1 : 0) : d; };
    BsCfg b = bs;
    b.on = flag("on", b.on); b.dry = flag("dry", b.dry); b.temp = flag("temp", b.temp); b.hrs = flag("hrs", b.hrs);
    b.aIn = (uint8_t)lroundf(num("aIn", 1, 247, b.aIn)); b.aOut = (uint8_t)lroundf(num("aOut", 1, 247, b.aOut));
    b.fc = (uint8_t)lroundf(num("fc", 3, 4, b.fc)); b.reg = (uint16_t)lroundf(num("reg", 0, 65535, b.reg));
    b.rhTgt = (uint8_t)lroundf(num("rhTgt", 30, 90, b.rhTgt)); b.rhHyst = (uint8_t)lroundf(num("rhHyst", 1, 20, b.rhHyst));
    b.dAH = roundf(num("dAH", 0.2f, 5, b.dAH) * 10) / 10; b.dHyst = roundf(num("dHyst", 0.1f, 3, b.dHyst) * 10) / 10;
    b.tLo = (int8_t)lroundf(num("tLo", 0, 25, b.tLo)); b.tHi = (int8_t)lroundf(num("tHi", 5, 35, b.tHi));
    b.dT = (int8_t)lroundf(num("dT", 1, 15, b.dT)); b.tHyst = (int8_t)lroundf(num("tHyst", 0, 5, b.tHyst));
    b.toMin = (int8_t)lroundf(num("toMin", -30, 20, b.toMin));
    b.hold = (uint16_t)lroundf(num("hold", 0, 240, b.hold)); b.maxDay = (uint16_t)lroundf(num("maxDay", 0, 1440, b.maxDay));
    b.runMin = (uint16_t)lroundf(num("runMin", 5, 480, b.runMin));
    b.from = (uint16_t)lroundf(num("from", 0, 1439, b.from)); b.to = (uint16_t)lroundf(num("to", 0, 1439, b.to));
    String e = bsApply(b, "Web");
    if (e.length()) { sendErr(e); return; }
    sendOk();
    return;
  } else { sendErr("unknown section"); return; }
  saveConfig();
  sendOk();
}

// ============================================================ web: Telegram
void handleTgGet() {
  uint32_t now = millis();
  auto ago = [&](uint32_t t) { return String(t ? (long)((now - t) / 1000) : -1L); };
  String j; j.reserve(300);
  j += "{\"st\":"; j += tgSt; j += ",\"ok\":"; j += ago(tgOkMs);
  j += ",\"err\":\""; j += jsonEsc(tgErr); j += "\",\"errAgo\":"; j += tgErr.length() ? ago(tgErrMs) : String(-1);
  j += ",\"upd\":"; j += ago(tgUpdMs); j += ",\"sent\":"; j += tgSent; j += ",\"q\":"; j += tgQLen;
  j += ",\"heap\":"; j += ESP.getFreeHeap();
  j += ",\"filt\":{\"h\":"; j += String(filt.runMin / 60.0f, 1); j += ",\"at\":"; j += filt.resetT; j += '}';
  j += ",\"rej\":";
  if (tgRejId) { j += "{\"id\":\""; j += i64s(tgRejId); j += "\",\"name\":\""; j += jsonEsc(tgRejName); j += "\",\"ago\":"; j += ago(tgRejMs); j += '}'; }
  else j += "null";
  j += '}';
  sendJson(j);
}

void handleTgTest() {
  if (!tg.on) { sendErr("the bot is disabled"); return; }
  if (!tg.tok[0] || !tgChatCount()) { sendErr("set the token and at least one chat first"); return; }
  tgQueueAll("✅ Test message from the HRV controller (http://" + local_IP.toString() + "/)");
  addLog("Telegram: test message queued");
  sendOk();
}

// ============================================================ web: split ACs (IR)
// kind 1 ACs are controlled by state (on, mode, temp, fan, swing); kind 2 by recorded command index.
int splArg() {   // id of an existing AC, or -1
  if (!server.hasArg("id")) return -1;
  int i = server.arg("id").toInt();
  return i >= 0 && i < SPL_MAX && splUsed(i) ? i : -1;
}

// trimmed name without control characters; "" if empty or too long
String nameArg(const char *k, String &err) {
  String s = server.arg(k), o;
  s.trim();
  for (unsigned i = 0; i < s.length(); i++) if ((uint8_t)s[i] >= 32) o += s[i];
  if (!o.length()) { err = "name is empty"; return ""; }
  if (o.length() > SPL_STR - 1) { err = "name is too long"; return ""; }
  return o;
}

void handleSplitGet() {
  String j; j.reserve(3500);
  j += "{\"max\":"; j += SPL_MAX; j += ",\"acRelay\":"; j += ac.on ? 1 : 0; j += ",\"bsRelay\":"; j += bs.on ? 1 : 0;
  j += ",\"free\":[";
  bool first = true;
  for (int r = 1; r <= 8; r++) if (!relayTaken(r, -1)) { if (!first) j += ','; j += r; first = false; }
  j += "],\"list\":[";
  first = true;
  for (int i = 0; i < SPL_MAX; i++) {
    if (!splUsed(i)) continue;
    const SplitUnit &u = spl[i]; const SplitRun &r = splRun[i];
    if (!first) j += ',';
    first = false;
    j += "{\"id\":"; j += i;
    j += ",\"name\":\""; j += jsonEsc(u.name);
    j += "\",\"relay\":"; j += u.relay; j += ",\"kind\":"; j += u.kind;
    j += ",\"proto\":\""; if (u.kind == 1) j += jsonEsc(protoName(u.proto));
    j += "\",\"model\":\""; if (u.kind == 1) j += jsonEsc(modelName(u.proto, u.model));
    j += "\",\"st\":{\"on\":"; j += u.st.on; j += ",\"mode\":"; j += u.st.mode; j += ",\"temp\":"; j += u.st.temp;
    j += ",\"fan\":"; j += u.st.fan; j += ",\"swing\":"; j += u.st.swing;
    j += "},\"ago\":"; j += r.tx ? (long)((millis() - r.txMs) / 1000) : -1L;
    j += ",\"cmds\":[";
    for (int c = 0; c < u.nCmd; c++) { if (c) j += ','; j += '"'; j += jsonEsc(u.cmd[c]); j += '"'; }
    j += "],\"last\":\""; if (u.kind == 2 && r.last >= 0 && r.last < u.nCmd) j += jsonEsc(u.cmd[r.last]);
    j += "\",\"offCmd\":"; j += u.offCmd;
    long in = r.offSet ? max(0L, (long)(int32_t)(r.offAtMs - millis()) / 1000) : -1L;
    j += ",\"offIn\":"; j += in;
    j += ",\"offT\":"; j += in >= 0 && timeValid() ? (unsigned long)(nowT() + in) : 0UL;
    bool fb = splFb >> i & 1; int c = fb ? splComp(i) : -1;
    j += ",\"fb\":"; j += fb ? 1 : 0;
    j += ",\"comp\":"; if (c < 0) j += "null"; else j += c;
    j += ",\"compS\":"; j += c < 0 ? -1L : (long)splCompSec(i);
    j += '}';
  }
  j += "]}";
  sendJson(j);
}

// add (id -1) or change an AC: name, relay, offCmd (kind 2)
void handleSplitCfg() {
  int id = server.arg("id").toInt();
  String err, name = nameArg("name", err);
  if (!name.length()) { sendErr(err); return; }
  int relay = server.arg("relay").toInt();
  if (relay < 1 || relay > 8) { sendErr("bad relay"); return; }
  bool add = id < 0;
  if (!add && (id >= SPL_MAX || !splUsed(id))) { sendErr("no such AC"); return; }
  if (relayTaken(relay, add ? -1 : id)) {
    sendErr("relay " + String(relay) + " is in use" + (relay == AC_RELAY + 1 && ac.on ? " by ByPass cond" : relay == BS_RELAY + 1 && bs.on ? " by Basement vent" : ""));
    return;
  }
  if (add) {
    for (id = 0; id < SPL_MAX && splUsed(id); id++) {}
    if (id >= SPL_MAX) { sendErr("no free slot"); return; }
    SplitUnit &u = spl[id];
    memset(&u, 0, sizeof u);
    u.magic = SPL_MAGIC; u.proto = -1; u.model = -1; u.offCmd = -1;
    u.st = {0, 1, 24, 0, 0};
    splRun[id] = {0, 0, 0, -1, false, false, false};
    splDelFiles(id);   // leftovers of an AC deleted while the file system was not available
  }
  SplitUnit &u = spl[id];
  strlcpy(u.name, name.c_str(), SPL_STR);
  u.relay = relay;
  if (server.hasArg("offCmd")) {
    int c = server.arg("offCmd").toInt();
    u.offCmd = u.kind == 2 && c >= 0 && c < u.nCmd ? c : -1;
    if (u.offCmd < 0) splRun[id].offSet = false;
  }
  if (server.hasArg("fb") || add) {
    uint8_t f = server.arg("fb").toInt() ? (splFb | 1 << id) : (splFb & ~(1 << id));
    if (f != splFb) { splFb = f; splFbSave(); }
  }
  splSave(id);
  String fbTxt = splFb >> id & 1 ? ", compressor feedback on X" + String(relay) : String("");
  addLog("Split AC %s: %s (relay %d%s)", add ? "added" : "saved", u.name, relay, fbTxt.c_str());
  sendJson("{\"ok\":true,\"id\":" + String(id) + "}");
}

void handleSplitDel() {
  int i = splArg();
  if (i < 0) { sendErr("no such AC"); return; }
  addLog("Split AC deleted: %s", spl[i].name);
  splDelFiles(i);
  memset(&spl[i], 0, sizeof(SplitUnit));
  splRun[i] = {0, 0, 0, -1, false, false, false};
  splSave(i);
  if (splFb >> i & 1) { splFb &= ~(1 << i); splFbSave(); }
  sendOk();
}

void handleSplitSend() {
  int i = splArg();
  if (i < 0) { sendErr("no such AC"); return; }
  SplitUnit &u = spl[i];
  if (u.kind == 1) {
    auto n = [](const char *k, int lo, int hi) { return constrain((int)server.arg(k).toInt(), lo, hi); };
    SplitSt s = {(uint8_t)(n("on", 0, 1)), (uint8_t)n("mode", 0, 4), (uint8_t)n("temp", 16, 30), (uint8_t)n("fan", 0, 5), (uint8_t)n("swing", 0, 1)};
    if (!splSendState(i, s, "Web")) { sendErr(protoName(u.proto) + " cannot build this command"); return; }
  } else if (u.kind == 2) {
    int c = server.hasArg("cmd") ? server.arg("cmd").toInt() : -1;
    if (c < 0 || c >= u.nCmd) { sendErr("no such command"); return; }
    if (!splSendCmd(i, c, "Web")) { sendErr("recorded command cannot be read"); return; }
  } else { sendErr("IR not set up"); return; }
  sendOk();
}

bool copyFile(const char *from, const char *to) {
  File a = LittleFS.open(from, "r");
  if (!a) return false;
  File b = LittleFS.open(to, "w");
  if (!b) { a.close(); return false; }
  uint8_t buf[256]; size_t n; bool ok = true;
  while ((n = a.read(buf, sizeof buf)) > 0) if (b.write(buf, n) != n) { ok = false; break; }
  a.close(); b.close();
  return ok;
}

void handleSplitCopy() {
  int i = splArg(), f = server.arg("from").toInt();
  if (i < 0 || f < 0 || f >= SPL_MAX || f == i || !splUsed(f) || !spl[f].kind) { sendErr("nothing to copy"); return; }
  SplitUnit &u = spl[i], &s = spl[f];
  if (s.kind == 2) {
    if (!fsOk) { sendErr("file system not available"); return; }
    splDelFiles(i);
    char a[24], b[24];
    for (int c = 0; c < s.nCmd; c++) {
      cmdPath(a, f, c); cmdPath(b, i, c);
      if (!copyFile(a, b)) { splDelFiles(i); u.kind = 0; u.nCmd = 0; u.offCmd = -1; splSave(i); sendErr("copying the recorded commands failed"); return; }
    }
  } else splDelFiles(i);
  u.kind = s.kind; u.proto = s.proto; u.model = s.model;
  u.nCmd = s.kind == 2 ? s.nCmd : 0; u.offCmd = s.kind == 2 ? s.offCmd : -1;
  memcpy(u.cmd, s.cmd, sizeof u.cmd);
  splRun[i].last = -1; splRun[i].offSet = false;
  splSave(i);
  addLog("Split AC %s: IR copied from %s", u.name, s.name);
  sendOk();
}

void handleSplitCmdDel() {
  int i = splArg(), c = server.arg("cmd").toInt();
  if (i < 0 || spl[i].kind != 2 || c < 0 || c >= spl[i].nCmd) { sendErr("no such command"); return; }
  SplitUnit &u = spl[i];
  char a[24], b[24];
  cmdPath(a, i, c);
  if (fsOk) LittleFS.remove(a);
  for (int k = c + 1; k < u.nCmd; k++) {   // keep the files numbered 0..n-1
    cmdPath(a, i, k); cmdPath(b, i, k - 1);
    if (fsOk) LittleFS.rename(a, b);
    memcpy(u.cmd[k - 1], u.cmd[k], SPL_STR);
  }
  u.nCmd--;
  memset(u.cmd[u.nCmd], 0, SPL_STR);
  if (u.offCmd == c) { u.offCmd = -1; splRun[i].offSet = false; }
  else if (u.offCmd > c) u.offCmd--;
  if (splRun[i].last == c) splRun[i].last = -1;
  else if (splRun[i].last > c) splRun[i].last--;
  if (!u.nCmd) u.kind = 0;
  splSave(i);
  sendOk();
}

// min = minutes from now (0 cancels), or at = minutes since midnight (the next time it comes)
void handleSplitOffTimer() {
  int i = splArg();
  if (i < 0) { sendErr("no such AC"); return; }
  String e = splOffCheck(i);
  if (e.length()) { sendErr(e); return; }
  uint32_t sec;
  if (server.hasArg("at")) {
    int a = server.arg("at").toInt();
    if (a < 0 || a >= 1440) { sendErr("bad time"); return; }
    if (!timeValid()) { sendErr("controller time not synced"); return; }
    uint32_t now = nowT();
    struct tm tm; localTm(now, tm);
    tm.tm_hour = a / 60; tm.tm_min = a % 60; tm.tm_sec = 0;
    uint32_t t = mkLocal(tm);
    if (t <= now) { localTm(now, tm); tm.tm_mday++; tm.tm_hour = a / 60; tm.tm_min = a % 60; tm.tm_sec = 0; t = mkLocal(tm); }
    sec = t - now;
  } else {
    int m = server.arg("min").toInt();
    if (m < 0 || m > 1440) { sendErr("bad time"); return; }
    sec = m * 60UL;
  }
  splOffTimer(i, sec, "Web");
  sendOk();
}

void handleScanGet() {
  if (scanSt == 1 && millis() - scanMs >= SCAN_MS) scanTick();
  String j; j.reserve(600);
  j += "{\"st\":"; j += scanSt;
  j += ",\"left\":"; j += scanSt == 1 ? (long)((SCAN_MS - (millis() - scanMs) + 999) / 1000) : 0L;
  j += ",\"res\":";
  if (scanSt == 2) {
    j += "{\"known\":"; j += scanRes.known ? 1 : 0;
    j += ",\"proto\":\""; j += jsonEsc(protoName(scanRes.proto));
    j += "\",\"model\":\""; j += jsonEsc(modelName(scanRes.proto, scanRes.model));
    j += "\",\"bits\":"; j += scanRes.bits;
    j += ",\"len\":"; j += (unsigned)scanRes.raw.size();
    j += ",\"desc\":\""; j += jsonEsc(scanRes.desc); j += "\"}";
  } else j += "null";
  j += '}';
  sendJson(j);
}

// use the decoded protocol for an AC
void handleIrUse() {
  int i = splArg();
  if (i < 0) { sendErr("no such AC"); return; }
  if (scanSt != 2 || !scanRes.known) { sendErr("no decoded signal"); return; }
  SplitUnit &u = spl[i];
  splDelFiles(i);
  u.kind = 1; u.proto = scanRes.proto; u.model = scanRes.model;
  u.nCmd = 0; u.offCmd = -1; memset(u.cmd, 0, sizeof u.cmd);
  splRun[i].last = -1; splRun[i].offSet = false;
  splSave(i);
  scanSt = 0;
  addLog("Split AC %s: IR protocol %s %s", u.name, protoName(u.proto).c_str(), modelName(u.proto, u.model).c_str());
  sendOk();
}

// save the scanned signal as a recorded command (an existing command with the same name is replaced)
void handleIrLearn() {
  int i = splArg();
  if (i < 0) { sendErr("no such AC"); return; }
  if (scanSt != 2 || scanRes.raw.empty()) { sendErr("no signal"); return; }
  if (!fsOk) { sendErr("file system not available"); return; }
  String err, name = nameArg("name", err);
  if (!name.length()) { sendErr("command " + err); return; }
  SplitUnit &u = spl[i];
  int c = -1;
  if (u.kind == 2) for (int k = 0; k < u.nCmd; k++) if (name == u.cmd[k]) c = k;
  if (c < 0 && u.kind == 2 && u.nCmd >= SPL_MAX_CMD) { sendErr("up to " + String(SPL_MAX_CMD) + " commands"); return; }
  if (u.kind != 2) {   // switch to recorded commands
    splDelFiles(i);
    u.kind = 2; u.proto = -1; u.model = -1; u.nCmd = 0; u.offCmd = -1; memset(u.cmd, 0, sizeof u.cmd);
    splRun[i].last = -1; splRun[i].offSet = false;
  }
  bool isNew = c < 0;
  if (isNew) c = u.nCmd;
  char p[24]; cmdPath(p, i, c);
  File f = LittleFS.open(p, "w");
  size_t bytes = scanRes.raw.size() * 2;
  bool ok = f && f.write((const uint8_t *)scanRes.raw.data(), bytes) == bytes;
  if (f) f.close();
  if (!ok) { LittleFS.remove(p); splSave(i); sendErr("writing the command failed"); return; }
  if (isNew) {
    strlcpy(u.cmd[c], name.c_str(), SPL_STR);
    u.nCmd++;
    if (u.offCmd < 0 && name.equalsIgnoreCase("off")) u.offCmd = c;   // a command named "Off" becomes the off command
  }
  splSave(i);
  scanSt = 0;
  addLog("Split AC %s: command \"%s\" recorded (%u pulses)", u.name, name.c_str(), (unsigned)scanRes.raw.size());
  sendOk();
}

// ============================================================ web: history
int slotIndex(const std::vector<uint32_t> &st, uint32_t t) {
  auto it = std::upper_bound(st.begin(), st.end(), t);
  return it == st.begin() ? -1 : int(it - st.begin()) - 1;
}

std::vector<uint32_t> lastDays(int n) {
  std::vector<uint32_t> v;
  uint32_t d = dayStartOf(nowT());
  for (int i = 0; i < n; i++) { v.push_back(d); d = prevDay(d); }
  std::reverse(v.begin(), v.end());
  return v;
}

void fillSlots(const std::vector<uint32_t> &st, std::vector<Agg> &ag, int src) {
  uint32_t t0 = st.front(), t1 = nowT() + 1;
  SampleCb put = [&](const Sample &s) { int i = slotIndex(st, s.t); if (i >= 0) ag[i].add(s); };
  if (src == 0) eachMin(t0, t1, put);
  else if (src == 1) eachHour(t0, t1, put);
  else eachDay(t0, t1, put);
}

void handleHistory() {
  if (!timeValid()) { sendErr("time not synced yet"); return; }
  if (!fsOk) { sendErr("file system not available"); return; }
  String r = server.arg("range");
  uint32_t now = nowT(), curH = now - now % 3600;
  std::vector<uint32_t> ts, bs;
  int tSrc, bSrc;
  if (r == "7d") {
    for (int i = 167; i >= 0; i--) ts.push_back(curH - i * 3600);
    tSrc = 1; bs = lastDays(7); bSrc = 2;
  } else if (r == "30d") {
    ts = lastDays(30); tSrc = 2; bs = ts; bSrc = 2;
  } else if (r == "12m") {
    ts = lastDays(365); tSrc = 2;
    uint32_t m = monthStartOf(now);
    for (int i = 0; i < 12; i++) { bs.push_back(m); m = prevMonth(m); }
    std::reverse(bs.begin(), bs.end());
    bSrc = 2;
  } else {
    r = "24h";
    uint32_t m10 = now - now % 600;
    for (int i = 143; i >= 0; i--) ts.push_back(m10 - i * 600);
    tSrc = 0;
    for (int i = 23; i >= 0; i--) bs.push_back(curH - i * 3600);
    bSrc = 1;
  }
  std::vector<Agg> ta(ts.size()), ba(bs.size());
  fillSlots(ts, ta, tSrc);
  if (r == "30d") ba = ta; else fillSlots(bs, ba, bSrc);

  String j; j.reserve(ts.size() * 32 + bs.size() * 40 + 100);
  j += "{\"range\":\""; j += r; j += "\",\"now\":"; j += now; j += ",\"temp\":[";
  for (size_t i = 0; i < ts.size(); i++) {
    if (i) j += ',';
    Sample s = ta[i].get(ts[i]);
    j += '['; j += ts[i];
    float v[4] = {s.room, s.out, s.exh, s.sup};
    for (float x : v) { j += ','; if (s.w > 0 && !isnan(x)) j += lroundf(x * 10); else j += "null"; }
    j += ']';
  }
  j += "],\"bars\":[";
  for (size_t i = 0; i < bs.size(); i++) {
    if (i) j += ',';
    Sample s = ba[i].get(bs[i]);
    j += '['; j += bs[i];
    if (s.w > 0) {
      j += ','; j += lroundf(s.kept); j += ','; j += lroundf(s.lost); j += ','; jNum(j, s.fan, 1);
      j += ','; if (isnan(s.out)) j += "null"; else j += lroundf(s.out * 10);
    } else j += ",null,null,null,null";
    j += ']';
  }
  j += "]}";
  sendJson(j);
}

void handleCsv() {
  if (!timeValid() || !fsOk) { server.send(503, "text/plain", "History not available (time not synced or no file system)"); return; }
  String r = server.arg("range");
  uint32_t now = nowT(), curH = now - now % 3600, t0;
  int src;
  if (r == "7d") { t0 = curH - 167 * 3600; src = 1; }
  else if (r == "30d") { t0 = lastDays(30).front(); src = 2; }
  else if (r == "12m") { t0 = lastDays(365).front(); src = 2; }
  else { r = "24h"; t0 = now - 86400; src = 0; }
  server.sendHeader("Content-Disposition", "attachment; filename=hrv_" + r + ".csv");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  String chunk; chunk.reserve(2600);
  chunk = "time,RA_C,FR_C,OA_C,SA_C,minutes,heat_kept_Wh,heat_lost_Wh,fan_Wh\r\n";
  SampleCb row = [&](const Sample &s) {
    struct tm tm; localTm(s.t, tm);
    char b[160];
    snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d,", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
    chunk += b;
    float v[4] = {s.room, s.out, s.exh, s.sup};
    for (float x : v) { if (!isnan(x)) chunk += String(x, 1); chunk += ','; }
    snprintf(b, sizeof b, "%.0f,%.1f,%.1f,%.2f\r\n", s.w, s.kept, s.lost, s.fan);
    chunk += b;
    if (chunk.length() > 2000) { server.sendContent(chunk); chunk = ""; }
  };
  if (src == 0) eachMin(t0, now + 1, row);
  else if (src == 1) eachHour(t0, now + 1, row);
  else eachDay(t0, now + 1, row);
  if (chunk.length()) server.sendContent(chunk);
  server.sendContent("");
}

void dirInfo(HistFs &h, const char *dir, size_t &bytes, int &files, String &oldest) {
  bytes = 0; files = 0; oldest = "";
  File root = h.fs->open(dir);
  if (!root || !root.isDirectory()) return;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    bytes += f.size(); files++;
    String nm = f.name();
    if (!oldest.length() || nm < oldest) oldest = nm;
  }
  int dot = oldest.indexOf('.');
  if (dot > 0) oldest = oldest.substring(0, dot);
}

// Per file system (main, then wpm if mounted): total, used, low (guard limit, bytes free), stop (nothing written below),
// dirs = [path, what, bytes, files, days kept (0 = no limit)], guard = [s ago, text] of the last deletion or null.
void handleStorage() {
  if (!FM.ok && !FW.ok) { sendErr("file system not available"); return; }
  String j = "{\"ok\":true,\"fs\":[";
  bool firstFs = true;
  for (HistFs *h : {&FM, &FW}) {
    if (!h->ok) continue;
    if (!firstFs) j += ',';
    firstFs = false;
    j += "{\"name\":\""; j += h->name; j += "\",\"total\":"; j += h->fs->totalBytes(); j += ",\"used\":"; j += h->fs->usedBytes();
    j += ",\"low\":"; j += STO_LOW; j += ",\"stop\":"; j += STO_STOP; j += ",\"dirs\":[";
    for (int k = 0; k < h->nDirs; k++) {
      const HistDir &d = h->dirs[k];
      size_t b; int n; String o;
      dirInfo(*h, d.dir, b, n, o);
      if (k) j += ',';
      j += "[\""; j += d.dir; j += "\",\""; j += d.what; j += "\","; j += b; j += ','; j += n; j += ','; j += d.keep; j += ']';
    }
    j += "],\"guard\":";
    if (h->guardMs) { j += '['; j += (millis() - h->guardMs) / 1000; j += ",\""; j += jsonEsc(h->guardTxt); j += "\"]"; }
    else j += "null";
    j += '}';
  }
  j += "]}";
  sendJson(j);
}

void handleClear() {
  if (!fsOk) { sendErr("file system not available"); return; }
  clearHistory();
  sendOk();
}

// ============================================================ web: debug inputs
// Channels (config) with live values. Digital: on (null = unknown), since (s in this state).
// NTC: t °C, v volts, ohm (null when not known), err ("" or what is wrong).
void handleDbg() {
  uint32_t ms = millis();
  String j; j.reserve(1200);
  j = "{\"hw\":{\"in\":"; j += dbgInOk || dbgInFails < 5 ? 1 : 0; j += ",\"adc\":"; j += dbgAdcOk ? 1 : 0; j += "},\"ch\":[";
  bool first = true;
  for (int s = 0; s < DBG_NSRC; s++) {
    const DbgCh &c = dbg.ch[s];
    if (!c.used) continue;
    if (!first) j += ',';
    first = false;
    j += "{\"src\":"; j += s; j += ",\"name\":\""; j += jsonEsc(c.name); j += '"';
    if (s < 8) {
      j += ",\"inv\":"; j += c.inv; j += ",\"on\":";
      if (dbgInOk) j += dbgX[s]; else j += "null";
      j += ",\"since\":"; j += (ms - dbgChgMs[s]) / 1000;
    } else {
      const DbgAn &n = dbgAn[s - 8];
      j += ",\"vs\":"; jNum(j, c.vs, 2); j += ",\"rl\":"; jNum(j, c.rl, 0); j += ",\"r25\":"; jNum(j, c.r25, 0);
      j += ",\"beta\":"; jNum(j, c.beta, 0); j += ",\"ofs\":"; jNum(j, c.ofs, 1);
      j += ",\"t\":"; jNum(j, n.t, 1); j += ",\"v\":"; jNum(j, n.v, 4); j += ",\"ohm\":"; jNum(j, n.ohm, 0);
      j += ",\"err\":\""; j += n.err; j += '"';
    }
    j += '}';
  }
  j += "]}";
  sendJson(j);
}

// range today | yday (1-minute slots), week (10 min), month (1 h). cols = sources of the channels (ascending).
// A point is null (nothing recorded) or [minutes recorded, then per col: digital % ON, starts; NTC avg x10, max x10].
// ev = changes of the channels' inputs in the range, newest first, up to DBG_EV_MAX: [t, src, state].
// The points are streamed while the records are read (records come sorted by time), so no slot table is needed.
void handleDbgHist() {
  if (!timeValid()) { sendErr("time not synced yet"); return; }
  if (!fsOk) { sendErr("file system not available"); return; }
  String r = server.arg("range");
  uint32_t now = nowT(), t0, t1, step;
  if (r == "yday") { t1 = dayStartOf(now); t0 = prevDay(t1); step = 60; }
  else if (r == "week") { step = 600; t1 = now - now % 600 + 600; t0 = t1 - 1008 * 600; }
  else if (r == "month") { step = 3600; t1 = now - now % 3600 + 3600; t0 = t1 - 720 * 3600; }
  else { r = "today"; t0 = dayStartOf(now); t1 = nextDay(t0); step = 60; }
  size_t n = (t1 - t0) / step;
  int cols[DBG_NSRC], nc = 0;
  for (int s = 0; s < DBG_NSRC; s++) if (dbg.ch[s].used) cols[nc++] = s;

  static DbgEv ring[DBG_EV_MAX];     // newest DBG_EV_MAX changes in the range
  int rn = 0, rh = 0;
  char p[24];
  for (uint32_t m = monthStartOf(t0); m < t1; m = nextMonth(m)) {
    pathDbgEv(p, m);
    readRecs(FM, p, sizeof(DbgEv), t0, t1, [&](const uint8_t *b) {
      DbgEv e; memcpy(&e, b, sizeof e);
      if (e.in < 1 || e.in > 8 || !dbg.ch[e.in - 1].used) return;
      ring[rh] = e; rh = (rh + 1) % DBG_EV_MAX; if (rn < DBG_EV_MAX) rn++;
    });
  }

  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", "");
  String c; c.reserve(2200);
  c = "{\"range\":\""; c += r; c += "\",\"t0\":"; c += t0; c += ",\"step\":"; c += step; c += ",\"now\":"; c += now; c += ",\"cols\":[";
  for (int k = 0; k < nc; k++) { if (k) c += ','; c += cols[k]; }
  c += "],\"pts\":[";
  DbgSlot cur;
  size_t done = 0;                   // slots written; cur is slot `done`
  auto reset = [&]() { memset(&cur, 0, sizeof cur); cur.tmax[0] = cur.tmax[1] = NOVAL; };
  auto emit = [&]() {
    if (done) c += ',';
    if (!cur.m) c += "null";
    else {
      c += '['; c += cur.m;
      for (int k = 0; k < nc; k++) {
        int s = cols[k];
        c += ',';
        if (s < 8) { c += (int)min(100L, lround(100.0 * cur.xs[s] / (cur.m * 60.0))); c += ','; c += cur.xn[s]; }
        else {
          int a = s - 8;
          if (cur.tn[a]) c += (int)lround((double)cur.ts[a] / cur.tn[a]); else c += "null";
          c += ','; if (cur.tmax[a] != NOVAL) c += cur.tmax[a]; else c += "null";
        }
      }
      c += ']';
    }
    done++; reset();
    if (c.length() > 2000) { server.sendContent(c); c = ""; }
  };
  auto at = [&](uint32_t t) -> bool {   // move to the slot of t; false if it is outside or already written
    if (t < t0 || t >= t1) return false;
    size_t i = (t - t0) / step;
    if (i < done) return false;
    while (done < i) emit();
    return true;
  };
  reset();
  if (step < 3600)
    eachDbgMin(t0, t1, [&](const DbgMin &x) {
      if (!at(x.t)) return;
      cur.m++;
      for (int i = 0; i < 8; i++) { cur.xs[i] += x.xs[i]; cur.xn[i] += x.xn[i]; }
      for (int a = 0; a < 2; a++) {
        if (x.tavg[a] != NOVAL) { cur.ts[a] += x.tavg[a]; cur.tn[a]++; }
        if (x.tmax[a] > cur.tmax[a]) cur.tmax[a] = x.tmax[a];
      }
    });
  else
    eachDbgHour(t0, t1, [&](const DbgHour &x) {
      if (!at(x.t)) return;
      cur.m += x.n;
      for (int i = 0; i < 8; i++) { cur.xs[i] += x.xs[i]; cur.xn[i] += x.xn[i]; }
      for (int a = 0; a < 2; a++) {
        if (x.tavg[a] != NOVAL) { cur.ts[a] += (int32_t)x.tavg[a] * x.n; cur.tn[a] += x.n; }
        if (x.tmax[a] > cur.tmax[a]) cur.tmax[a] = x.tmax[a];
      }
    });
  while (done < n) emit();
  c += "],\"ev\":[";
  for (int k = 0; k < rn; k++) {
    const DbgEv &e = ring[(rh - 1 - k + DBG_EV_MAX) % DBG_EV_MAX];
    if (k) c += ',';
    c += '['; c += e.t; c += ','; c += e.in - 1; c += ','; c += e.st; c += ']';
    if (c.length() > 2000) { server.sendContent(c); c = ""; }
  }
  c += "]}";
  server.sendContent(c);
  server.sendContent("");
}

// ============================================================ web: basement vent
void bsSenJson(String &j, const char *k, const BsSen &s, uint8_t addr) {
  j += ",\""; j += k; j += "\":{\"addr\":"; j += addr;
  j += ",\"t\":"; jNum(j, s.t, 1); j += ",\"rh\":"; jNum(j, s.rh, 1);
  bool ok = bsOk(s);
  j += ",\"ah\":"; jNum(j, ok ? absHum(s.t, s.rh) : NAN, 2); j += ",\"dp\":"; jNum(j, ok ? dewPt(s.t, s.rh) : NAN, 1);
  j += ",\"err\":\""; j += jsonEsc(s.err); j += "\",\"age\":"; j += s.okMs ? (long)((millis() - s.okMs) / 1000) : -1L;
  j += ",\"okc\":"; j += s.okCnt; j += ",\"errc\":"; j += s.errCnt; j += '}';
}

void handleBsGet() {
  String j; j.reserve(1200);
  j += "{\"on\":"; j += bs.on; j += ",\"st\":"; j += bsSt; j += ",\"stn\":\""; j += BS_ST[bsSt];
  j += "\",\"why\":\""; j += jsonEsc(bsWhy); j += "\",\"relay\":"; j += relayState[BS_RELAY] ? 1 : 0;
  j += ",\"ago\":"; j += bsSinceMs ? (long)((millis() - bsSinceMs) / 1000) : -1L;
  j += ",\"run\":"; j += bsRun ? max(0L, (long)(int32_t)(bsRunEndMs - millis()) / 1000) : 0L;
  j += ",\"mode\":"; j += bs.mode; j += ",\"day\":"; j += bsDay.sec / 60;
  j += ",\"splRelay\":"; j += splOfRelay(BS_RELAY) >= 0 ? 1 : 0;
  bsSenJson(j, "in", bsIn, bs.aIn);
  bsSenJson(j, "out", bsOut, bs.aOut);
  j += ",\"cfg\":{\"on\":"; j += bs.on; j += ",\"aIn\":"; j += bs.aIn; j += ",\"aOut\":"; j += bs.aOut;
  j += ",\"fc\":"; j += bs.fc; j += ",\"reg\":"; j += bs.reg; j += ",\"dry\":"; j += bs.dry; j += ",\"temp\":"; j += bs.temp;
  j += ",\"rhTgt\":"; j += bs.rhTgt; j += ",\"rhHyst\":"; j += bs.rhHyst;
  j += ",\"dAH\":"; jNum(j, bs.dAH, 1); j += ",\"dHyst\":"; jNum(j, bs.dHyst, 1);
  j += ",\"tLo\":"; j += bs.tLo; j += ",\"tHi\":"; j += bs.tHi; j += ",\"dT\":"; j += bs.dT;
  j += ",\"tHyst\":"; j += bs.tHyst; j += ",\"toMin\":"; j += bs.toMin;
  j += ",\"hold\":"; j += bs.hold; j += ",\"maxDay\":"; j += bs.maxDay; j += ",\"runMin\":"; j += bs.runMin;
  j += ",\"hrs\":"; j += bs.hrs; j += ",\"from\":"; j += bs.from; j += ",\"to\":"; j += bs.to;
  j += "}}";
  sendJson(j);
}

// POST /api/bs/mode m=auto|off|run [min]
void handleBsMode() {
  String m = server.arg("m");
  int k = m == "auto" ? 0 : m == "off" ? 1 : m == "run" ? 2 : -1;
  if (k < 0) { sendErr("unknown mode"); return; }
  String e = bsSetMode(k, server.arg("min").toInt(), "Web");
  if (e.length()) sendErr(e); else sendOk();
}

// GET /api/bs/hist?range=today|yday|week|month|year: points [t, T in, RH in, T out, RH out (x10), fan s, recorded s, state,
// RH in min, max (x10)], only slots with data. year: one point per day.
void handleBsHist() {
  if (!timeValid()) { sendErr("time not synced yet"); return; }
  if (!fsOk) { sendErr("file system not available"); return; }
  String r = server.arg("range");
  uint32_t now = nowT(), t0, t1, step;
  if (r == "yday") { t1 = dayStartOf(now); t0 = prevDay(t1); step = 300; }
  else if (r == "week") { step = 1800; t1 = now - now % step + step; t0 = t1 - 336 * step; }
  else if (r == "month") { step = 10800; t1 = now - now % step + step; t0 = t1 - 248 * step; }
  else if (r == "year") { step = 86400; t1 = nextDay(dayStartOf(now)); t0 = dayStartOf(now - 365 * 86400UL); }
  else { r = "today"; t0 = dayStartOf(now); t1 = nextDay(t0); step = 300; }
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", "");
  String c; c.reserve(2200);
  c = "{\"range\":\""; c += r; c += "\",\"t0\":"; c += t0; c += ",\"t1\":"; c += t1; c += ",\"step\":"; c += step;
  c += ",\"now\":"; c += now; c += ",\"pts\":[";
  struct Slot { uint32_t t, runS, slotS; double s[4]; uint16_t n[4]; int16_t mn, mx; uint8_t st; } cur;
  bool any = false, first = true;
  auto reset = [&](uint32_t t) { memset(&cur, 0, sizeof cur); cur.t = t; cur.mn = cur.mx = NOVAL; any = false; };
  auto emit = [&]() {
    if (!any) return;
    if (!first) c += ',';
    first = false;
    c += '['; c += cur.t;
    for (int k = 0; k < 4; k++) { c += ','; if (cur.n[k]) c += (int)lround(cur.s[k] / cur.n[k]); else c += "null"; }
    c += ','; c += cur.runS; c += ','; c += cur.slotS; c += ','; c += cur.st;
    c += ','; if (cur.mn != NOVAL) c += cur.mn; else c += "null";
    c += ','; if (cur.mx != NOVAL) c += cur.mx; else c += "null";
    c += ']';
    if (c.length() > 2000) { server.sendContent(c); c = ""; }
  };
  auto addV = [&](const int16_t *v, int16_t mn, int16_t mx) {
    for (int k = 0; k < 4; k++) if (v[k] != NOVAL) { cur.s[k] += v[k]; cur.n[k]++; }
    if (mn != NOVAL && (cur.mn == NOVAL || mn < cur.mn)) cur.mn = mn;
    if (mx > cur.mx) cur.mx = mx;   // NOVAL is the smallest int16
    any = true;
  };
  if (step < 86400) {
    reset(t0);
    eachBsRec(t0, t1, [&](const BsRec &x) {
      uint32_t st = t0 + (x.t - t0) / step * step;
      if (st != cur.t) { emit(); reset(st); }
      const int16_t v[4] = {x.ti, x.hi, x.to, x.ho};
      addV(v, x.hi, x.hi);
      cur.runS += x.run; cur.slotS += 300; cur.st = x.st;
    });
    emit();
  } else {
    eachBsDay(t0, t1, [&](const BsDay &x) {
      reset(x.t);
      const int16_t v[4] = {x.ti, x.hi, x.to, x.ho};
      addV(v, x.hMin, x.hMax);
      cur.runS = x.run * 60UL; cur.slotS = x.n * 300UL;
      emit();
    });
  }
  c += "]}";
  server.sendContent(c);
  server.sendContent("");
}

// ============================================================ web: heat pump manager
// GET /api/wpm: link, decoded live values (null = not read), settings, and the raw registers / coils read
// ("r" / "c": [number, value] pairs) for commissioning.
int wpmArg() { return server.arg("hp").toInt() == 1 ? 1 : 0; }   // hp=0 House HP (default), 1 Garage HP

void handleWpmGet() {
  WpmUse u(wpmArg());
  String j; j.reserve(4500);
  auto ago = [](uint32_t t) { return t ? (long)((millis() - t) / 1000) : -1L; };
  auto key = [&](const char *k) { if (j[j.length() - 1] != '{') j += ','; j += '"'; j += k; j += "\":"; };
  auto iv = [&](const char *k, int v) { key(k); if (v < 0) j += "null"; else j += v; };
  auto tv = [&](const char *k, int r) { key(k); jNum(j, wpmTemp(r), 1); };
  j += "{\"hp\":"; j += wpmI; j += ",\"name\":\""; j += jsonEsc(wpm.name); j += "\",\"on\":"; j += wpm.on;
  j += ",\"link\":{\"ok\":"; j += wpmLink ? "true" : "false";
  j += ",\"ago\":"; j += ago(wpmOkMs); j += ",\"okc\":"; j += wpmOkCnt; j += ",\"errc\":"; j += wpmErrCnt;
  j += ",\"err\":\""; j += jsonEsc(wpmErr); j += "\",\"errAgo\":"; j += ago(wpmErrMs);
  j += ",\"slowAgo\":"; j += ago(wpmSlowMs); j += '}';
  j += ",\"cfg\":{\"on\":"; j += wpm.on; j += ",\"name\":\""; j += jsonEsc(wpm.name); j += "\",\"addr\":"; j += wpm.addr; j += ",\"fc\":"; j += wpm.fc;
  j += ",\"ofs\":"; j += wpm.ofs; j += ",\"ts\":"; j += wpm.ts; j += ",\"blk\":"; j += wpm.blk; j += ",\"poll\":"; j += wpm.poll;
  j += ",\"flow\":"; jNum(j, wpm.flow, 1); j += ",\"kw\":"; jNum(j, wpm.kw, 1); j += ",\"ds\":"; j += wpm.ds; j += '}';
  iv("st", wpmReg(14)); j += ",\"stn\":\""; j += jsonEsc(wpmStTxt()); j += '"';
  iv("lock", wpmReg(94)); iv("flt", wpmReg(13)); j += ",\"fltn\":\""; j += jsonEsc(wpmFltTxt()); j += '"';
  j += ",\"t\":{"; tv("out", 27); tv("ret", 29); tv("retSet", 28); tv("flow", 31); tv("dhw", 30); tv("dhwSet", 40); tv("src", 41);
  tv("hc2Set", 32); tv("hc2", 33); tv("hc3Set", 34); tv("hc3", 35); tv("room1", 36); tv("room2", 38);
  tv("pcFlow", 42); tv("pcRet", 43);
  j += '}';
  static const struct { const char *k; uint8_t c; } OUTS[] = {
    {"comp1", 80}, {"comp2", 81}, {"prim", 82}, {"hg2", 83}, {"heat", 84}, {"dhw", 85}, {"m21o", 86}, {"m21c", 87},
    {"circ", 88}, {"flange", 89}, {"heat2", 90}, {"m22o", 91}, {"m22c", 92}, {"heat3", 94}, {"pool", 95},
    {"n9", 96}, {"coolPrim", 98}, {"cool", 99}};
  j += ",\"o\":{";
  for (auto &o : OUTS) iv(o.k, wpmCoil(o.c));
  j += "},\"i\":{"; iv("evu", wpmCoil(56)); iv("dhwTh", wpmCoil(57)); iv("poolTh", wpmCoil(58)); iv("ext", wpmCoil(63)); iv("time1", wpmCoil(125)); iv("time2", wpmCoil(126));
  j += "},\"hours\":{"; iv("comp1", wpmReg(64)); iv("comp2", wpmReg(65)); iv("prim", wpmReg(66)); iv("hg2", wpmReg(67)); iv("heat", wpmReg(68));
  iv("dhw", wpmReg(69)); iv("flange", wpmReg(70)); iv("pool", wpmReg(71));
  j += "},\"kwh\":{";
  const char *KW[] = {"heat", "dhw", "pool"};
  for (int k = 0; k < 3; k++) {
    int r = 228 + 3 * k;
    if (k) j += ',';
    j += '"'; j += KW[k]; j += "\":";
    if (wpmROk[r] && wpmROk[r + 1] && wpmROk[r + 2]) j += String((double)wpmR[r + 2] * 1e8 + (double)wpmR[r + 1] * 1e4 + wpmR[r], 0);
    else j += "null";
  }
  // Settings as raw register values: their scales are settled at commissioning (docs/WPM_modbus.md, unknown 5)
  j += "},\"set\":{"; iv("mode", wpmReg(134)); iv("party", wpmReg(135)); iv("vac", wpmReg(136)); iv("shift", wpmReg(129)); iv("fix", wpmReg(130));
  iv("end", wpmReg(142)); iv("room", wpmReg(21)); iv("hyst", wpmReg(22)); iv("dhwT", wpmReg(149));
  iv("dhwH", wpmReg(131)); iv("biv", wpmReg(19)); iv("cool", wpmReg(151));
  // Control values as shown in the UI (null = not read); wr = writes possible now
  j += "},\"ctl\":{\"wr\":"; j += wpm.on && wpmLink ? "true" : "false";
  for (const WpmSet &st : WPM_SETS) { key(st.k); if (wpmROk[st.reg]) jNum(j, wpmSetDec(st, wpmR[st.reg]), st.kind == 2 ? 1 : 0); else j += "null"; }
  iv("dhwStop", wpmCoil(125)); j += ",\"saved\":"; j += wpmDhw.valid ? "true" : "false";
  wpmTodayCalc();
  const char *HK[4] = {"comp1", "prim", "heat", "dhw"};
  j += "},\"hoursD\":{"; for (int k = 0; k < 4; k++) iv(HK[k], wpmHrsD[k]);
  j += "},\"hoursM\":{"; for (int k = 0; k < 4; k++) iv(HK[k], wpmHrsM[k]);
  j += "},\"today\":";
  if (!wpmTdOk) j += "null";
  else {
    const WpmDay &d = wpmTd;
    j += "{\"comp\":"; j += d.comp; j += ",\"starts\":"; j += d.starts; j += ",\"maxH\":"; j += d.maxH;
    j += ",\"heat\":"; j += d.heat; j += ",\"dhw\":"; j += d.dhw;
    j += ",\"kwh\":"; if (wpm.flow > 0) jNum(j, d.wh / 1000.0f, 2); else j += "null";
    j += ",\"el\":"; jNum(j, d.el / 1000.0f, 2); j += '}';
  }
  j += ",\"r\":[";
  bool f = true;
  for (int r = 0; r < WPM_NR; r++) if (wpmROk[r]) { if (!f) j += ','; f = false; j += '['; j += r; j += ','; j += wpmR[r]; j += ']'; }
  j += "],\"c\":[";
  f = true;
  for (int c = 0; c < WPM_NC; c++) if (wpmCOk[c]) { if (!f) j += ','; f = false; j += '['; j += c; j += ','; j += wpmC[c]; j += ']'; }
  j += "],\"abs\":[";
  f = true;
  for (int r = 0; r < WPM_NR; r++) if (wpmRAbs[r]) { if (!f) j += ','; f = false; j += r; }
  j += "],\"absC\":[";
  f = true;
  for (int c = 0; c < WPM_NC; c++) if (wpmCAbs[c]) { if (!f) j += ','; f = false; j += c; }
  j += "]}";
  sendJson(j);
}

// POST /api/wpm/set with any of the WPM_SETS keys (party, vac, mode, shift, fix, end, hyst, dhwT, dhwH), written in
// table order. Returns ok (all written), res [{k, ok, err}] and err (the failed ones joined).
void handleWpmSet() {
  WpmUse u(wpmArg());
  String j = "{\"res\":[", errs;
  bool all = true, first = true;
  for (const WpmSet &st : WPM_SETS) {
    if (!server.hasArg(st.k) || !server.arg(st.k).length()) continue;
    String e = wpmSetOne(st, parseF(server.arg(st.k)), "Web");
    if (!first) j += ',';
    first = false;
    j += "{\"k\":\""; j += st.k; j += "\",\"ok\":"; j += e.length() ? "false" : "true"; j += ",\"err\":\""; j += jsonEsc(e); j += "\"}";
    if (e.length()) { all = false; errs += String(errs.length() ? "; " : "") + e; }
  }
  if (first) { sendErr("nothing to set"); return; }
  j += "],\"ok\":"; j += all ? "true" : "false"; j += ",\"err\":\""; j += jsonEsc(errs); j += "\"}";
  sendJson(j);
}

// GET /api/wpm/hist?range=today|yday|week|month (sent chunked):
//   pts [t, outdoor, flow, return, return setpoint, hot water, brine out (x10 averages), compressor s, starts, heating s,
//        hot water s, lock / fault s, recorded s, ≈ heat Wh (null without a water flow)], only slots with data;
//   days [t, compressor s, starts, max starts / h, outdoor avg, min, max (x10), heating s, hot water s, ≈ heat Wh, ≈ el Wh, recorded s];
//   ev [start, end (null = still on), 0 lock / 1 fault, code, text], newest first, at most 50
void handleWpmHist() {
  WpmUse u(wpmArg());
  if (!timeValid()) { sendErr("time not synced yet"); return; }
  if (!FW.ok) { sendErr("heat pump flash partition not available"); return; }
  String r = server.arg("range");
  uint32_t now = nowT(), t0, t1, step;
  if (r == "yday") { t1 = dayStartOf(now); t0 = prevDay(t1); step = 300; }
  else if (r == "week") { step = 1800; t1 = now - now % step + step; t0 = t1 - 336 * step; }
  else if (r == "month") { step = 10800; t1 = now - now % step + step; t0 = t1 - 248 * step; }
  else { r = "today"; t0 = dayStartOf(now); t1 = nextDay(t0); step = 300; }
  const bool est = wpm.flow > 0;
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", "");
  String c; c.reserve(2200);
  c = "{\"hp\":"; c += wpmI; c += ",\"range\":\""; c += r; c += "\",\"t0\":"; c += t0; c += ",\"t1\":"; c += t1; c += ",\"step\":"; c += step;
  c += ",\"now\":"; c += now; c += ",\"pts\":[";
  auto chunk = [&]() { if (c.length() > 2000) { server.sendContent(c); c = ""; } };
  struct Slot { uint32_t t, comp, starts, heat, dhw, lock, rec, wh; double ts[WPM_NT]; uint32_t tn[WPM_NT]; bool any; } cur;
  bool first = true;
  auto reset = [&](uint32_t t) { memset(&cur, 0, sizeof cur); cur.t = t; };
  auto emit = [&]() {
    if (!cur.any) return;
    if (!first) c += ',';
    first = false;
    c += '['; c += cur.t;
    for (int k = 0; k < WPM_NT; k++) { c += ','; if (cur.tn[k]) c += (int)lround(cur.ts[k] / cur.tn[k]); else c += "null"; }
    c += ','; c += cur.comp; c += ','; c += cur.starts; c += ','; c += cur.heat; c += ','; c += cur.dhw; c += ','; c += cur.lock;
    c += ','; c += cur.rec; c += ',';
    if (est) c += cur.wh; else c += "null";
    c += ']';
    chunk();
  };
  auto addT = [&](const int16_t *tp, uint32_t w) { for (int k = 0; k < WPM_NT; k++) if (tp[k] != NOVAL) { cur.ts[k] += (double)tp[k] * w; cur.tn[k] += w; } };
  reset(t0);
  uint32_t whTenth = 0;   // minutes carry 0.1 Wh
  if (step < 10800) {
    eachWpmMin(t0, t1, [&](const WpmMin &m) {
      uint32_t st = t0 + (m.t - t0) / step * step;
      if (st != cur.t) { cur.wh = (whTenth + 5) / 10; emit(); reset(st); whTenth = 0; }
      addT(m.tp, 1);
      cur.comp += m.comp; cur.starts += m.starts; cur.heat += m.heat; cur.dhw += m.dhw; cur.lock += m.lock; cur.rec += 60;
      whTenth += m.wh; cur.any = true;
    });
    cur.wh = (whTenth + 5) / 10;
    emit();
  } else {
    eachWpmHour(t0, t1, [&](const WpmHour &h) {
      uint32_t st = t0 + (h.t - t0) / step * step;
      if (st != cur.t) { emit(); reset(st); }
      addT(h.tp, h.n);
      cur.comp += h.comp; cur.starts += h.starts; cur.heat += h.heat; cur.dhw += h.dhw; cur.lock += h.lock; cur.rec += h.n * 60UL;
      cur.wh += h.wh; cur.any = true;
    });
    emit();
  }
  c += "],\"days\":[";
  first = true;
  eachWpmDay(dayStartOf(t0), t1, [&](const WpmDay &d) {
    if (!first) c += ',';
    first = false;
    auto t10 = [&](int16_t v) { if (v == NOVAL) c += "null"; else c += v; };
    c += '['; c += d.t; c += ','; c += d.comp; c += ','; c += d.starts; c += ','; c += d.maxH;
    c += ','; t10(d.tp[0]); c += ','; t10(d.oMin); c += ','; t10(d.oMax);
    c += ','; c += d.heat; c += ','; c += d.dhw; c += ',';
    if (est) c += d.wh; else c += "null";
    c += ','; c += d.el; c += ','; c += d.n * 60UL; c += ']';
    chunk();
  });
  // Lock / fault intervals from the change log (2 days before t0, so one that started earlier is found)
  struct Iv { uint32_t a, b; uint8_t type, code; };
  std::vector<Iv> iv;
  int openF = -1, openL = -1;
  auto close = [&](int &o, uint32_t t) { if (o >= 0) { iv[o].b = t; o = -1; } };
  char p[24];
  uint32_t e0 = t0 > 2 * 86400UL ? t0 - 2 * 86400UL : 0;
  for (uint32_t m = monthStartOf(e0); m < t1; m = nextMonth(m)) {
    pathWpm(p, 'e', m);
    readRecs(FW, p, sizeof(WpmEv), e0, t1, [&](const uint8_t *b) {
      WpmEv e; memcpy(&e, b, sizeof e);
      uint8_t flt = e.st == 255 ? 0 : e.flt, lk = e.st == 255 ? 0 : e.lock;
      if (openF >= 0 && iv[openF].code != flt) close(openF, e.t);
      if (openL >= 0 && iv[openL].code != lk) close(openL, e.t);
      if (flt && openF < 0) { iv.push_back({e.t, 0, 1, flt}); openF = iv.size() - 1; }
      if (lk && openL < 0) { iv.push_back({e.t, 0, 0, lk}); openL = iv.size() - 1; }
      if (iv.size() > 300) { iv.erase(iv.begin(), iv.begin() + 100); openF = openF >= 100 ? openF - 100 : -1; openL = openL >= 100 ? openL - 100 : -1; }
    });
  }
  c += "],\"ev\":[";
  first = true;
  int shown = 0;
  for (int i = (int)iv.size() - 1; i >= 0 && shown < 50; i--) {
    const Iv &x = iv[i];
    if (x.b && x.b <= t0) continue;
    if (!first) c += ',';
    first = false; shown++;
    c += '['; c += x.a; c += ','; if (x.b) c += x.b; else c += "null";
    c += ','; c += x.type; c += ','; c += x.code; c += ",\"";
    const char *n = x.type ? wpmName(WPM_FLT, sizeof WPM_FLT / sizeof *WPM_FLT, x.code) : wpmName(WPM_LOCK, sizeof WPM_LOCK / sizeof *WPM_LOCK, x.code);
    c += jsonEsc(*n ? String(n) : String(x.type ? "fault " : "lock ") + x.code); c += "\"]";
    chunk();
  }
  c += "]}";
  server.sendContent(c);
  server.sendContent("");
}

// ============================================================ web: pages
void handleRoot() {
  server.sendHeader("Cache-Control", "no-cache");
  server.sendHeader("Content-Encoding", "gzip");   // every browser unpacks it
  server.send_P(200, "text/html", (PGM_P)PAGE_GZ, PAGE_GZ_LEN);
}

void handleRelays() {
  String page;
  page.reserve(3000);
  page += F("<!doctype html><html><head><meta charset='utf-8'>"
            "<meta name='viewport' content='width=device-width,initial-scale=1'>"
            "<title>HKL-EA8 relays</title>"
            "<link rel=\"icon\" type=\"image/svg+xml\" href=\"data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Crect width='32' height='32' rx='7' fill='%231f7a5c'/%3E%3Cg fill='%23fff'%3E%3Cpath id='b' d='M16 16C13 12 13 6 17.5 4.5C21.5 3.5 22.5 9 16 16Z'/%3E%3Cuse href='%23b' transform='rotate(90 16 16)'/%3E%3Cuse href='%23b' transform='rotate(180 16 16)'/%3E%3Cuse href='%23b' transform='rotate(270 16 16)'/%3E%3C/g%3E%3Ccircle cx='16' cy='16' r='2.6' fill='%231f7a5c' stroke='%23fff' stroke-width='1.4'/%3E%3C/svg%3E\"></head>"
            "<body style='font-family:Arial;max-width:700px;margin:25px auto;padding:10px'>"
            "<h2>HKL-EA8 Relay Control</h2>");
  for (int ch = 0; ch < 8; ch++) {
    page += "<p>Relay " + String(ch + 1) + " — <b>" + (relayState[ch] ? "ON" : "OFF") + "</b> &nbsp; ";
    int s = splOfRelay(ch);
    if (ch == AC_RELAY && ac.on) page += "<i>controlled by ByPass cond (HRV Automation tab)</i></p>";
    else if (ch == BS_RELAY && bs.on) page += "<i>controlled by Basement vent (Basement tab)</i></p>";
    else if (s >= 0) page += "<i>IR for split AC " + String(spl[s].name) + " (Split ACs tab)</i></p>";
    else page += "<a href='/relay?ch=" + String(ch) + "&state=1'>ON</a> &nbsp; "
                 "<a href='/relay?ch=" + String(ch) + "&state=0'>OFF</a></p>";
  }
  page += F("<hr><p><a href='/'>Back to HRV control</a></p></body></html>");
  server.send(200, "text/html", page);
}

void handleRelay() {
  int ch = server.arg("ch").toInt(), state = server.arg("state").toInt();
  if (!server.hasArg("ch") || ch < 0 || ch > 7 || (state != 0 && state != 1)) {
    server.send(400, "text/plain", "Invalid relay channel or state");
    return;
  }
  if (ch == AC_RELAY && ac.on) { server.send(409, "text/plain", "Relay 1 is controlled by ByPass cond. Disable ByPass cond in HRV Automation first."); return; }
  if (ch == BS_RELAY && bs.on) { server.send(409, "text/plain", "Relay 8 is controlled by Basement vent. Disable it on the Basement tab first."); return; }
  if (splOfRelay(ch) >= 0) { server.send(409, "text/plain", "This relay carries the IR signal of a split AC. Change it on the Split ACs tab."); return; }
  setRelay(ch, state == 1);
  server.sendHeader("Location", "/relays");
  server.send(303, "text/plain", "Relay updated");
}

// ============================================================ setup / loop
void setup() {
  Serial.begin(115200);
  pinMode(BOOT_BTN, INPUT_PULLUP);
  authInit();
  delay(300);
  Serial.println("\nHKL-EA8 HRV controller");

  loadConfig();
  splLoad();
  if (RS485_DE >= 0) { pinMode(RS485_DE, OUTPUT); digitalWrite(RS485_DE, LOW); }
  uartApply();

  // pinMode must come before begin(): begin() then writes the start level (all off) in one I2C transaction
  for (int ch = 0; ch < 8; ch++) relays.pinMode(ch, OUTPUT, RELAY_OFF);
  if (!relays.begin()) Serial.println("WARNING: PCF8574 relay expander did not initialize.");
  dbgBegin();   // same I2C bus, started by relays.begin()

  fsOk = LittleFS.begin(true);
  FM.ok = fsOk;
  // Heat pump history: own partition "wpm" (partitions.csv), formatted on the first mount
  FW.ok = wpmLfs.begin(true, "/wpmfs", 5, "wpm");
  if (FW.ok) { for (auto &dn : WPM_DIRN) for (const char *d : dn) if (!wpmLfs.exists(d)) wpmLfs.mkdir(d); }
  else Serial.println("WARNING: wpm partition not available (old partition table?), no heat pump history.");
  if (fsOk) {
    const char *dirs[] = {"/m", "/h", "/d", "/ir", "/dbm", "/dbh", "/dbe", "/bsm", "/bsd"};
    for (const char *d : dirs) if (!LittleFS.exists(d)) LittleFS.mkdir(d);
    const char *old[] = {"/hpm", "/hph", "/hpe"};   // heat pump history before the Debug tab: not migrated
    for (const char *d : old) if (LittleFS.exists(d)) { rmFiles(FM, d); LittleFS.rmdir(d); addLog("Removed old heat pump history %s", d); }
  } else {
    Serial.println("WARNING: LittleFS not available, history disabled.");
  }

  stoGuard();   // low space only; retention once the time is known
  irsend.begin();
  irrecv.setUnknownThreshold(12);   // shorter unknown bursts are noise

  if (!ETH.begin(ETH_TYPE, ETH_ADDR, ETH_MDC_PIN, ETH_MDIO_PIN, ETH_POWER_PIN, ETH_CLK_MODE))
    Serial.println("ETH.begin() reported failure.");
  ETH.config(local_IP, gateway, subnet, dns1, dns2);
  configTzTime(TZ_INFO, NTP1, NTP2, NTP3);

  server.addMiddleware(authCheck);   // web login, before every route (also /relays and not-found)
  server.on("/", HTTP_GET, handleRoot);
  server.on("/favicon.ico", HTTP_GET, [] { server.send(204); });  // the pages carry an inline SVG icon
  server.on("/relays", HTTP_GET, handleRelays);
  server.on("/relay", HTTP_GET, handleRelay);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/log", HTTP_GET, handleLog);
  server.on("/api/config", HTTP_GET, handleConfigGet);
  server.on("/api/config", HTTP_POST, handleConfigSet);
  server.on("/api/power", HTTP_POST, handlePower);
  server.on("/api/preset", HTTP_POST, [] {
    String m = server.arg("m"), e;
    if (m == "stop") { if (!prs.m) { sendErr("no mode is running"); return; } prEnd(true, "Web"); }
    else if (m == "boost" || m == "away") e = prStart(m == "boost" ? 1 : 2, "Web");
    else e = "unknown mode";
    if (e.length()) sendErr(e); else { pollNow = true; sendOk(); }
  });
  server.on("/api/speed", HTTP_POST, handleSpeed);
  server.on("/api/write", HTTP_POST, handleWrite);
  server.on("/api/addr", HTTP_POST, handleAddr);
  server.on("/api/raw", HTTP_POST, handleRaw);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/csv", HTTP_GET, handleCsv);
  server.on("/api/storage", HTTP_GET, handleStorage);
  server.on("/api/history/clear", HTTP_POST, handleClear);
  server.on("/api/split", HTTP_GET, handleSplitGet);
  server.on("/api/split/cfg", HTTP_POST, handleSplitCfg);
  server.on("/api/split/del", HTTP_POST, handleSplitDel);
  server.on("/api/split/send", HTTP_POST, handleSplitSend);
  server.on("/api/split/copy", HTTP_POST, handleSplitCopy);
  server.on("/api/split/cmddel", HTTP_POST, handleSplitCmdDel);
  server.on("/api/split/offtimer", HTTP_POST, handleSplitOffTimer);
  server.on("/api/ir/scan", HTTP_GET, handleScanGet);
  server.on("/api/ir/scan", HTTP_POST, [] { scanStart(); sendOk(); });
  server.on("/api/ir/stop", HTTP_POST, [] { scanStop(); sendOk(); });
  server.on("/api/ir/use", HTTP_POST, handleIrUse);
  server.on("/api/ir/learn", HTTP_POST, handleIrLearn);
  server.on("/api/tg", HTTP_GET, handleTgGet);
  server.on("/api/tg/test", HTTP_POST, handleTgTest);
  server.on("/api/filter/reset", HTTP_POST, [] { filtReset("Web"); sendOk(); });
  server.on("/api/dbg", HTTP_GET, handleDbg);
  server.on("/api/dbg/hist", HTTP_GET, handleDbgHist);
  server.on("/api/wpm", HTTP_GET, handleWpmGet);
  server.on("/api/wpm/hist", HTTP_GET, handleWpmHist);
  server.on("/api/wpm/set", HTTP_POST, handleWpmSet);
  server.on("/api/wpm/dhw", HTTP_POST, [] { WpmUse u(wpmArg()); String e = wpmDhwSet(server.arg("stop").toInt() != 0, "Web"); if (e.length()) sendErr(e); else sendOk(); });
  server.on("/api/wpm/clear", HTTP_POST, [] { WpmUse u(wpmArg()); if (!FW.ok) { sendErr("heat pump flash not available"); return; } wpmClear(); sendOk(); });
  server.on("/api/bs", HTTP_GET, handleBsGet);
  server.on("/api/bs/mode", HTTP_POST, handleBsMode);
  server.on("/api/bs/hist", HTTP_GET, handleBsHist);
  server.on("/api/bs/clear", HTTP_POST, [] { if (!fsOk) { sendErr("file system not available"); return; } bsClear(); sendOk(); });
  server.on("/api/dbg/clear", HTTP_POST, [] { if (!fsOk) { sendErr("file system not available"); return; } dbgClear(); sendOk(); });
  server.begin();
  tgBegin();

  addLog("Started: http://%s/  (Modbus addr %u, %lu %s)", local_IP.toString().c_str(), cfg.addr, (unsigned long)cfg.baud, FMT_NAME[cfg.fmt]);
}

void loop() {
  server.handleClient();
  if (pollNow || millis() - lastPollMs >= cfg.pollSec * 1000UL) {
    pollNow = false;
    pollUnit();
    acTick();
    tnPoll();
  }
  restoreTick();
  prTick();
  minuteTick();
  scanTick();
  splTick();
  dbgTick();
  bsTick();
  wpmTickAll();
  tgTick();
  tnTick();
  saveDesiredIfDirty();
  authRecoverTick();
}
