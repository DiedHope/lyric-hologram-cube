# Lyric Hologram Cube

A tiny desk display that shows the lyrics of the song you are playing, line by line, floating inside a glass cube.

> **Status: first firmware, not yet tested on a real board.** It compiles and passes simulated tests. You can already [try the preview](#try-it-without-hardware) on your computer.

![Finished cube showing a lyric line](docs/images/01-finished.jpg)

## What it does

- Follows whatever plays on your Spotify account, on any device
- Shows time-synced lyrics from [LRCLIB](https://lrclib.net), up to 3 rows of 12 characters
- Makes words brighter as they are sung, if LRCLIB has word timings
- Preloads the next song, so lyrics are ready from the first second
- Adds small pixel animations that match the words
- Has more channels: snow, rain on a window, starflight, a clock, and turning planets and the moon made of characters
- Works as a hologram in the glass cube or as a normal display
- Gets new versions over Wi-Fi
- Runs on its own: no PC or server needs to stay on

| LRCLIB has | The cube shows |
| --- | --- |
| Word timings | Lyrics, words light up as they are sung |
| Line timings only | Lyrics at full brightness |
| Lyrics without timing | ♪ |
| No lyrics, or an instrumental | ♪ ♪ ♪ |

![The animated pictures](docs/images/pictures.gif)

## Channels

![Snow, rain, starflight and clock](docs/images/channels.gif) ![Planets made of characters](docs/images/planets.gif)

Switch like on a TV:

- **Phone:** open `http://lyric-cube.local` and tap a channel. Tip: add this page to your home screen.
- **Tap the cube** once for the next channel. Set how firm the tap must be on the setup page.
- **BOOT button:** one short press for the next channel.

The cube remembers your channel. If you like, it switches to the lyrics by itself while music is playing. You can also set a time after which the display turns off. A tap wakes it up again.

## Try it without hardware

The preview script shows in your terminal what the cube will show. It needs Python 3.8 or newer, no extra packages, and a Spotify Premium account.

1. [Create your own Spotify app](#2-create-your-own-spotify-app).
2. Run `python3 tools/lyrics_preview.py` (on Windows: `python tools\lyrics_preview.py`).
3. Enter your Client ID and Client Secret, then confirm the login in your browser.
4. Play a song. Stop with Ctrl+C.

The script saves your login data in `tools/secrets.h`. This file is listed in `.gitignore`. **Never share or upload it.** Settings such as the timing offset are at the top of the script.

## What you need

| Part | Notes |
| --- | --- |
| [Waveshare ESP32-S3-LCD-1.3](https://www.waveshare.com/esp32-s3-lcd-1.3.htm) | The version **with case and prism cube** needs no soldering |
| 25 mm beam splitter cube, 50/50 | Only if your board came without one |
| USB-C **data** cable | Charge-only cables will not work for flashing |
| Spotify Premium | Your own account |
| 2.4 GHz Wi-Fi | The board does not support 5 GHz |

![All parts laid out](docs/images/02-parts.jpg)

## Setup

### 1. Flash the firmware

1. Open the web installer in Chrome or Edge on a computer: `https://diedhope.github.io/lyric-hologram-cube`
2. Choose your board, plug it in and click **Install firmware**.

Want to build it yourself? See [Build the firmware](#build-the-firmware).

![Web installer](docs/images/03-flash.jpg)

### 2. Create your own Spotify app

This is a free entry in your Spotify account. Nothing has to run on your network.

1. Log in at the [Spotify Developer Dashboard](https://developer.spotify.com/dashboard) and choose **Create app**.
2. Pick any name and select **Web API**.
3. Add exactly this redirect URI: `http://127.0.0.1:8000/callback`
4. Save, then keep the **Client ID** and **Client Secret** ready.

![Spotify app settings](docs/images/04-spotify-app.jpg)

### 3. Connect the cube

1. The cube shows a QR code. It is mirrored, so look at it through the glass cube. Scan it with your phone, or join the Wi-Fi `Lyric-Cube-Setup` with the password on the display.
2. The setup page opens by itself. If not, open `http://192.168.4.1`. Enter your home Wi-Fi, choose how you look at the display and save.
3. The cube restarts and shows its address. Connect your phone to your home Wi-Fi and open `http://lyric-cube.local` or the address with numbers.
4. Enter your Client ID and Client Secret and save.
5. Tap **Log in with Spotify** and confirm.
6. Your browser now shows a page that cannot be loaded. **This is expected.** Copy the full address from the address bar, paste it into the setup page and tap **Finish login**.

![Setup page](docs/images/05-setup-page.jpg)

### 4. Place the cube

1. Peel the protective film off the display and wipe both surfaces.
2. Put the cube on the display and turn it until the text is readable from the front.
3. Fix it with a little clear UV glue on the edges only. Avoid super glue, it can fog the glass.

![Placing the cube](docs/images/06-assembly.jpg)

Play a song. The lyrics should appear within a few seconds.

## Updates over Wi-Fi

You need the cable only once. The cube looks for a new version on GitHub once a day. Open the setup page and tap **Install now** in the section "Update". It takes one to two minutes, and your settings are kept.

If you like, the cube installs new versions by itself after 10 minutes without music. This is switched off at first. If a new version crashes at the start, the cube is meant to go back to the old one.

## Every 6 months: log in again

Spotify logins expire six months after you sign in. Open the setup page and repeat steps 5 and 6 of "Connect the cube".

## Troubleshooting

| Problem | What to do |
| --- | --- |
| Only notes, no lyrics | LRCLIB has no synced lyrics for this song. You can [add them](https://lrclib.net). |
| Error 403 | The account that owns the Spotify app needs Premium. After a plan change this can take a few hours. |
| Lyrics are early or late in every song | Adjust the offset on the setup page, or `OFFSET_MS` in the preview script |
| Lyrics are early or late in one song | The timing on LRCLIB is probably inaccurate or made for another version. |
| Text is mirrored | Choose "Hologram" or "Normal display" on the setup page |
| Text is upside down or sideways | Change "Turn the picture" on the setup page |
| An update fails | The old version keeps running. Try again after 10 minutes, or use the web installer. |
| Tapping does nothing, or the channel changes by itself | Change the tap sensitivity on the setup page |
| New router or wrong Wi-Fi | Hold the BOOT button for 5 seconds. The setup Wi-Fi opens again. |
| Computer does not find the board | Try another USB-C cable. On Linux, your user needs access to the serial port. |

## Build the firmware

Use the Arduino IDE with the board package **esp32 by Espressif, version 2.0.17** and the libraries **LovyanGFX 1.2.7** and **ArduinoJson 7.4.2**. Open `firmware/LyricHologramCube/LyricHologramCube.ino` and set in the Tools menu:

| Setting | Value |
| --- | --- |
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | **Disabled** (the backlight uses a USB pin) |
| Flash Mode | DIO 80MHz |
| Flash Size | 16MB |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| PSRAM | OPI PSRAM |

If a `secrets.h` from the preview script lies next to the sketch, its login data is built in. **Never share a firmware file that was built this way.**

**Other boards:** All settings of a board are in `boards.h`. The picture fits itself to the size of the display, in portrait and landscape. Only the board in the table above is supported so far.

**Publish an update:** Raise the version in `config.h`, build, copy the firmware file to `docs/firmware/lyric-cube.bin` and run `python3 tools/make_release.py`. Then upload everything. In your own fork, change `UPDATE_FOLDER` in `config.h` first. Whoever can write to that repository decides what the cubes install.

The channels are in `channels.cpp`. Change the pictures in `tools/make_icons.py` and their words in `keywords.h`.

## Privacy and security

- Your login data is stored only on your own cube.
- Never post your Client Secret, your login token or a `secrets.h` file, for example in an issue or screenshot.
- Everyone in your home network can open the setup page. Do not expose it to the internet.

## Good to know

This is a hobby project for personal, non-commercial use. It is not affiliated with or endorsed by Spotify, LRCLIB or Waveshare. No lyrics are included in this repository.

The cube connects to Spotify, LRCLIB, a time server and GitHub (for updates).

The coast lines of the earth come from Natural Earth (public domain). The lyrics font is Permanent Marker by Font Diner (Apache License 2.0). The firmware uses LovyanGFX, ArduinoJson, the Arduino core for ESP32 and, for the web installer, ESP Web Tools.

Inspired by the [ESP32 hologram display](https://www.youtube.com/watch?v=Q6i05RDy6xQ) by Raspduino Uno.
