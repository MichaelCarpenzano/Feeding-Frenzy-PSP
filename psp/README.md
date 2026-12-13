# PSP program

For a normal installation use the [release downloads and setup guide](../README.md). The source build is for changing the PSP program or rebuilding the tools.

## Playing

| Action | PSP control |
| --- | --- |
| Move or select | Analog stick or D-pad |
| Confirm / back | Cross / Circle |
| Dash or recover from poison | Cross or L |
| Ability, available from stage 9 | Square or R |
| Pause / resume | Start |
| Show controls from the main menu, briefing or pause | Triangle |
| Open Aquarium from the main menu | Select |

With official Xbox 360 artwork installed, choose your language on the first start screen and press Cross or Start to save it. To change it later, select **Game Options → Language**, press Left or Right and leave with Done or Circle.

New saves use the Modern HUD when Xbox 360 artwork is installed. **Game Options → HUD** lets you switch to Classic. Both campaigns share your saved choice. Windows-only installations display Classic.

A valid Director’s Cut pack adds **Expanded Game** and **Expanded Time Attack**. Press Down from the corresponding original mode. The two campaigns keep separate progress and scores.

## Saved data

The playable build uses the PSP savedata utility to load and save `PSP/SAVEDATA/FFPS00001DATA00`. The PSP manages the full folder, including `PARAM.SFO`, `ICON0.PNG`, `PIC1.PNG` and `DATA.BIN`. The save entry uses the same reef background as the Game menu. Copy the entire folder for a manual backup. The scripted QA build uses a separate `FFQA00001DATA00` entry.

## Building from source

Use 64-bit Python 3.12–3.14. The native build uses Bash, Make, GCC and [PSPDEV](https://github.com/pspdev/pspdev) on Linux. On Windows, run Python in Windows and install those build tools in WSL. The build uses Ubuntu-24.04 by default. Set `PSPDEV` in Linux if your toolchain is outside `$HOME/pspdev`.

Place your own `Game Files/FFArchive.saf` and `Game Files/resources/` at the repository root. From that directory, use a virtual environment.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r psp/requirements-builder.txt
python psp/build.py
```

On Windows, use `py -3 -m venv .venv` and `.\.venv\Scripts\Activate.ps1` for the first two commands in PowerShell. Builds use the Windows artwork by default. Add `--xbla "path/to/World.7z"` to enable the enhanced presentation. Add `--qa` for a separate automated test program.

The build generates headers and game data, runs the C tests, then compiles the native program. Use `psp/dist/FeedingFrenzy/EBOOT.PBP` for local testing. Both the icon and the XMB reef background are built into the launcher from your copy of Windows Deluxe. The playable folder and game ZIP contain converted game data. Keep them private.

## Tests

```sh
python -m unittest discover -s psp/tests -p "test_*.py" -v
```

Missing optional archives and packaged executables cause the corresponding integration tests to skip. Set `XBLA_7Z`, `XBLA_LIVE`, `FFD_PC_ZIP` and `FFD_XBOX_ZIP` to local paths to include those tests. On Linux, run `bash tools/test_dlc.sh "path/to/pack.ffdlc"` to check a converted expansion.

See [tools](../tools/README.md) for packaging instructions.
