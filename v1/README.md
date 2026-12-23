# Studio LED for Ableton Live

> This is the first version, kept for reference. [the current Studio LED](../README.md) needs no Python, Max for Live or ActionVU.

Show your music on a 64 × 16 LED panel. Watch the volume of the left and right channels, or see the bass, mids and treble move with the music.

![Three spectrum views made with test tones](preview.png)

## Do I need Live Suite?

**No.** The spectrum views need Max for Live. Meter12 uses a separate script called ActionVU.

| Live edition | Meter12 | Spectrum16, Amber and Ice |
| --- | --- | --- |
| Live 12 Suite | Tested | Tested |
| Standard with Max for Live | Untested | Untested |
| Standard without Max for Live | Untested | Unavailable |
| Intro or Lite | Untested | Unavailable |

We tested this project on Windows with Live 12 Suite. Other editions may work where marked **Untested**. [Ableton includes Max for Live with Suite and sells it separately for Standard.](https://help.ableton.com/hc/en-us/articles/206407124-Buying-Max-for-Live)

## What you need

- A Windows PC with Bluetooth Low Energy.
- A B.K.Light ACT1033 panel with 64 × 16 LEDs. Look for Action item **3226274** on [Action Netherlands](https://www.action.com/nl-nl/p/3226274/briloner-led-berichtenbord/) or [Action France](https://www.action.com/fr-fr/p/3226274/panneau-pixels-led-bk-light/). Check the model before buying.
- [Python for Windows](https://www.python.org/downloads/windows/) version 3.11 or newer. Include Tk and select **Add Python to PATH** during setup.

USB powers the panel. Bluetooth sends the pictures. Keep your usual audio interface and driver.

## First setup

1. [Download Studio LED](https://github.com/koseidon76/studio-led/archive/refs/heads/main.zip). Right-click the ZIP file and choose **Extract All**.
2. Plug in the panel. Disconnect the phone app and turn on Bluetooth on your PC.
3. Choose one or both options below.

### To see bass, mids and treble

Open your Live set. Drag **Studio LED Link.amxd** from the extracted folder to the end of the **Main** track. Use one copy per set. Save the set so the device is there next time.

### To see left and right volume

1. Open the **ableton** folder inside the download.
2. Copy the whole **ActionVU** folder into **User Library → Remote Scripts**. Create the Remote Scripts folder if needed.
3. Restart Live. Open **Settings → Link, Tempo & MIDI**.
4. Under **Control Surface**, choose **ActionVU**. Leave Input and Output set to **None**.

## Start the display

Double-click **Start.cmd** in the extracted folder. The first run downloads the software it needs. Keep the console window open and play music in Live.

Click a button or press a number while the Studio LED window is active.

| Key | View | What you see |
| --- | --- | --- |
| 1 | Meter12 | Two green volume bars. Yellow starts around −12 dBFS. |
| 2 | Spectrum16 | 16 green, yellow and red bars |
| 3 | Vintage Amber | 32 amber bars |
| 4 | Vintage Ice | 16 blue bars with white peaks |
| 5 | Standby | The screen goes dark and Bluetooth stays connected. |

**Meter12 is an estimate.** It can miss short peaks. Use Live’s own meter to check exact levels.

**LED brightness** changes the light. **Spectrum gain** changes the height of the bars. Neither changes the sound.

## Need help?

- **No connection?** Close the phone app and any other copy of Meter12 or Studio LED. Unplug the panel and plug it back in.
- **No spectrum?** Check that Studio LED Link is on Main in the current set. Press 2 in Studio LED.
- **No volume bars?** Select ActionVU in Live and press 1 in Studio LED.
- **More than one panel nearby?** Turn off the other panels or [choose a panel by address](TECHNICAL.md).

[Technical details, tests and credits](TECHNICAL.md) · [Report a problem](https://github.com/koseidon76/studio-led/issues)

## Can I change or share Studio LED?

Yes. You can use it, change it and share it for free. Keep the [license](../LICENSE) and copyright notice, mark your changes and share modified versions under the same terms.

**You cannot sell Studio LED or a modified version**, including in a paid bundle or subscription. You can still use it for paid studio work and sell your music.
