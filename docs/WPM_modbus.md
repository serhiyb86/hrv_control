# Heat pump WPM over Modbus RTU (issue #10)

Unit: Buderus WPS140L with a Dimplex WPM heat pump manager on Carel **pCO2** (`PCO2KW0BM0`), program **WPM_H_H46**.
Sources (Dimplex wiki; only the **software H** addresses are copied here, the J/L/M addresses are different):
- Modbus RTU connection (EN), the full data point list with an H column:
  https://dimplex.atlassian.net/wiki/spaces/DW/pages/2900787230/Modbus+RTU+connection+EN
- Modbus RTU Anbindung (DE), card, wiring, menu paths per software version:
  https://dimplex.atlassian.net/wiki/spaces/DW/pages/2862481429/Modbus+RTU+Anbindung
- Statusmeldungen (DE), sibling pages Sperrmeldungen / Störmeldungen / Sensorfehler under "Systemstatus":
  https://dimplex.atlassian.net/wiki/spaces/DW/pages/3440443860/Modbus+RTU+-+Statusmeldungen
- Page text via REST without a browser: `https://dimplex.atlassian.net/wiki/rest/api/content/<id>?expand=body.view`

## Hardware

- Card: **Dimplex LWPM 410** (art. 339410) = relabelled **Carel PCOS004850** (opto-isolated RS485, the label in the ads says
  PCOS004850). PCO2004850 (the pCO2 manual's own part) works too. The card is only a transceiver; Modbus is in the WPM program.
- Slot "Serial Card / BMS Card" (pCO2 hatch, item 14 in `docs/connection.pdf`). Power off, remove the cover, break out the
  3-pole hole, plug in on the two supports, close.
- Terminal: 1 = GND, 2 = RX+/TX+ (A), 3 = RX-/TX- (B). Shielded 2 x 0.5 mm², max 50 m. 120 Ω between 2 and 3 at the bus end.
- Dimplex minimum is **H_H50** (we have H_H46). If H46 does not answer, ask ferndiagnose@dimplex.de (unit name, serial
  number, software version) for an update.

## Settings on the WPM (software H)

«Menü» + «Enter» → **Modem**: Protokoll, Adresse (1–199, factory 1), Baudrate (1200/2400/4800/9600/19200, factory 9600).
Below L23 the format is fixed **8N1**. Plan: **4800 8N1, address 1**, same bus as the HRV (slave 14, 4800 8N1).

## Protocol

Slave, RTU. FC01 read coils, FC02 read discrete inputs, FC03 read holding, FC04 read input registers, FC05 write single
coil, FC06 write single register. **No FC16.** Inputs and outputs are listed as *coils* (FC01), read-only.

Unknowns to settle at commissioning (read-only, compare with the display):
1. Address offset: whether the listed number is the PDU address or PDU + 1. Check with outdoor temperature (reg 27).
2. Temperature format: the EN page says "16 bit float", the DE page says "int16, 0.1 °C". Expect signed int16 ×0.1.
3. Max registers per FC03 request (the HRV allows only 20). Start with blocks of ≤ 20, fall back to single reads.
4. FC03 or FC04 for the registers (both are supported; use FC03 first).
5. Setting scales: whether "0.5–5.0 K" / "15.0–30.0 °C" settings are stored ×10.

## Registers, software H

### Operating data (R, °C, int16 ×0.1 expected)
| Reg | Value |
|---|---|
| 27 | Outdoor temperature (R1) |
| 29 | Return temperature (R2) |
| 28 | Return temperature setpoint |
| 31 | Flow temperature (R9) |
| 30 | Hot water temperature (R3) |
| 40 | Hot water setpoint |
| 41 | Heat source outlet (R6) = brine out |
| 32 / 33 | 2nd heating circuit setpoint / temperature (R5) |
| 34 / 35 | 3rd heating circuit setpoint / temperature (R13) |
| 36 / 38 | Room temperature 1 / 2 |
| 37 / 39 | Room humidity 1 / 2 |
| 42 / 43 | Passive cooling flow (R11) / return (R4) |

Heat source inlet (R24) is not available on H. One block 27–43 covers all temperatures.

### System status (R, uint16)
| Reg | Value |
|---|---|
| 14 | Status (0–30, table below) |
| 94 | Lock reason (table below) |
| 13 | Fault (0 = none, table below) |

**Status 14 (H/J):** 0 off · 1 HP on heating · 2 HP on heating · 3 HP on pool · 4 HP on hot water · 5 heating + 2nd heat
generator · 6 pool + 2nd HG · 7 hot water + 2nd HG · 8 primary pump pre-run · 9 heating flush · 10 lock (see reg 94) ·
11 lower operating limit · 12 low pressure limit · 13 low pressure shutdown · 14 high pressure protection · 15 switching
cycle lock · 16 minimum off time · 17 grid load · 18 flow monitoring · 19 2nd heat generator · 20 brine low pressure ·
21 HP on defrost · 22 upper operating limit · 23 external lock · 24 cooling mode · 25 frost protection cold · 26 flow limit ·
27 dew point monitor · 28 dew point · 29 passive cooling.

**Lock 94 (H):** 1 outdoor temperature · 2 bivalent alternative · 3 bivalent regenerative · 4 return · 5 hot water ·
6 system check · 7 utility lock (EVU).

**Fault 13 (H/J):** 0 none · 3 compressor load · 4 coding · 5 low pressure · 6 antifreeze · 7 outdoor sensor ·
8 return sensor · 9 hot water sensor · 10 frost protection sensor · 11 2nd heating circuit sensor · 12 freeze protection
sensor (7–12 = short circuit or break) · 13 brine low pressure · 14 primary motor protection · 15 flow · 16 hot water ·
17 high pressure · 19 hot gas thermostat · 20 cooling operating limit · 23 temperature difference.

### Run hours (R, uint16, h)
64 compressor 1 · 65 compressor 2 · 66 primary pump / fan (M11) · 67 2nd heat generator (E10) · 68 heating pump (M13) ·
69 hot water pump (M18) · 70 flange heater (E9) · 71 pool pump (M19).

### Heat amounts (R, uint16, kWh)
Heating 228/229/230, hot water 231/232/233, pool 234/235/236 = digits 1–4 / 5–8 / 9–12:
`total = r[9-12] * 100000000 + r[5-8] * 10000 + r[1-4]`. Only with pressure sensors or an external heat meter (WMZ);
may read 0 on this unit.

### Inputs (FC01 coils, R)
57 hot water thermostat · 58 pool thermostat · 56 utility lock (EVU) · 63 external lock.

### Outputs (FC01 coils, R)
80 compressor 1 · 81 compressor 2 · 82 primary pump M11 / fan M2 · 83 2nd heat generator E10 · 84 heating pump M13 ·
85 hot water pump M18 · 86 / 87 mixer M21 open / closed · 88 additional circulation pump M16 · 89 flange heater E9 ·
90 heating pump M15 · 91 / 92 mixer M22 open / closed · 94 heating pump M14 · 95 pool pump M19 ·
96 changeover room thermostats N9 · 98 primary pump cooling M12 · 99 cooling pump M17.
One FC01 read 56–99 (44 coils) covers inputs and outputs.

### Settings (R/W, uint16, FC06)
| Reg | Value | Range |
|---|---|---|
| 134 | Operating mode | 0 summer, 1 auto (winter), 2 vacation, 3 party, 4 2nd heat generator, 5 cooling |
| 135 | Party hours | 0–72 |
| 136 | Vacation days | 0–150 |
| 129 | Heating curve parallel shift, HC1 | 0–38 = −19…+19 K (value − 19) |
| 130 | Fixed setpoint temperature, HC1 | 18–60 °C |
| 142 | Heating curve end point, HC1 | 20–70 °C |
| 21 | Room temperature, HC1 | 15.0–30.0 °C |
| 22 | Hysteresis, HC1 | 0.5–5.0 K |
| 151 | "Hysteresis" (probably cooling setpoint) | 10–35 °C |
| 149 | Hot water target temperature | min…85 °C |
| 131 | Hot water hysteresis | 2–15 K |
| 19 | 2nd heat generator limit temperature (bivalence point) | −25…35 °C |
| 20 | 2nd HG mixer hysteresis | 0.5–2.0 K |
| 37 | 2nd HG mixer runtime | 30–85 min |

There is **no on/off register**. Heating off = mode 0 (summer; hot water still runs). Hot water off = the hot water block
below. A full stop needs a board relay on the WPM's utility lock or external lock input (the coils 56 / 63 only show the
state).

2nd/3rd heating circuit (same numbers on H/J/L/M): write 2 or 3 to **209**, then 211 curve end point, 212 fixed value,
213 parallel shift (0–38), 214 mixer runtime, 215 maximum temperature (per the table), 216 cooling room setpoint.

### Time functions (same numbers on H/J/L/M, range 1…127)
Write the function to **192**, then read/write 193–208:
- 192: 1/2 lowering/raising HC1, 3/4 HC2, 5/6 HC3, 7 hot water block, 8 thermal disinfection, 12 DHW circulation pump,
  13 ventilation.
- 193/194 start 1 h/min, 195/196 end 1 h/min, 197/198 start 2, 199/200 end 2 (0–23 / 0–59).
- 201–207 Sunday…Saturday: 0 yes, 1 no, 2 time 1 only, 3 time 2 only (disinfection: 0 yes, 1 no).
- 208 lowering/raising value 0–19 K (disinfection: temperature 60–85 °C).
- Coils 125 / 126: time 1 / time 2 active (R).

### Stop hot water (DHW) = hot water block for the whole day
There is no DHW on/off register. Stop: save 193–207 for function 7, then write `192 = 7`, `193 = 0`, `194 = 0`, `195 = 23`,
`196 = 59`, `201…207 = 2` (time 1 every day). Check: coil 125 = 1, display shows the hot water lock. Resume: `192 = 7`, write
the saved 193–207 back (or `201…207 = 1` = no block). Independent of the operating mode (134).
To verify at commissioning: the meaning of day value 0 ("yes", probably time 1 and 2) and whether hot water can start in
the 23:59–00:00 gap (if so, time 2 = 23:59–00:00 with day value 0).

### Clock (R/W)
155 hour, 156 minute, 157 month, 158 weekday (1 = Monday … 7 = Sunday), 159 day, 160 year (0–99). After writing a value,
write 1 to its "set" coil (FC05): 130 hour, 131 minute, 133 month, 135 weekday, 132 day, 134 year. The page says clock sync
works only from J/L/M, so treat it as untested on H.

## Firmware notes

- Phases 1 and 2 (read-only, Heat pump tab, history on the `wpm` partition) are in the firmware: `wpmPoll()`, settings under
  NVS key `"wpm"`, `GET /api/wpm`, `GET /api/wpm/hist`. The WPM gets its
  own link state; a silent WPM does not touch the HRV link counters.
- A WPM transaction blocks the loop like an HRV one. Every `wpm.poll` s (default 10): status 13–14 (probe), temperatures
  27–43, lock 94, coils 56–99 and 125–126 = 5 requests. Every 5 min: 19–22, 64–71, 129–160 (2 requests), 228–236.
- Writes (phase 3, in the firmware): only through `wpmWrite()` (FC06, read-back) from `wpmSetOne()` (range check of the
  new value and of the value the WPM holds now, logging) and `wpmDhwSet()` (Stop hot water above). Heat pump tab → Operating
  mode / Hot water / Heating. Don't write on the live unit without asking the user.
- To verify with the first writes: R22 hysteresis stored ×10 or whole ("Settings with decimals" on the Connection card),
  read-back of R192 after selecting function 7, coil 125 = 1 after Stop, and the 23:59–00:00 gap (see above).

## Commissioning

The settings below are on the Heat pump tab → Connection; the curl lines do the same.

1. Enable it: `curl -X POST http://192.168.1.200/api/config -d section=wpm -d on=1 -d addr=3`
   The address must differ from the HRV (14) and, while the basement vent is on, from its sensors (default 1 and 2).
2. Compare `curl http://192.168.1.200/api/wpm` with the WPM display: `t.out` against the outdoor temperature.
   - Values one register off (e.g. `t.out` shows the return setpoint): set `ofs=-1`.
   - Temperatures 10× too small: set `ts=1`.
   - The log says "block … timeout": lower `blk` (e.g. 10).
   - Many entries in `abs`: try `fc=4`.
3. Single probes without the poller: `curl -X POST http://192.168.1.200/api/raw -d slave=1 -d op=r3 -d reg=27 -d cnt=1`
   (`op=r1` for coils). These don't count against the HRV link.
4. Write the results into "Unknowns to settle at commissioning" above.
