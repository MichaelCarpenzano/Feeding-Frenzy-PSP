# Feeding Frenzy PSP

Play the 40-stage campaign and Time Attack on a PSP or in [PPSSPP](https://www.ppsspp.org/). This unofficial port runs at 480 × 272 and supports the analog stick and D-pad.

## What you need

- Your own **Feeding Frenzy Deluxe 5.7.18.1 for Windows**. The installer converts the files locally. No commercial game assets are included.
- A PSP that can run homebrew, or PPSSPP, with 50 MiB of free space.

Keep the following files together in the Windows `Game Files` folder. You can copy that folder to a Mac or Linux computer. You don't need the Windows executable.

```text
Game Files/
├── FFArchive.saf
└── resources/
    ├── music/    (5 WAV files)
    └── sounds/   (41 WAV files)
```

## Download

Choose one installer for your computer. Extract the ZIP or tar archive before opening it.

| Computer | Installer |
| --- | --- |
| Windows x64 | [Windows installer (.exe)](../../releases/latest/download/FeedingFrenzyPSP-Builder.exe) |
| Mac with Apple silicon, macOS 14+ | [Apple silicon installer (.zip)](../../releases/latest/download/FeedingFrenzyPSP-macOS-arm64.zip) |
| Mac with Intel processor, macOS 14+ | [Intel installer (.zip)](../../releases/latest/download/FeedingFrenzyPSP-macOS-x86_64.zip) |
| Linux x86-64 | [Linux installer (.tar.gz)](../../releases/latest/download/FeedingFrenzyPSP-Linux-x86_64.tar.gz) |

[Manual installation](#install-without-the-app) · [All downloads](../../releases/latest) · [SHA-256 checksums](../../releases/latest/download/SHA256SUMS.txt)

## Install and play

1. Connect your PSP in USB mode or insert its Memory Stick. For PPSSPP, create an empty folder on your computer.
2. Open **FeedingFrenzyPSP-Builder**. Under **Windows game folder**, select `Game Files` or its parent. Leave the Xbox and Director's Cut fields empty for the original game.
3. Under **PSP or output folder**, check the suggested drive or browse to the Memory Stick or your PPSSPP folder. Click **Install game** and wait for **Installation complete**.
4. On PSP, safely eject the drive, leave USB mode and open **Game → Memory Stick → Feeding Frenzy**. In PPSSPP, open `PSP/GAME/FeedingFrenzy/EBOOT.PBP` inside your output folder.

Every install includes in-game artwork, the XMB icon and its reef background. Use **Game → Saved Data Utility** on PSP to manage progress, settings, achievements and scores.

## Extra content

Windows Deluxe alone provides the complete original game. To add either of the following, choose the file in the installer before clicking **Install game**. The installer also detects matching archives beside `Game Files`.

| Installer field | File to provide | What it adds |
| --- | --- | --- |
| **Xbox 360 archive** | Official World XBLA `.7z` or its extracted LIVE file | Xbox 360 scenery, Modern HUD, eight languages and extended credits |
| **Director's Cut** | Deluxe 4.0 mod ZIP, either `FFD (PC).zip` or `FFD (Xbox).zip` | A separate 80-stage campaign and Time Attack with their own progress and scores |

To add Director's Cut later, select the drive with the game installed, clear the Windows and Xbox fields, choose the mod ZIP and click **Install pack**. The Xbox-style mod ZIP works without the official Xbox 360 archive.

## Install without the app

<details>
<summary>Use the manual kit and Python on Windows, macOS or Linux</summary>

Download and extract the [manual kit](../../releases/latest/download/FeedingFrenzyPSP-Manual.zip). It includes the compiled PSP program. Use 64-bit Python 3.12–3.14 with pip and venv. Open a terminal in the extracted folder containing `tools` and `psp`. Replace the example game path with yours and use a new or empty output folder.

**Windows PowerShell**

```powershell
py -3 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r tools/requirements.txt
.\.venv\Scripts\python.exe tools/convert.py --source "C:\Games\Feeding Frenzy\Game Files" --output output
```

**macOS or Linux**

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r tools/requirements.txt
.venv/bin/python tools/convert.py --source "$HOME/Games/Feeding Frenzy/Game Files" --output output
```

For Xbox 360 visuals, append `--xbla "path/to/World.7z"` to the last command. For the expansion, append `--directors-cut "path/to/FFD (PC).zip"`.

Copy the entire `output/FeedingFrenzy` folder into `PSP/GAME/` on the Memory Stick. In PPSSPP, open the generated `EBOOT.PBP` directly.

</details>

## Troubleshooting

- **Game files rejected** — Check that the archive and WAV files are from the same unmodified Windows Deluxe version. See the [file list and checksums](psp/inputs.json).
- **Installer won't open** — These community builds are unsigned. Use the manual kit if your operating system blocks the installer. On Linux, run `./FeedingFrenzyPSP-Builder` from the extracted folder.
- **Xbox archive won't open** — Use the extracted LIVE file or install 7-Zip.
- **PSP shows Corrupted Data** — Check the path `PSP/GAME/FeedingFrenzy/EBOOT.PBP`. Keep `art.bin`, `levels.bin`, `sound.bin` and `type.bin` beside it.

[Controls and source builds](psp/README.md) · [Conversion tools](tools/README.md)
