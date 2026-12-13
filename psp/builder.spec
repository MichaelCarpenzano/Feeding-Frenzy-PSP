"""Package the offline installer from source and the prepared engine."""
from pathlib import Path
import sys

root = Path(SPECPATH)
work = root / ".builder"
engine = work / "engine"
payload = [(str(engine / name), "engine") for name in ("PARAM.SFO", "frenzy.prx", "layout.json")]
payload += [(str(root / "artwork/handheld.png"), "artwork"), (str(work / "Notices.txt"), ".")]

# Pillow's Linux extension resolves the Tcl/Tk handle through a dynamic import.
hidden = ["dlc_pack"]
if sys.platform.startswith("linux"):
    hidden.append("PIL._tkinter_finder")
elif sys.platform == "win32":
    hidden.append("av._bundle")
analysis = Analysis(
    [str(root.parent / "tools/builder.py")],
    pathex=[str(root.parent / "tools")],
    datas=payload,
    hiddenimports=hidden,
)
# Tk ships optional sample artwork and logos. Our UI draws its own branding.
runtime = [entry for entry in analysis.datas
           if not entry[0].replace("\\", "/").lower().startswith("_tk_data/images/")]
name = "FeedingFrenzyPSP-Builder"
pyz = PYZ(analysis.pure)
if sys.platform == "darwin":
    exe = EXE(pyz, analysis.scripts, [], exclude_binaries=True,
              name=name, upx=False, console=False, argv_emulation=False)
    folder = COLLECT(exe, analysis.binaries, runtime, name=name, upx=False)
    app = BUNDLE(folder, name=name + ".app", icon=str(work / "builder.icns"),
                 bundle_identifier="org.feedingfrenzypsp.builder")
else:
    exe = EXE(
        pyz, analysis.scripts, analysis.binaries, runtime, [], name=name,
        icon=[str(work / "builder.ico")] if sys.platform == "win32" else None,
        upx=False, console=sys.platform.startswith("linux"),
    )
