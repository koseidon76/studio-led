# Studio LED

**See your AI and your mix on a 64 × 16 LED panel.** A free **VST3 plugin** and **Windows app**, with a [Mac beta](#mac-beta).

**In 5 languages:** English, Italiano, Español, Français, Deutsch.

[**Download**](https://github.com/koseidon76/studio-led/releases) · [**Guide**](#guide) · [**☕ Buy me a coffee**](https://buymeacoffee.com/johnconsalvo)

## New: see what your AI is doing

![Claude working, waiting for you, with tasks in the background, and done](ai.gif)

Look up from the screen and know if **Claude Code** is working, needs you, or has finished, how full the chat is and how much of your plan is left. **Codex** is supported too, new and little tried. Regular Claude and ChatGPT chats are not supported.

1. [Download](https://github.com/koseidon76/studio-led/releases) Studio LED and keep **StudioLEDMcp** in a folder that stays where it is.
2. In the settings of Studio LED, press **Connect** under *Claude Code*.
3. Choose **AI Status** in the list of views and send Claude a message.

No tokens are used, and your questions and answers are never sent. [Full guide to the AI views](#see-what-your-ai-is-doing)

## New: see how your 3D print is going

![A print being prepared, printing, paused and done](printer.gif)

Percent, time left, temperatures and the name of the project, from an **Anycubic Kobra X** on your home network. **The printer must be in LAN mode.** The app stays near the clock of Windows, so the panel keeps working with the window closed. [How to set it up](#see-your-3d-printer)

## See your mix

Balance, stereo, loudness, spectrum and a dancing crowd, from your DAW or from anything playing on your PC.

![The views in motion](preview.gif)

The plugin and the app talk to the panel over Bluetooth by themselves. No Python, no Max for Live, no extra scripts. Without a panel you can still use the LED display on screen.

**Free. The source code is here: you can change it and share it. You cannot sell it.** See [License](#license).

Studio LED is a free project made for fun. You use it at your own risk: [good to know](#use-at-your-own-risk).

## Guide

- **Start:** [Use at your own risk](#use-at-your-own-risk) · [What you need](#what-you-need) · [Install](#install) · [Mac beta](#mac-beta) · [Languages](#languages)
- **Views:** [All the views](#views) · [Balance](#reading-balance) · [Levels and LUFS](#reading-levels-and-lufs) · [Stereo](#reading-stereo) · [Correlator](#reading-the-correlator) · [VU Meter](#reading-the-vu-meter)
- **More:** [Learn your own target](#learn-your-own-target) · [Presets](#presets) · [Care for the LEDs](#care-for-the-leds)
- **AI:** [See what your AI is doing](#see-what-your-ai-is-doing) · [Let an AI control the panel](#use-it-with-an-ai)
- **3D printer:** [Set it up](#see-your-3d-printer) · [Compatible printers](#compatible-printers)

## Views

| View | What it shows |
| --- | --- |
| **Balance** | Low, low-mid, high-mid and high against the target of a genre |
| **Levels** | Highest peak and dynamics as digits |
| **LUFS** | Loudness as one large number |
| **Meter L/R** | Peak level in dBFS. Yellow from −12, red from −3 |
| **Spectrum** | Green, yellow and red bars |
| **Vintage Amber** | Fine amber bars |
| **Vintage Ice** | Blue bars with white peaks |
| **Stereo** | A cloud that shows width and phase, with the correlation of everything and of the lows |
| **Correlator** | From −1 to +1, for everything and for the lows |
| **VU Meter** | Two needles, left and right |
| **On Air** | A red sign: On Air, Recording or Do Not Disturb |
| **Clock** | Time, day and date |
| **Timer** | How long you have been working |
| **Countdown** | Minutes, or until a time like 21:30. It flashes at the end |
| **Weather** | Now, the next six hours or six days, animated |
| **Printer** | How a 3D print is going. Windows app only |
| **Dancers** | Five people dancing on the beat |
| **Crowd** | A crowd with its fists in the air |
| **Metal** | Long hair, heads going up and down |
| **DJ** | A DJ behind the console, one arm up when the track is full |
| **Console** | Two players and a mixer from above. The wheels turn once every four beats |
| **Animation** | A beating heart, or whatever you let an AI draw |
| **Stage lights** | Moving spotlights that change every four beats |
| **Text** | Your own words, still or scrolling, in one colour or as a rainbow |
| **Hologram** | A glowing dancer for a panel standing upright on its short side |

Spectrums and moving views can also be shown in one colour, and the moving ones at half or double speed.

Press **Split** to put two views side by side, for example Balance and Meter.

The moving views follow the kick. In a DAW they also use its tempo and position. In a break without a kick they calm down.

**Clip alert** turns the dark LEDs of the mix views red when something goes above 0 dBFS. In the plugin, **Show On Air** puts the sign on the panel while you record, if your DAW reports it. Both are in the settings.

### Reading Levels and LUFS

- **PEAK**: the highest peak since the last reset, in dBFS. Yellow above −1, red above 0.
- **DYN**: peak minus average level over the last three seconds. A small number means a dense, compressed sound.
- **LUFS**: over the last three seconds or the whole track, following ITU-R BS.1770 and EBU R 128.

### Reading Stereo

- **Yellow line in the centre**: mono. A narrow cloud around it is almost mono.
- **Dotted diagonals**: a sound only on the left or only on the right.
- **Cloud low and wide, below the diagonals**: out of phase. That part gets weaker in mono.
- **Bars on the right**: correlation, first of everything, then below 200 Hz. The white line is 0, the top is +1. Green holds in mono, red cancels.

### Reading the Correlator

The thick cursor is the average. The **yellow mark** is the worst moment: phase can fail for an instant only, so it stays for three seconds. When it goes below zero, ALL or LOW turns red. The window shows the lowest value since the last reset.

### Reading the VU Meter

The needles show the average level, not the peaks. The arc lights up as far as the needle, the yellow mark is its highest point in the last two seconds and the red lamp means above 0 VU. Choose which level is 0 VU, from −18 to −4 dBFS: −18 suits a mix with headroom and is the default of the plugin, −8 suits finished loud music and is the default of the app.

### Reading Balance

The green area is the target. The line is your music, and each LED is half a dB.

- **White line**: inside the target.
- **Red line**: too much of that band.
- **Blue line**: too little of that band.
- **Blinking line**: more than 4 dB away.

Volume does not matter, only the relation between the bands. The bands meet at 250 Hz, 2 kHz and 8 kHz.

Genres: House, Tech House, Techno, EDM, Drum & Bass, Dubstep, Hard Techno, Schranz, Hip Hop, Trap, Pop, Rock, Metal, Lo-Fi.

> The built-in targets are **provisional estimates**. Use them as a hint, not as a rule.

### Learn your own target

Drop one or more finished tracks (WAV, AIFF, FLAC or MP3) or a folder on the window, or press **Learn** and let it listen. Studio LED leaves out intros and breaks without low end, averages the rest and saves the result. While it listens, the panel shows the time: from 20 seconds it can finish, after three minutes it is at its best.

Your target takes the place of the estimate with the same name. Learn again to **add** more tracks to it or to **replace** it. With three or more tracks the green area is as wide as they differ, with fewer as wide as the music moves.

Your tracks stay on your PC. Only their averages are saved.

## Presets

**Presets** holds the ones that come with Studio LED, yours and those made by an AI. Choose one to show it, or **Save what you see** to keep your own. If you change a built-in one and save it, you get a copy. A preset can be saved as a file to share.

**Delete** is in the same menu, with **Undo** for a few seconds. A project keeps what it needs, so it still works after you delete a preset.

## Use it with an AI

Claude, or any other AI program that supports MCP, can change the view, colours, text and timers, look at the panel, save presets, make Balance targets and **draw its own animations**. For example: *"Draw a rocket that takes off on every fourth kick and save it."* The animation then plays without the AI.

It controls the panel only, never your sound. It cannot delete anything and cannot change your presets: its own are saved apart, 100 at most.

1. Keep **StudioLEDMcp.exe** in a folder that stays where it is.
2. Add it to your AI program. In Claude Code: `claude mcp add studio-led -- "C:\path\StudioLEDMcp.exe"`. In Claude Desktop and most others, in the MCP settings file:

```json
{ "mcpServers": { "studio-led": { "command": "C:\\path\\StudioLEDMcp.exe" } } }
```

3. Open Studio LED, plugin or app, and ask.

The connection works only inside your PC. To close it, turn off **AI control** in the settings.

## See what your AI is doing

Four views, under **AI** in the list. Each also works in half of the panel, next to the music:

- **AI Status:** how long it has been working, **YOUR TURN** when it waits for you, **PENDING** when it has answered but something still runs in the background, with the number of tasks, **DONE**, **ERROR**, or **LIMIT** with the time it starts again.
- **AI Chat:** a speech bubble that fills up like the chat. 100% is where Claude Code sums it up to make room. Yellow from 70%, red from 90%.
- **AI Cache:** an hourglass with the minutes left before the prompt cache expires. An estimate, counted from the last answer.
- **AI Usage:** the 5 hour and 7 day limits of your plan. In the terminal they come from the status line. In the desktop app Studio LED asks Claude Code with its own `/usage` command, at most every 5 minutes and only while you use it. This costs no tokens.

It works with **Claude Code**, in the terminal and in the desktop app. Keep **StudioLEDMcp** in a folder that stays where it is, then press **Connect** under *Claude Code* in the settings. Studio LED adds its lines to `~/.claude/settings.json`, keeps a copy of the file as it was and leaves your own hooks alone. **Disconnect** takes them out again.

**Codex** works too, with its own **Connect** button. Codex then asks you to allow the new hooks: open `/hooks` in Codex and trust them, otherwise it does not call Studio LED. Codex tells its state only, so AI Chat and AI Cache show `--` while it works, and AI Usage always belongs to Claude. New, and not tried in everyday work yet: please tell us how it goes.

Other programs, and chats in the browser, do not tell Studio LED anything.

Turn on **AI alerts** to see YOUR TURN, DONE and CHAT FULL over any other view. They never cover a recording.

**Several chats?** The panel follows the one you write to:

| What you do | What the panel shows |
| --- | --- |
| Open another chat without writing | Still the chat of before: looking at a chat sends nothing |
| Write in the other chat | Its state, how full it is and its cache |
| Start a new chat | `--` in AI Chat until the first answer |
| Two chats work together | The one that did something last, so it can change |
| One of them waits for you | That one comes first: YOUR TURN |
| One is done while the other works | DONE for a few seconds, then the one still working |

AI Usage is the same for all chats: the limits belong to your account.

**Only `--` on the panel?** Studio LED knows nothing until Claude does something. Right after **Connect**, send Claude a message. From then on it remembers the last numbers, also when you close it.

Only the state, the name of the folder and a few numbers reach Studio LED, and they never leave your computer. The last ones are kept in `~/.claude`, in two small files that **Disconnect** deletes. Your questions and the answers are not sent, and no tokens are used.

## See your 3D printer

In the **Windows app**, not in the plugin and not on the Mac yet.

**The printer must be in LAN mode, or Studio LED cannot read it.** Normally the printer talks to the Anycubic cloud on the internet. In LAN mode it talks directly to the devices in your home, and that is how Studio LED reads it.

- **What you lose:** while LAN mode is on, the Anycubic phone app does not reach the printer.
- **How to go back:** turn LAN mode off on the printer. The phone app works again, and the Printer view stops.
- **When to change it:** only while the printer is not printing.

1. On the screen of the printer, open the network settings and turn on **LAN mode**. Leave it on.
2. The PC and the printer must be on the same home network. Read the IP address of the printer on its screen.
3. In Studio LED choose the **Printer** view, type the address and press **Show printer**.

| The panel shows | When |
| --- | --- |
| Percent and time left, then the temperatures, then the project name passing by | Printing, with a green bar below |
| **PREPARING** and the temperatures | Heating and levelling |
| **PAUSED** in yellow, **STOPPED** in orange, **ERROR** in red | It needs a look |
| **DONE** in light blue | The print is finished |
| **READY** | Nothing to print |
| **PRINTER** in grey | Not connected: the window says why |

Studio LED only **reads**: it cannot start, pause or change a print. It asks the printer directly, every ten seconds and only while the view is on the panel. Nothing goes to the internet. The address stays in the settings of your PC, never in a project or a preset.

If the panel stops finding the printer after some days, the router gave it another address. Type the new one, or reserve a fixed address for the printer in the router.

### Compatible printers

| Printer | State |
| --- | --- |
| **Anycubic Kobra X** | Tried by us during a real print: it works, with LAN mode on |
| **Anycubic Kobra S1** | Should work: another project confirms the same connection. Not tried by us |
| Anycubic Kobra 2 Pro, 2 Plus, 2 Max, 3, 3 Max, 4, S1 Max | May work: they seem to use the same connection. Not tried |
| Bambu Lab, Prusa, Creality, Klipper and other brands | Not yet |

Do you have one of these? [Tell us how it goes](https://github.com/koseidon76/studio-led/issues), also when it works. Leave addresses and serial numbers out of it.

## Care for the LEDs

Studio LED limits the total light, dims a picture that has not changed for ten minutes and turns the music views off after half an hour of silence. They come back with the sound. The whole panel never flashes more than three times a second. An AI cannot go above your brightness.

## Use at your own risk

Studio LED is a free hobby project, made for fun. It comes as is, without any warranty, and you choose to use it at your own risk.

As far as the law allows, the author is not responsible for anything that comes from using it, or from not being able to use it. This includes the panel, the 3D printer, the PC, other devices and programs, projects, data, lost time or money, wrong readings, misuse, and versions changed by others.

The numbers are a friendly help, not a professional measurement, and the Printer view does not replace checking your printer. Studio LED is not an official app of the makers of the panel or of the printer. The legal text is in the [license](LICENSE).

## What you need

- 64-bit Windows 10 or 11 with Bluetooth Low Energy. 
- Or a Mac with macOS 11 or later, Apple or Intel: see [Mac beta](#mac-beta).
- For the panel: a B.K.Light ACT1033 with 64 × 16 LEDs, sold as Action item **3226274** ([Netherlands](https://www.action.com/nl-nl/p/3226274/briloner-led-berichtenbord/), [France](https://www.action.com/fr-fr/p/3226274/panneau-pixels-led-bk-light/)). Check the model before buying.
- For the plugin: a DAW that loads VST3.

## Install

1. Download the ZIP from [Releases](https://github.com/koseidon76/studio-led/releases) and extract it.
2. Copy **Studio LED.vst3** to `C:\Program Files\Common Files\VST3`.
3. Keep **Studio LED.exe** wherever you like. It needs no installation.

Windows may warn you the first time, because the files are not signed.

## Mac beta

The Mac version is new and **has not been tried with a real panel yet**. If you have a Mac and the panel, please [tell us how it goes](https://github.com/koseidon76/studio-led/issues), also when it works.

1. Download the Mac ZIP from [Releases](https://github.com/koseidon76/studio-led/releases) and open it.
2. Copy **Studio LED.vst3** to `~/Library/Audio/Plug-Ins/VST3` and **Studio LED.app** to Applications.
3. The files are not signed with an Apple account, so macOS blocks them. If you trust them, open Terminal and run:

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Studio LED.vst3" /Applications/"Studio LED.app"
```

4. Allow Bluetooth when macOS asks.
5. For the AI views, move **StudioLEDMcp** to a folder where it can stay, for example `Documents/STUDIO LED`, and unblock it too:

```sh
xattr -d com.apple.quarantine ~/Documents/"STUDIO LED"/StudioLEDMcp
```

What is different from Windows:

- The app does not hear Spotify or other programs yet. For the music views, use the plugin in your DAW. Clock, weather, text and signs work in the app.
- The Printer view and the icon near the clock are not there yet.
- **No Bluetooth in this DAW** means that the DAW does not declare Bluetooth to macOS, so a plugin cannot use it there. Please report which DAW it is.
- The AI bridge is called **StudioLEDMcp**, without `.exe`.

## Use

**In your DAW:** put Studio LED last on the main track. Your sound passes through unchanged.

**With Spotify, YouTube or any player:** open the app. It listens to whatever your PC plays.

Then turn the panel on, close its phone app and press **Connect**. The first time, confirm that the panel it found is yours. From then on Studio LED connects only to that one, never to a neighbour's.

**Closing the window of the Windows app does not stop it.** It stays near the clock: click the icon to open it, right click and **Quit** to stop it. Windows may hide new icons behind the small arrow: drag it out to keep it in sight. If you prefer the old way, turn off **Keep running** in the settings.

## Weather

Choose the **Weather** view, type your city and press **Show weather**. If the name exists in several countries, add the country: `Milano, Italia`.

Studio LED uses the internet only for this, only after you type a city and only while the view is on. It sends the city and its position to [Open-Meteo.com](https://open-meteo.com/), nothing else. The city stays in the settings of your PC, never in a project. Temperatures are in °C.

## Languages

English, Italian, Spanish, French and German, under **Language** in the settings. To add or improve one, copy a file in `Languages`, name it with the code of the language, change the text on the right and build. The words %1 and %2 are filled in by Studio LED.

## Need help?

- **Panel not found:** close the phone app, then unplug the panel and plug it back in.
- **In use by another Studio LED:** the panel accepts one connection. Press Disconnect in the other plugin or app.
- **New or different panel:** Settings, then **Change panel**. The choice stays on your PC and is never saved in a project.
- **No sound in the app:** it follows the default Windows output. It cannot hear programs that use ASIO or exclusive mode. For a DAW, use the plugin.

[Report a problem](https://github.com/koseidon76/studio-led/issues), and leave Bluetooth addresses out of it.

## Build it yourself

**Windows:** install Visual Studio Build Tools with the C++ workload, then run `build.bat`. It downloads JUCE, builds the plugin and the app, and runs the tests.

**Mac:** install Xcode and CMake, then follow the commands in `.github/workflows/mac.yml`.

- `Source/Core.cpp`: analysis, genre targets and meters
- `Source/Beat.cpp`: finds the kick and the tempo
- `Source/Loudness.cpp`: peak, RMS, dynamics and LUFS
- `Source/Stereo.cpp`: stereo cloud, correlation and VU meter
- `Source/Studio.cpp`: numbers, signs, clock and timers
- `Source/Scenes.cpp`: dancers, crowd, metal, DJ, lights, console, text and hologram
- `Source/Learn.cpp`: targets from your own tracks
- `Source/Weather.cpp`: forecasts
- `Source/Printer.cpp`, `Source/KobraLink.cpp`: what the 3D printer is doing
- `Source/Presets.cpp`: presets and animations
- `Source/Remote.cpp`, `Source/AiLink.cpp`, `Tools/McpBridge.cpp`: control by an AI
- `Source/AiState.cpp`, `Source/AiViews.cpp`, `Source/ClaudeSetup.cpp`, `Tools/ClaudeNews.h`: what your AI is doing
- `Source/Guard.cpp`: care for the LEDs
- `Source/Language.cpp`, `Languages`: translations
- `Source/PanelLink.cpp`: Bluetooth
- `Source/Loopback.cpp`: PC audio
- `Source/Processor.cpp`, `Source/Editor.cpp`, `Source/App.cpp`: plugin, window and app

The first version, made with Python and Max for Live, is in [v1](v1).

## License

Free and source available, not for sale. You can use, change and share Studio LED for free. **You cannot sell it**, or sell a modified version. Keep the [license](LICENSE) and mark your changes, and share your version for free under the same terms. Music you make with it is yours to sell.

[JUCE](https://juce.com) is not part of this repository and has its own license, which you need to follow if you build or share your own version.

## Credits

Weather data by [Open-Meteo.com](https://open-meteo.com/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), rounded and drawn as symbols. Its free service is for non-commercial use.

Thanks to [kobra-x-mcp](https://github.com/fralapo/kobra-x-mcp) and [ha-anycubic-kobra-x-lan](https://github.com/grunna/ha-anycubic-kobra-x-lan), both MIT, for documenting how Anycubic printers talk in LAN mode. Independent project, not made or endorsed by Anycubic.

Thanks to [WowkDigital](https://github.com/WowkDigital/ACT1033_LED/blob/647399e98f747b4888d54ee2879634de99049818/docs/PROTOCOL.md) and [Pupariaa](https://github.com/Pupariaa/Bk-Light-AppBypass) for documenting this family of panels. Independent project, not endorsed by the manufacturer.

## Support

Studio LED is free. If you like it:

[**☕ Buy me a coffee**](https://buymeacoffee.com/johnconsalvo)
