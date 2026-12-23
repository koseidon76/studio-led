# How Studio LED works

Studio LED Link passes both audio channels directly through and sends 4,096 samples per channel about every 50 ms to UDP port 41365 on 127.0.0.1. The tap is at the device position, before the Main fader. Python applies a Hann window, computes a real FFT for each channel and averages the power spectra. Opposite-phase stereo signals therefore remain visible. Bands are spaced logarithmically from 25 Hz to 19.6 kHz. At 48 kHz the bin spacing is about 11.7 Hz, so neighboring low bands can share bins. Peak markers hold for half a second and then fall.

ActionVU sends only two meter values on local UDP port 41364. The app streams PNG frames over BLE and keeps one connection when switching views. Audio stays on the PC. The local UDP streams are unencrypted and intended for a trusted workstation. The app does not save audio.

## Development and credits

Run `.venv\Scripts\python.exe -m unittest -v` for offline FFT, packet, standby and hold tests. Run `python build_device.py` from the project root to regenerate the included Max for Live device. The device source is in [build_device.py](build_device.py).

Thanks to [WowkDigital's ACT1033_LED protocol notes](https://github.com/WowkDigital/ACT1033_LED/blob/647399e98f747b4888d54ee2879634de99049818/docs/PROTOCOL.md) and [Pupariaa's BK-Light project](https://github.com/Pupariaa/Bk-Light-AppBypass) for documenting this family of displays. This is an independent community project with no manufacturer endorsement.

## Setup details

- **No panel** — close other controllers, disconnect Android and power-cycle the sign. Check that the adapter supports BLE. The desktop preview works without a panel.
- **Several panels nearby** — after first launch, run `.venv\Scripts\python.exe studio.py --scan` from the project directory in Command Prompt. Use `set STUDIO_LED_ADDRESS=YOUR_PANEL_ADDRESS` and run `Start.cmd` in the same window. With one matching panel the app connects automatically.
- **Blank spectrum** — check the device is enabled on Main, audio is playing and you selected keys 2–4. A new Live set needs its own instance of the device.
- **Blank Meter12** — check ActionVU is selected and restart Live after installation. The script depends on Live's internal control surface framework and may need updates with future versions.
- **Blue indicator after exit** — some firmware stays in transfer mode. Power-cycle the panel.
- **Reporting a bug** — include the panel model, Live version and symptom. Remove Bluetooth addresses and local file paths from any log excerpts.

Meter12 uses Live's normalized, smoothed Main meter values. The green-to-yellow transition at 0.765 was estimated near −12 dBFS using a repeating kick on the original setup. It can miss short transients. For critical mixing decisions, check a calibrated peak meter in Live. To adjust the transition, put a number between 0 and 1 in `threshold.txt` next to studio.py and restart the app.
