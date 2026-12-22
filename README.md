# Studio LED for Ableton Live

Turn a 64 × 16 Bluetooth sign into a desktop spectrum analyzer and stereo level meter. A small Windows app sends each frame to the panel while Ableton Live keeps using your existing audio interface and ASIO driver.

![Spectrum16, Vintage Amber and Vintage Ice rendered from test tones](preview.png)

The three spectrum views above come from the renderer using synthetic tones. The physical display has 1,024 RGB LEDs.

## Which panel?

The prototype uses a **B.K.Light ACT1033** from Action with an advertised Bluetooth name starting with `LED_BLE_`. The USB cable supplies power. The computer sends the graphics over Bluetooth Low Energy.

- [Action product page, item 3226274, Briloner LED display](https://www.action.com/nl-nl/p/3226274/briloner-led-berichtenbord/) · [French listing](https://www.action.com/fr-fr/p/3226274/panneau-pixels-led-bk-light/)
- Check the model, resolution and BLE name on your unit. Retail listings and firmware revisions can vary. Other sizes and protocols are untested.

The original setup ran on Windows with Live 12 Suite, Max for Live, an M-Audio M-Track Solo and an Intel Bluetooth adapter. The panel acknowledged about 7–8 frames per second in that setup. Your connection may differ.

## Quick start on Windows

1. Download the [project ZIP](https://github.com/koseidon76/studio-led/archive/refs/heads/main.zip) and extract it to a writable folder. Keep the files together.
2. Install [64-bit Python](https://www.python.org/downloads/windows/) with Tk and add Python to PATH. Use Python 3.11 or newer. Check that `python --version` works.
3. Power the sign, enable Bluetooth on the PC and disconnect the phone app. Close any standalone Meter12 process. No Windows pairing step is normally needed.
4. In Live, drag **Studio LED Link.amxd** onto the **Main** track after the effects you want to measure. This requires Max for Live. Keep one instance per set. Save the set if you want to keep it there.
5. Double-click **Start.cmd**. The first launch creates a local virtual environment and downloads the dependencies from PyPI. Leave the console open and start playback. Spectrum16 is the default.
6. For the separate stereo Meter12 view, follow the ActionVU steps below. The spectrum works without ActionVU.

### Enable Meter12

Copy the entire [ActionVU folder](ableton/ActionVU) into `User Library\Remote Scripts\` in your Ableton library. Create the Remote Scripts folder if necessary. Restart Live and select **ActionVU** under Settings → Link, Tempo & MIDI → Control Surface. Leave Input and Output set to None.

Meter12 uses Live's normalized, smoothed Main meter values. The green-to-yellow transition at 0.765 was estimated near −12 dBFS using a repeating kick on the original setup. It can miss short transients. For critical mixing decisions, check a calibrated peak meter in Live. To adjust the transition, put a number between 0 and 1 in `threshold.txt` next to studio.py and restart the app.

## Controls

Click a button or use the number keys with the Studio LED window focused.

| Key | View | What you see |
| --- | --- | --- |
| 1 | Meter12 | Stereo bars with a yellow threshold and 300 ms hold |
| 2 | Spectrum16 | 16 green, yellow and red bands |
| 3 | Vintage Amber | 32 narrow amber bands |
| 4 | Vintage Ice | 16 cyan bands with pale peak markers |
| 5 | Standby | Black screen with Bluetooth still connected |

LED brightness scales the RGB values in software. Spectrum gain adjusts the visualization only. Neither control changes the sound. The app remembers the last view and settings in `studio.json`.

## Signal path

Studio LED Link passes both audio channels directly through and sends 4,096 samples per channel about every 50 ms to UDP port 41365 on 127.0.0.1. The tap is at the device position, before the Main fader. Python applies a Hann window, computes a real FFT for each channel and averages the power spectra. Opposite-phase stereo signals therefore remain visible. Bands are spaced logarithmically from 25 Hz to 19.6 kHz. At 48 kHz the bin spacing is about 11.7 Hz, so neighboring low bands can share bins. Peak markers hold for half a second and then fall.

ActionVU sends only two meter values on local UDP port 41364. The app streams PNG frames over BLE and keeps one connection when switching views. Audio stays on the PC. The local UDP streams are unencrypted and intended for a trusted workstation. The app does not save audio.

## Troubleshooting

- **No panel** — close other controllers, disconnect Android and power-cycle the sign. Check that the adapter supports BLE. The desktop preview works without a panel.
- **Several panels nearby** — after first launch, run `.venv\Scripts\python.exe studio.py --scan` from the project directory in Command Prompt. Use `set STUDIO_LED_ADDRESS=YOUR_PANEL_ADDRESS` and run `Start.cmd` in the same window. With one matching panel the app connects automatically.
- **Blank spectrum** — check the device is enabled on Main, audio is playing and you selected keys 2–4. A new Live set needs its own instance of the device.
- **Blank Meter12** — check ActionVU is selected and restart Live after installation. The script depends on Live's internal control surface framework and may need updates with future versions.
- **Blue indicator after exit** — some firmware stays in transfer mode. Power-cycle the panel.
- **Reporting a bug** — include the panel model, Live version and symptom. Remove Bluetooth addresses and local file paths from any log excerpts.

## Development and credits

Run `.venv\Scripts\python.exe -m unittest -v` for offline FFT, packet, standby and hold tests. Run `python build_device.py` from the project root to regenerate the included Max for Live device. The device source is in [build_device.py](build_device.py).

Thanks to [WowkDigital's ACT1033_LED protocol notes](https://github.com/WowkDigital/ACT1033_LED/blob/647399e98f747b4888d54ee2879634de99049818/docs/PROTOCOL.md) and [Pupariaa's BK-Light project](https://github.com/Pupariaa/Bk-Light-AppBypass) for documenting this family of displays. This is an independent community project with no manufacturer endorsement.
