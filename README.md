# Hardware
Board Model: HKL-EA8
In Arduino IDE: NodeMCU-32S
![alt text](docs/image.png)

## Example code
https://github.com/hankerila-MA/HKL-EA8

# Build and flash
The sketch needs the ESP32 core (Arduino-ESP32 3.x or 4.0), the **PCF8574 library** (Renzo Mischianti) and **IRremoteESP8266** (split ACs over IR).

`partitions.csv` in the sketch folder replaces the core's partition table: one 1.625 MB app instead of two 1.25 MB OTA slots (OTA is not used), plus an 896 KB partition `wpm` for the heat pump history. Settings (NVS) and LittleFS keep their place, so history and recorded IR commands survive the switch. The board definition still says 1.25 MB, and the sketch is bigger (~1.41 MB), so the size limit has to be raised to 1703936 (the app partition; a bigger sketch then fails to build instead of overwriting the heat pump history): once per computer with `boards.local.txt` (below), or with `--build-property` on each CLI compile.

## Raise the size limit (once per computer)
Create `boards.local.txt` next to the ESP32 core's `boards.txt`, in `%LOCALAPPDATA%\Arduino15\packages\esp32\hardware\esp32\<version>\`, with this line:

```
nodemcu-32s.upload.maximum_size=1703936
```

Install the ESP32 core first (see below), then run this in **PowerShell**; it writes the file into every installed core version:

```powershell
Get-ChildItem "$env:LOCALAPPDATA\Arduino15\packages\esp32\hardware\esp32" -Directory | ForEach-Object { Set-Content "$($_.FullName)\boards.local.txt" "nodemcu-32s.upload.maximum_size=1703936" }
```

Restart the Arduino IDE afterwards. A core update installs into a new version folder: run the command again. Only use this with sketches that bring their own `partitions.csv`; with the default partitions a 1.6 MB sketch does not fit.

## Arduino IDE
1. **File → Preferences → Additional boards manager URLs:** `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Tools → Board → Boards Manager:** install **esp32** by Espressif Systems.
3. **Tools → Manage Libraries:** install **PCF8574 library** (by Renzo Mischianti) and **IRremoteESP8266**.
4. Raise the size limit (above) and restart the IDE.
5. Open `hrv_control.ino`. **Tools → Board → esp32 → NodeMCU-32S**, **Tools → Port:** the board's COM port.
6. **Upload.** The serial log is in **Tools → Serial Monitor** at 115200 baud.

## Arduino CLI
Install it on Windows with `winget install ArduinoSA.CLI` (then open a new terminal), or download the zip from the [releases page](https://github.com/arduino/arduino-cli/releases), unpack `arduino-cli.exe` and add its folder to `PATH`. Check with `arduino-cli version`. The CLI uses the same cores and libraries as the Arduino IDE, so on a computer that already builds the sketch in the IDE the setup below can be skipped.

```bash
arduino-cli config init
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32
arduino-cli lib install "PCF8574 library"
arduino-cli lib install IRremoteESP8266
```

Plug the board in over USB, find its port, then compile, flash (replace `COMx`) and open the serial log. Run them in the sketch folder:

```bash
arduino-cli board list
arduino-cli compile --fqbn esp32:esp32:nodemcu-32s --build-property upload.maximum_size=1703936 .
arduino-cli upload  --fqbn esp32:esp32:nodemcu-32s -p COMx .
arduino-cli monitor -p COMx -c baudrate=115200
```

Or compile and flash in one step:

```bash
arduino-cli compile --upload -p COMx --fqbn esp32:esp32:nodemcu-32s --build-property upload.maximum_size=1703936 .
```

With `boards.local.txt` in place, `--build-property ...` can be left out. Close the IDE's Serial Monitor before uploading from the CLI (and the other way round): only one program can hold the COM port.

# Telegram bot
1. In Telegram, talk to BotFather, send `/newbot` and copy the token.
2. Web UI → **Telegram** tab: paste the token, switch it on, Save.
3. Send any message to your bot. It shows up under **Allowed chats** as rejected; press **Add**, then **Save**.
4. Press **Send test message**.
5. Optional: send `/setuserpic` to BotFather and upload `docs/bot_avatar.png` as the bot photo.

Up to 10 chats (people or groups) can be allowed. Only the listed chats get answers; everyone else is ignored.

# Basement vent sensors
The basement vent (issue #12) switches the basement fan on **relay 8** and reads two RS485 temperature / humidity sensors (XY-MD02 / SHT20 type) on the same A/B pair as the HRV unit:

- basement sensor: Modbus address **1**, outdoor sensor: address **2** (any free address works; both can be changed in the basement settings). The HRV keeps 14.
- both must run at the HRV's line settings, **4800 8N1**. Most sensors ship at 9600, so set them once from a PC with a USB-RS485 adapter (e.g. QModMaster or Modbus Poll): on most XY-MD02 holding register `0x0101` = address and `0x0102` = baud rate code. The codes differ between versions, so use the seller's sheet. Power-cycle the sensor afterwards. Check before buying that the model offers 4800.
- the firmware only reads: function 04, register 1 = temperature x10, register 2 = humidity x10 (function and first register can be changed if a sensor differs).

Put the basement sensor away from the inlet and off cold walls, the outdoor one in the shade and away from the fan outlet.

# Remote access (from outside the home network)
The web UI has no HTTPS. Without the optional web login (below) anyone who reaches it can switch the unit, change the timer and rules, toggle the relays and write raw Modbus registers (`/api/raw`, `/api/addr`). **Do not port-forward the router to `192.168.1.200`, even with the login on**: the login keeps the password itself off the wire, but the pages are not encrypted. TLS on the ESP32 is slow and needs certificates on the device.

Keep the ESP32 LAN-only and get into the LAN through a VPN. Options, best first:

1. **Tailscale** (WireGuard-based, free for personal use). The ESP32 can't run it, so install it on an always-on device at home (Raspberry Pi, NAS or a router that supports it) and enable **subnet routing** for `192.168.1.0/24`. With the Tailscale app on the phone, `http://192.168.1.200/` works from anywhere. No open ports, works behind CGNAT, traffic is encrypted.
2. **WireGuard on the router** (OpenWrt, Keenetic, MikroTik, ASUS, FritzBox and others support it). Same result with no third-party service. It opens one UDP port, but WireGuard doesn't answer unauthenticated packets, so the port looks closed to scanners. Needs a public IP (not CGNAT) and dynamic DNS if the IP changes.
3. **Cloudflare Tunnel + Cloudflare Access**, for a normal browser URL without a VPN app. Run `cloudflared` on a home machine pointing at `http://192.168.1.200` and put an Access policy in front that allows only your email (one-time code login). Cloudflare handles HTTPS and login. Depends on Cloudflare and needs a domain.

The Telegram bot follows the same rule: the ESP32 only makes outgoing connections, so nothing is exposed. It answers only the allowed chats.

# Web login
Optional user name and password for the web UI and the whole `/api` (also `/relays`): **Advanced / Modbus** tab → Web login. Turn it on, enter a password twice (6–31 characters), Save. The browser then asks once per session. It is HTTP digest login: the password is never sent, only a hash, and a Basic (plain text) login is refused. After 10 wrong logins within 2 minutes the controller refuses logins for 2 minutes. Use it on top of the VPN or tunnel above, against other devices on the home network, not instead of them.

Scripts: `curl --digest -u admin:yourpass http://192.168.1.200/api/state`.

## Forgot the password
Any of these turns the login off; the user name and password stay stored, so it can be switched on again on the same card. Other settings are not touched.

1. **Telegram**: send `/weblogin off` to the bot from an allowed chat (`/weblogin` shows the state).
2. **USB serial**: connect the board by USB, open the serial monitor at 115200 baud (`arduino-cli monitor -p COMx -c baudrate=115200`, or the Arduino IDE Serial Monitor with line ending "Newline") and type `weblogin off`. `weblogin` shows the state.
3. **BOOT button** (GPIO0): while the controller is running, hold it for 10 seconds. Do not hold it while powering up or resetting: that starts the ESP32 flash mode instead (power-cycle again without the button to leave it).

Re-uploading the sketch does not reset the password (settings live in NVS). Erasing NVS (`esptool erase_region 0x9000 0x5000`) does, but it also resets every other setting.

# Plans to develop the app

1. by pass as ByPass cond — done (ByPass cond mode, issue #2)
2. control air conditioners over IR — done (Split ACs tab, up to 8, one per relay)
3. vent for basement — done (Basement tab, relay 8, issue #12)
4. connect to Telegram bot — done (issues #5, #7, #8, #9, #16)
5. fix timer to be able to schedule on in one day and off in next day — done (off earlier than on runs past midnight)

