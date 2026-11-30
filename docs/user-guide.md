<!-- Edited by Claude Opus 5.5 | Owner: Julian Martus | Review priority: Low | Reviewed by: None -->
<!-- Exported from the Claude Docs "KalliFunghi User Guide" (https://claude.ai/artifact/4k9WHv2QxgfjobWTJo262V). Edit there, then export again. -->

# KalliFunghi User Guide

Oct 26, 2026 · Julian

KalliFunghi logs CO2, temperature, humidity and light in your grow box, shows the recent hours on its e-ink screen and saves every reading to the SD card. In the default mode it runs about 5 to 6 days on one battery charge.

## Getting started

1. Insert the SD card and plug the sensor cable into **Port A**.
2. Switch the device on: press the side button for about 2 s. The screen flashes black and white a few times, then shows the home screen.
3. Set the clock: tap **Sync** in the sidebar, open the KalliFunghi Sync page on your phone or PC, press **Connect** and then **Sync time** (see "Syncing the clock"). The clock is set when the page and the device show "Time set".
4. Place the device in the grow box, away from lamps and heaters. The first values appear after about a minute.

## The screen

Four plots on the left (CO2, temperature, humidity, light), the sidebar with status and the **Sync** and **Settings** buttons on the right. The online version of this guide shows a picture of the layout.

The home screen shows the last 6 h of each value (change the range in Settings): the current value large, plus the lowest and highest value in that time. The sidebar always shows the time and date, battery, mode and how long ago the clock was synced. On the home screen it also shows how long ago the CO2 sensor was calibrated ("CO2 cal 12d", or "never") and the current measurement with its day ("Run 4, day 12"). Marks appear there only when something needs attention (see Troubleshooting).

## Touch controls

| Gesture | What happens |
| --- | --- |
| Any touch | The screen updates more often for 5 min. Each further touch restarts the 5 min. |
| Tap a plot | Shows that plot full screen. |
| Double tap anywhere | Back to the home screen, from any page. |
| Tap **Sync** | Switches Bluetooth on for 2 min, so the KalliFunghi Sync page can connect. |
| Tap **Settings** | Opens the settings; tap it again to leave. |

Buttons react after about half a second: the device first waits to see whether a second tap follows. E-ink needs another moment to redraw, so wait for the screen to change before tapping again.

## Modes and update rates

Use **Eco** for normal operation. Choose **Ultra-Eco** when the device should run as long as possible on battery, and **Fast** only when you need to watch quick changes.

| Mode | Readings every | Screen, untouched | Screen after a touch (5 min) | Battery per charge |
| --- | --- | --- | --- | --- |
| Ultra-Eco | 5 min | 5 min | 30 s | about 1 to 2 weeks |
| Eco (default) | 30 s | 5 min | 30 s | about 5 to 6 days |
| Fast | 5 s | 5 min | 5 s | about 2 days |
| On USB power | 5 s | 5 s | 5 s | charging |

Battery times are first estimates and will be updated after measurements.

On USB power the device switches to full speed by itself and shows a plug symbol in the sidebar. A small dot right of the sampling mode in the sidebar blinks (black, white) with every reading cycle, so you can see that the device is running, also while the values show "settling". It shows on USB power and while the battery reads 100 %; on battery below that there is no dot, because it would cost too much power. It can take up to 10 min until it notices the cable. Unplugged, it returns to your chosen mode; when the battery is full this can take longer.

## Syncing the clock

Sync about once a month. On its own the clock runs slow by roughly 2 min per month, but the device learns this from your syncs and corrects it: after two syncs at least 2 days apart, the page shows the learned "Clock rate" and the clock then stays within a few seconds per month. Summer and winter time switch automatically. The clock is set over Bluetooth with the KalliFunghi Sync page; no internet and no password are needed, and the same page downloads and plots the data.

**When the device can be found:** after a tap on **Sync** for 2 minutes (Bluetooth costs a lot of battery, so it is off otherwise). On USB power it can always be found.

1. Tap **Sync** on the device. The bottom of the screen shows "Bluetooth on" and the minutes left.
2. Open the **KalliFunghi Sync** page (see "Opening the page") and press **Connect**. Choose "KalliFunghi" in the browser's list. The device then shows "connected" and stays on as long as the page is open.
3. The page shows the device time and how far it is off from your phone or PC. Press **Sync time**. Both show "Time set" with the correction.
4. Optional: download the data (see "Data and battery") and look at the charts.
5. Press **Disconnect** or close the page; Bluetooth then switches off. **Stop** on the device ends it at once.

While a page is connected, the bottom of the device's screen says so; the device stays awake and new readings appear live in the charts. After 10 min without using the page it disconnects. "Fast samples while connected" switches to 5 s readings until you disconnect.

Only one phone or PC can be connected at a time. There is no pairing: anyone nearby with the page can connect during the 2 minutes after a tap on Sync (or while on USB power).

"! Clock" in the sidebar means the clock was never synced or the last sync is older than 30 days. Readings taken before the first sync are still saved, in a separate file, and shown in the right place once the clock is set.

The Wi-Fi hotspot sync of earlier firmware is switched off in this version.

### Opening the page

Choose one of three ways. The page needs Chrome or Edge (see "Browsers").

1. **Installed app (recommended for phones):** open https://pilger15.github.io/KalliFunghi-M5paper/ once while online, then choose "Install app" or "Add to home screen" in the browser menu. After that it works without internet and updates itself the next time you are online.
2. **Local copy, no internet at all:** copy the file **`KalliFunghi.html`** (from the `web` folder) to the phone or PC, for example as an email attachment, and open it in Chrome or Edge. This single file is the one to send: `index.html` alone does not work and says "This page is incomplete". Downloaded data is stored per place you open it from: opening the file from a different folder or app starts with an empty data list.
3. **On the PC:** double-click `start-local.cmd` in the `web` folder. It opens the page at http://localhost:8765 in the browser. Keep the window open while you use the page.

**Browsers:** Chrome and Edge on Android, Windows, macOS and ChromeOS. On Linux only Chrome with the experimental web platform features flag. Firefox and Safari do not support Bluetooth pages; on an iPhone use a Bluetooth browser such as Bluefy. A page opened inside another app (an email or chat preview) usually has no Bluetooth: use "Open in Chrome". If Bluetooth is missing, the page says why at the top.

## Settings

Tap **Settings** in the sidebar; tap it again or double tap to leave. Settings are kept when the device is switched off.

| Setting | Options | Default |
| --- | --- | --- |
| Plot range | 1 h, 6 h, 24 h, 7 d | 6 h |
| Sampling mode | Ultra-Eco, Eco, Fast | Eco |
| Temperature offset (of the mode in use) | 0 to 10 °C in 0.5 steps | 0 °C |
| CO2 calibration | Calibrate CO2 now | — |
| Measurement | New measurement | — |

**CO2 calibration:** the device corrects its CO2 reading against fresh outdoor air (420 ppm). Once a week a box at the bottom of the screen reminds you; the device keeps working normally while it is shown.

1. Place the device outdoors for 30 min, away from people, traffic and exhaust.
2. Tap **Calibrated**. Leave it outside until the result appears; sometimes it first counts down up to 3 min.
3. The box shows the correction and disappears. **Postpone** hides the reminder for 24 h.

You can also calibrate at any time with **Calibrate CO2 now** in Settings: same steps, and the weekly reminder starts again from that day. Settings shows the date of the last calibration.

**New measurement:** tap it when you start a new grow batch. After you confirm, the device starts a new run: the plots start empty and the data goes into a new folder on the SD card. Earlier data stays on the card. The device then offers the CO2 calibration (**Yes** or **Later**); right before a new batch is a good time for it. If the SD card is missing or full, no new run is started.

**Temperature offset:** the sensor warms itself, so temperature can read a little high and humidity a little low. It warms more in Fast mode (on USB power, or with the page's Fast samples) than in Eco, so each mode has its own offset; Ultra-Eco uses the Eco one. The offset is subtracted from the reading and can only lower it. On the device, **−/+** changes the offset of the mode running now; the line under "Temp offset" says which ("for Eco" or "for Fast"). The easiest way to set it is the KalliFunghi Sync page (see "Temperature offset on the page"). After a change, or after a mode change, the temperature, humidity and CO2 values pause for 2 to 6 min while the sensor applies the offset (longer for larger offsets): their tiles show "settling" and the plots get a short gap; light keeps being logged. Separately, after a switch between Eco and Fast the sensor takes about 10 min to reach its new temperature.

## Data and battery

**Data:** every reading goes to the SD card, into one folder per measurement in `/log/`, for example `/log/m004_2026-11-03/` for run 4, started on 3 Nov 2026. Inside is one file per day, for example `2026-11-03.csv`; open it in Excel or any spreadsheet. Times are in UTC (local time minus 1 h in winter, minus 2 h in summer). Readings from before the first sync are in `unsynced.csv` in the same folder. `run.txt` lists the run's start, the calibration state and offset at the start, and each calibration. Files directly in `/log/` with a date name come from older firmware.

| Column | Meaning |
| --- | --- |
| utc_iso | Date and time of the reading (UTC) |
| co2_ppm | CO2 in ppm |
| temp_c | Temperature in °C |
| rh_pct | Relative humidity in % |
| lux | Light in lux |
| mode | ultra, eco or fast |
| clock | ntp = clock was synced, unsynced = not yet |

An empty field means that sensor was not connected at that moment.

**Download over Bluetooth:** connect the KalliFunghi Sync page (see "Syncing the clock"). The file list shows each measurement with its day files, plus `error.log` and `sync.csv`. **Download** saves one file, **Download all new** fetches every file that is new or has grown since the last download in this browser; only the new part is transferred, and an interrupted download continues where it stopped. Files land in the browser's normal Downloads folder, named after the measurement and the file, for example `m004_2026-11-03_2026-11-05.csv`. On a PC you can choose a folder once (**Save to folder…**); the files then go into one subfolder per measurement. A day of Eco data is about 150 KB.

**Clear SD card** (on the page, under Files): deletes all measurements on the SD card, including the running one, plus old day files from older firmware. `error.log`, `sync.csv` and the settings file stay. Before anything is deleted the page warns you if files on the card are not yet downloaded into this browser and offers **Download all new first**; then type `delete` and press **Delete on the card**. The device saves its latest readings first, keeps measuring while it deletes, then starts again with measurement 1 and notes the deletion in `error.log`. Copies already downloaded into the browser stay, listed as "before the SD clear of …".

**Help on the page:** the **Help** button at the top explains connecting, the sampling modes, downloads, the temperature offset and its pause, CO2 calibration, Clear SD card and the battery in short.

**Temperature offset on the page:** when connected, the **Temperature offset** box shows both offsets (Eco and Fast) and which one is in use. Type a value (0 to 10 °C, 0.1 steps) and press **Save**. To calibrate instead, place a trusted thermometer right next to the sensor for at least 30 min in the mode you want to calibrate (keep the device on USB, or tick Fast samples, for Fast), type the thermometer's reading and press **Calibrate**. The device compares it with its own readings of the last 3 min and corrects the offset of the mode running now. The line above the button shows whether the readings are stable. The device refuses, and the page says why, when the readings are not steady (more than 0.3 °C apart), when the sensor restarted or the mode changed in the last 2 to 3 min, in Ultra-Eco, or when the result would be outside 0 to 10 °C. The page shows the old and the new offset; the new one shows in the readings after 2 to 6 min.

The page keeps the downloaded data in the browser, so the **Charts** (CO2, temperature, humidity, light per measurement, with 1 h to whole-run ranges, zoom and values on hover) also work later without the device and without internet. **Export CSV** saves a whole measurement as one file. **Clear cache** deletes the copy in the browser, not the files on the device.

**Copy from the SD card:** switch the device off first, then take out the SD card. Readings are written every 5 min, so the last few minutes before switching off may be missing.

**Battery:** charge with any USB-C charger. When the battery is nearly empty, the device saves its data, shows "Battery low" with the time of the last update and switches off. Charge it, then press the side button to start again.

## Troubleshooting

| Symptom | What to do |
| --- | --- |
| KalliFunghi not in the page's device list | Tap **Sync** on the device first; Bluetooth stays on for 2 min. Turn on Bluetooth on the phone or PC; on Android, location may need to be on for Bluetooth scanning. Below about 3.6 V the device stays invisible: charge it. |
| Page says "Bluetooth can't be used here" | Follow the reason shown there; usually: use Chrome or Edge, open the page in Chrome instead of an app preview, or use the https address or `localhost` (see "Opening the page"). |
| Charts empty after opening the page another way | The downloaded data belongs to the address or file location it was downloaded in. Use the same way each time, or download again. |
| "! Clock" in the sidebar | Sync the clock. |
| "no sensor" in a plot | Check the cable in Port A, then switch the device off and on. |
| "! SD" in the sidebar | SD card missing, full or damaged. The device keeps measuring and saves again once a working card is in. |
| "Cal due" in the sidebar | CO2 calibration is due, see Settings. |
| CO2 reads far too high or low | Calibrate outdoors (see Settings). |
| Temperature reads high | Set the temperature offset of the mode in use (see Settings), or calibrate it on the page. |
| Temperature jumps after a mode change | Normal: Fast warms the sensor more than Eco, and it takes several minutes to reach the new temperature. Each mode has its own offset. |
| Page: "Not changed: readings not stable" | Wait until the temperature is steady (no door opening, no hand near the sensor) and try again. |
| No plug symbol on USB | Normal for up to 10 min after plugging in. |
| Faint ghost images on screen | Switch the device off and on; it cleans the screen at every start. |
| Screen does not react | Wait until the screen has finished changing, then tap again. |
