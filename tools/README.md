# Conversion and packaging tools

Follow the [installation guide](../README.md) for normal use. Both installation methods read the same local game files and use the same conversion code.

- [convert.py](convert.py) creates a complete `FeedingFrenzy` folder in a new or empty directory. It never updates an installed copy.
- [builder.py](builder.py) opens the installer. The window suggests a single mounted PSP and recognizes the original archive names beside `Game Files`. Command-line builds use only the paths you pass. Run with `--help` for the full syntax.
- [pack_ui.py](pack_ui.py) builds the XMB icon, a separate 144×80 save icon and the background from Windows Deluxe for every installation.
- [builder_install.py](builder_install.py) checks the destination, stages the files and verifies them before completing an update.
- [dlc_pack.py](dlc_pack.py) converts either original Deluxe 4.0 ZIP into a separate Director’s Cut pack.

## Prepare a release

After the [native build](../psp/README.md#building-from-source), run these from the project root in the same Python environment.

```sh
python psp/package_builder.py --prepare
python psp/package_builder.py --from-engine --manual
python psp/package_builder.py --from-engine
python tools/builder.py --self-test --test-gui
```

The first command stages only the compiled PSP code, launcher metadata and conversion checks in `psp/.builder/engine/`. The manual ZIP includes those files, the converter, dependency list, installation guide and original controller illustration. The desktop package includes the graphical installer and libraries.

PyInstaller builds for the current host. For each additional host, copy the three prepared engine files into the same path in a clean checkout of the same revision. Install `psp/requirements-builder.txt` with Python and Tk available, then run `python psp/package_builder.py --from-engine`. On Ubuntu the GUI requires `python3-tk` when building.

Test the packaged executable with `--self-test --test-gui`. On macOS the executable is inside `FeedingFrenzyPSP-Builder.app/Contents/MacOS/`. Archive the entire app with `ditto -c -k --keepParent`.

On Linux, run the following in `psp/dist` to keep the executable bit and omit the local account name.

```sh
tar --owner=0 --group=0 --numeric-owner -czf FeedingFrenzyPSP-Linux-x86_64.tar.gz FeedingFrenzyPSP-Builder
```

Publish only the installer downloads, manual kit and their checksums. Never upload the whole `psp/dist` directory, the playable ZIP, game archives, generated headers or saves.
