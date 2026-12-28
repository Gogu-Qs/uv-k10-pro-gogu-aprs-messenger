# UV-K10 Pro GOGU APRS Messenger

**GOGUFW APRS Messenger 0.1.3** brings APRS messaging, packet monitoring and GPS beacons to the Quansheng UV-K10 Pro. You can keep your voice frequencies on VFO A and B while the radio checks a separate APRS frequency in the background.

**Open APRS Messenger** from the K10 main screen by pressing **F + MENU** or holding **2**.

Built on **F4HWN Fusion 8.0.0** for the UV-K10 Pro, this firmware retains **Fusion multiboot support** and works with UV Studio.

## Install v0.1.3

> [!IMPORTANT]
> **Install all four apps separately in UV Studio.** The firmware package contains the firmware and its assets. FM VFO, FM Memory, Search and Spectrum each require their own app file for the corresponding shortcuts to work.

1. Back up your radio settings and channels. Download the firmware and the four-app ZIP archive from the [v0.1.3 release](https://github.com/Gogu-Qs/uv-k10-pro-gogu-aprs-messenger/releases/tag/v0.1.3).
2. Use UV Studio to install `GOGUFW-APRS-K10Pro-v0.1.3.bin`.
3. Extract `GOGU-Apps-K10Pro-v0.1.3.zip`. Open the UV Studio app manager and install **`FMVFO.app`**, **`FMMemory.app`**, **`Search.app`** and **`Spectrum.app`**. Both FM apps are required to switch between tuning and memory with **V/M**.
4. If you use CHIRP, load the [v0.1.3 CHIRP module](https://github.com/Gogu-Qs/uv-k10-pro-gogu-aprs-messenger/releases/download/v0.1.3/GoguAprs_K10Pro_0_1_3.py) and download a fresh image from the radio.

## Background APRS reception

Set **APFreq** to your local APRS frequency and enable APRS. You can leave VFO A on a repeater and VFO B on a simplex channel, then tune either one without changing the APRS frequency. The radio checks **APFreq** in the background even when Messenger is closed. Neither VFO needs to be reserved for APRS.

The radio shares one receiver between voice and APRS. It briefly tunes to the APRS frequency during idle periods and can stay longer when it detects activity. Voice reception and PTT take priority. Power saving limits listening to wake periods. Packets can be missed while the receiver is busy or asleep.

## What changes from F4HWN Fusion 8.0.0?

GOGU keeps Fusion's GPS, multiboot and overlay app support. The following changes apply to this build.

| Area | GOGU APRS Messenger v0.1.3 |
| --- | --- |
| APRS | GOGU Messenger replaces the original APRS menus. It adds independent background monitoring, an inbox, sent messages with ACK tracking and a packet log. |
| Beacons | Use the global MyCall, select GPS or a fixed position, set APRS transmit power and schedule automatic beacons. |
| Radio controls | Assign APRS actions to side keys, send a call tone with F + 9 and disable Roger per channel. The display adds a clock, date and APRS status icons. |
| FM and Search | Two linked FM apps support named stations. The Search app handles frequency and tone searches outside the main firmware. |
| Spectrum | Spectrum remains an app. The GOGU version switches between frequency sweeps with up to 512 samples and memory scans by list. |
| Omitted features | This build leaves out Full Watch, VOX, RF Log, K5Viewer, Action Picker, Rescue Ops, logos and F4HWN QR codes. |

## What's new in GOGUFW

### APRS Messenger

- **Send and track messages.** Compose up to 67 characters using the keypad. After the radio queues a message, it opens **Sent** with the newest entry selected. With acknowledgements enabled, the status changes from `?` to `+` when the recipient acknowledges the message.
- **Browse stored messages.** Inbox holds 32 messages, Sent holds 16 and APRS Log shows the latest 64 packets. Hold either arrow key to move quickly through a list or an open message. Lists show the time, and the reader shows the date and time.
- **Keep your place.** When a packet arrives, the reader stays on the same record. If the oldest record is replaced while you're reading it, the radio shows `EXPIRED` and returns to the list.
- **Read weather reports at a glance.** Temperature, humidity, wind speed, wind direction and pressure share one page. If the report includes a position, press **F** to see it. Press **\*** to inspect the raw packet.
- **Choose what gets your attention.** Configure packet filters, previews, message tones and the unread LED. You can reply to a station directly from APRS Log.

### GPS and beacons

Choose a live GPS position or fixed coordinates. GPS mode checks for a fresh fix before transmitting a beacon. If there is no fix, the radio shows `NO GPS FIX` and skips the transmission. Your saved fixed position stays unchanged.

The radio remembers the last working GPS serial speed, checks whether GPS and BeiDou are enabled together and requests dual mode when needed. It saves the first valid position and updates it every ten minutes when a fresh fix is available. At startup, it can send the receiver the clock time and a position up to 24 hours old. The effect on time to first fix depends on the receiver and reception conditions.

### Everyday radio controls

- Assign APRS Messenger, APRS Log, APRS Beacon, GPS or Call TX to short or long presses of **F1**, **F2** and **F3**.
- Choose a call tone and volume. Use **No Roger** to suppress the end-of-transmission tone on individual channels.
- Show local time, date and time, or neither between the two VFOs. The clock yields the space when the radio needs to display other information.
- Check the status bar for APRS, automatic beaconing and active power saving.

## Send your first APRS message

1. Set **MyCall** in the Radio menu. The messenger uses this shared callsign. Set the numeric suffix separately under **APSSID**.
2. In the APRS menu, set **APFreq** to your local APRS frequency and **APPwr** to the desired transmit power. Enable APRS and turn on ACK if you want delivery confirmation.
3. With the K10 keypad layout, press **F + MENU** or hold **2** to open the messenger. Choose **Compose** and enter the destination. In letter mode, tap **1** for the hyphen and hold a number key for a digit. For example, enter `TA4CCG-5`.
4. Press **MENU** to write the message, then **MENU** again to send. Follow the delivery status in **Sent**.

For position reports, set **APPos** to **GPS** or **FIXED**. Enter fixed coordinates under **APFix**. Set **APBcn** to **OFF**, **30s**, **1m**, **5m**, **10m** or **30m**. You can also choose a symbol, path and beacon comment.

## Main screen shortcuts

These shortcuts use the **K10** keypad layout. Press **F** followed by the indicated key for an F shortcut.

| Keys | Action |
| --- | --- |
| **F + MENU** or hold **2** | Open APRS Messenger |
| **F + 0** | Open FM VFO |
| Hold **0** | Open FM Memory |
| Hold **4** | Start frequency search |
| Hold **5** | Start CTCSS/DCS search |
| Hold **8** | Open Spectrum GG |
| **F + 8** | Cycle the backlight through always on, off and normal timeout |
| **F + 9** | Transmit the selected call tone |

## Programming with CHIRP

Load the [0.1.3 driver](GoguAprs_K10Pro_0_1_3.py) and download a fresh image from the radio before editing. Keep a copy of the original image. Uploads write the channel data in the open image, so an older image can replace newer assignments.

- **Scanlists (ChList)** assigns a channel to one of 24 lists. **OFF** removes membership. **ALL** includes the channel in every list. **Exclude from scan** temporarily skips a channel while preserving its assignment.
- **Default Scan Lists (ScList)** selects the active list. Choose **MIX** for a custom combination or **ALL** to scan all eligible channels.
- **Programmable keys** include short and long presses of F1, F2 and the blue F3 key, plus a long press of MENU. **KeyMap** selects the K1 or K10 numeric shortcuts independently.
- **APRS BEACON** sends a position report and **CALL TX** transmits the selected call tone. The separate **BEACON** and **TONE CALL** entries launch optional apps. App shortcuts require the corresponding app to be installed.

The driver reads back channel attributes, scan settings and key assignments after upload and reports the first mismatch by address.

## Companion apps

Use the four release files listed below or build them from source. In either FM app, press **V/M** to switch between tuning and saved stations. Use **BAND** to cycle through broadcast bands.

| App | Features | Build output |
| --- | --- | --- |
| [Search](App/apps/search/) | Find a nearby signal's frequency or identify its CTCSS/DCS tone | `Search.app` |
| [FM VFO](App/apps/fmvfo/) | Tune broadcast FM and save named stations | `FMVFO.app` |
| [FM Memory](App/apps/fmmemory/) | Browse saved stations by name and band | `FMMemory.app` |
| [Spectrum GG](App/apps/spectrum/) | Sweep frequencies with up to 512 samples or scan memory channels by list. Use **V/M** to switch modes | `Spectrum.app` |

## Build from source

Install CMake 3.22 or newer, Ninja, Python 3 and the Arm GNU Toolchain. The tested compiler is `arm-none-eabi-gcc` 15.2.1. Compiler version matters because the firmware is close to the internal flash limit.

Run these commands from the repository root.

```sh
cmake --preset Fusion
cmake --build --preset Fusion --parallel
```

The UV Studio package at `build/Fusion/f4hwn.fusion.bin` contains the firmware and its assets. This repository started from local firmware revision `415ebb0`. Builds from a Git checkout show the current short commit ID in System Info.

To build all four apps, run the following in Bash. Each app's output appears in its own source directory.

```bash
for app in search fmvfo fmmemory spectrum; do
    (cd "App/apps/$app" && bash build.sh) || exit 1
done
```

## Tests

Build the firmware first. Host tests require a C compiler with AddressSanitizer and UndefinedBehaviorSanitizer support.

```sh
bash tests/aprs/run-k10.sh
bash tests/gps/run.sh
bash tests/spectrum/run.sh
```

To test CHIRP image handling and simulated transfers, run `python3 tests/aprs/test_chirp_k10.py` with the CHIRP source tree on `PYTHONPATH`.

The APRS suite skips the external Fusion app compatibility check when `archive/apps/v8.0.0/` is absent. Radio reception, GPS acquisition time and physical display behavior still need testing on the device.

## Credits and licensing

This project builds on the UV-K10 Pro port by Armel (F4HWN) and Johan Denoyer (F4WAT), with earlier work by DualTachyon, Egzumer and muzkr. See [NOTICE](NOTICE) and the [Apache 2.0 license](LICENSE). Individual components retain their own license notices.

See also the [APRS symbol credits](tests/aprs/assets/APRS_SYMBOL_COPYRIGHT.md) and [Spectrum adaptation notes](App/apps/spectrum/README.md).
