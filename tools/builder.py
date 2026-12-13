"""Offline PSP installer for Windows, macOS and Linux. Run without arguments for the GUI."""
import argparse
import json
import os
from pathlib import Path
import queue
import subprocess
import sys
from tempfile import TemporaryDirectory
import threading
import wave

from builder_brand import NAVY, SEA, INK, MUTED, icon_image, header_image
from builder_core import ENGINE, convert, game_root, make_eboot
from builder_install import DLC_FILE, check_release, suggested_output, target_for
from builder_xbox import LIVE_NAME, MEMBER, external_environment

TITLE = "Feeding Frenzy PSP Builder 0.6.6"
WHITE = "#ffffff"
FOOT = "#eef5f7"
NOTICES = ENGINE.parent / "Notices.txt"


def suggested_source():
    if getattr(sys, "frozen", False):
        here = Path(sys.executable).parent
        if sys.platform == "darwin" and here.parent.name == "Contents":
            here = here.parents[2]  # Beside the .app bundle.
    else:
        here = Path(__file__).resolve().parents[1]
    for path in (here, here / "Game Files", Path.cwd(), Path.cwd() / "Game Files"):
        if (path / "FFArchive.saf").is_file():
            return str(path)
    return ""


def nearby_archives(source):
    """Suggest only known filenames beside the selected game, never search a drive."""
    if not source:
        return "", ""
    try:
        folder = game_root(Path(source))
        roots = [folder]
        if folder.name.casefold() == "game files":
            roots.append(folder.parent)

        def unique(*names):
            found = [root / name for root in roots for name in names if (root / name).is_file()]
            return str(found[0]) if len(found) == 1 else ""

        return (unique(MEMBER.split("/")[0] + ".7z", LIVE_NAME),
                unique("FFD (PC).zip", "FFD (Xbox).zip"))
    except (ValueError, OSError):
        return "", ""


def self_test(log):
    """Exercise the packaged converters without reading or writing any game data."""
    from PIL import Image
    import builder_audio
    import dlc_pack
    import pack_art
    import pack_levels
    import pack_ui

    boot = make_eboot((ENGINE / "PARAM.SFO").read_bytes(), b"", (ENGINE / "frenzy.prx").read_bytes())
    if check_release(boot) != 2:
        raise ValueError("The bundled PSP launcher is out of date.")
    layout = json.loads((ENGINE / "layout.json").read_text(encoding="utf-8"))
    inputs = layout["inputs"]
    expected = {"FFArchive.saf", *("resources/" + name for name in builder_audio.CLIPS)}
    hashes = [layout["art"], layout["base"]["levels.bin"], layout["base"]["sound.bin"]]
    if (layout["art_pages"] <= 0 or inputs.keys() != expected
            or any(size <= 0 for size, _ in inputs.values())
            or any(len(bytes.fromhex(h)) != 32 for h in hashes + [h for _, h in inputs.values()])):
        raise ValueError("Invalid PSP engine layout.")
    log("PSP launcher and layout passed")
    if not all(callable(fn) for fn in (dlc_pack.build_pack, pack_art.compile_art,
                                       pack_levels.compile_levels, pack_ui.compile_strings,
                                       pack_ui.compile_icon, pack_ui.compile_xmb_background)):
        raise ValueError("Missing conversion functions.")
    frozen = getattr(sys, "frozen", False)
    assets = Path(sys._MEIPASS) if frozen else pack_art.PSP
    with Image.open(assets / "artwork" / "handheld.png") as image:
        image.load()
        if image.size != (300, 150) or image.mode != "RGBA":
            raise ValueError("Invalid handheld controls diagram.")
    if frozen and not NOTICES.read_text(encoding="utf-8").strip():
        raise ValueError("Missing software notices.")
    log("Converters and controls artwork passed")
    with TemporaryDirectory() as tmp:
        path = Path(tmp) / "silence.wav"
        with wave.open(str(path), "wb") as wav:
            wav.setparams((1, 2, builder_audio.RATE, 0, "NONE", ""))
            wav.writeframes(bytes(2 * builder_audio.BLOCK_SAMPLES))
        data = bytearray()
        samples = builder_audio._encode(path, data)
        if samples != builder_audio.BLOCK_SAMPLES or len(data) != builder_audio.BLOCK_BYTES:
            raise ValueError("Unexpected audio encoder output.")
    log("WAV conversion passed")


def build_cli(args):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, help="Windows Deluxe folder for a new base build or update")
    parser.add_argument("--output", type=Path, help="Existing Memory Stick or output folder")
    parser.add_argument("--xbla", type=Path, help="Use World XBLA graphics, eight languages and extended credits from the .7z or LIVE file")
    expansion = parser.add_mutually_exclusive_group()
    expansion.add_argument("--directors-cut", type=Path, metavar="ZIP",
                           help="Add FFD (PC).zip or FFD (Xbox).zip. Omit --source for an existing base.")
    expansion.add_argument("--remove-directors-cut", action="store_true",
                           help="Remove only the Director's Cut pack from an existing game")
    parser.add_argument("--update", action="store_true", help="Replace existing game files or pack and keep saves")
    parser.add_argument("--self-test", action="store_true", help="Check the installer without game files or a display")
    parser.add_argument("--test-gui", action="store_true", help="Open, check and close the installer window")
    parser.add_argument("--report", type=Path, help="Write a new log file for unattended builds")
    options = parser.parse_args(args)
    testing = options.self_test or options.test_gui
    if testing and any((options.source, options.xbla, options.output, options.directors_cut,
                        options.remove_directors_cut, options.update)):
        parser.error("Run installer tests separately from installation.")
    if not testing and not options.output:
        parser.error("An installation requires --output.")
    try:
        stream = options.report.open("x", encoding="utf-8") if options.report else sys.stdout
    except OSError as exc:
        parser.error(f"Cannot create the report. {exc}")

    def log(line):
        if stream:
            print(line, file=stream, flush=True)

    try:
        log(TITLE)
        if options.self_test:
            self_test(log)
            log("Self-test passed")
        if options.test_gui:
            run_gui(test=True)
            log("GUI test passed")
        if testing:
            return 0
        folder = convert(options.source, options.output, xbla=options.xbla,
                         directors_cut=options.directors_cut, remove_directors_cut=options.remove_directors_cut,
                         overwrite=options.update, progress=lambda p, s: log(f"{p:3}%  {s}"))
        log(str(folder))
        return 0
    except Exception as exc:
        log(f"{'Test' if testing else 'Build'} failed. {exc}")
        return 1
    finally:
        if options.report:
            stream.close()


class Builder:
    def __init__(self, root):
        self.root = root
        root.title(TITLE)
        root.configure(bg=WHITE)
        root.resizable(False, False)
        self.busy = False
        self.completed = None
        self.events = queue.Queue()
        source = suggested_source()
        xbox, pack = self.suggestions = nearby_archives(source)
        self.paths = [tk.StringVar(value=s) for s in (source, xbox, suggested_output(), pack)]
        self.removing = False
        self.controls = []
        self.status = tk.StringVar()
        # Aqua uses the icon from the application bundle.
        self.aqua = root.tk.call("tk", "windowingsystem") == "aqua"
        if not self.aqua:
            self.icon = ImageTk.PhotoImage(icon_image())
            root.iconphoto(True, self.icon)
        self.scale = min(max(1, root.winfo_fpixels("1i") / 96),
                         root.winfo_screenwidth() / 760, root.winfo_screenheight() / 710)
        self.family = {"win32": "Segoe UI", "darwin": "Helvetica Neue"}.get(
            sys.platform, tkfont.nametofont("TkDefaultFont").actual("family"))
        px = self.px
        # Keep the form compact on short screens.
        self.compact = root.winfo_screenheight() < px(790)
        gap = px(7 if self.compact else 13)
        root.option_add("*Font", self.font(10, "normal"))
        width, height = px(716), px(76 if self.compact else 100)
        head = tk.Canvas(root, width=width, height=height, bg=NAVY, highlightthickness=0)
        head.pack(fill="x")
        self.header = ImageTk.PhotoImage(header_image(width, height))
        head.create_image(0, 0, image=self.header, anchor="nw")
        head.create_text(px(28), height * .3, text="PSP INSTALLER    /    0.6.6",
                         font=self.font(9), fill="#86e0d7", anchor="w")
        head.create_text(px(26), height * .635, text="Feeding Frenzy",
                         font=self.font(23), fill=WHITE, anchor="w")
        body = tk.Frame(root, bg=WHITE)
        body.pack(fill="x", padx=px(28), pady=(gap, 0))
        self.fields = {}
        self.clears = {}
        sections = [
            (0, "Windows game folder", "Choose Game Files or its parent folder. Matching archives are filled in automatically."),
            (2, "PSP or output folder", "Choose the Memory Stick drive, or a folder on this computer for PPSSPP."),
            (1, "Xbox 360 archive", "Windows artwork is included. Choose the World .7z or LIVE file to use Xbox 360 visuals instead."),
            (3, "Director's Cut", "Select FFD (PC).zip or FFD (Xbox).zip to add the 80-stage campaign."),
        ]
        for i, name, help_text in sections:
            row = tk.Frame(body, bg=WHITE)
            row.pack(fill="x", pady=(0, gap))
            title = tk.Frame(row, bg=WHITE)
            title.pack(fill="x")
            self.label(title, name, INK, 10, True).pack(side="left")
            if i == 3:
                self.label(title, "   Optional", SEA, 9).pack(side="left")
            if i != 2:
                clear = self.button(title, "Clear", lambda j=i: self.paths[j].set(""), WHITE, SEA)
                clear.configure(padx=0, pady=0, font=self.font(9))
                self.clears[i] = clear
                self.controls.append(clear)
            if i == 3:
                self.remove = self.button(title, "Remove installed pack", lambda: self.start(removing=True),
                                          WHITE, MUTED)
                self.remove.configure(padx=0, pady=0, font=self.font(9))
                self.controls.append(self.remove)
            line = tk.Frame(row, bg=WHITE)
            line.pack(fill="x", pady=(px(5), px(4)))
            browse = self.button(line, "Browse…", lambda j=i: self.browse(j), "#e6f1f4", NAVY)
            browse.pack(side="right", padx=(px(9), 0))
            border = tk.Frame(line, bg=WHITE, highlightthickness=1,
                              highlightcolor=SEA, highlightbackground="#a5bac7")
            border.pack(side="left", fill="both", expand=True)
            field = tk.Entry(border, textvariable=self.paths[i], bg=WHITE, fg=INK,
                             width=1, bd=0, highlightthickness=0, relief="flat")
            field.pack(fill="both", expand=True, padx=px(9), pady=px(6))
            field.bind("<FocusIn>", lambda _, b=border: b.configure(highlightbackground=SEA))
            field.bind("<FocusOut>", lambda _, b=border: b.configure(highlightbackground="#a5bac7"))
            self.fields[i] = field
            self.controls.extend([field, browse])
            hint = self.label(row, help_text, MUTED, 9)
            hint.pack(anchor="w")
            if i == 2:
                self.destination = hint
                self.default_destination = help_text
        track = tk.Frame(root, height=px(4), bg="#dce9ec")
        track.pack(fill="x")
        self.bar = tk.Frame(track, bg=SEA)
        self.bar.place(relwidth=0, relheight=1)
        foot = tk.Frame(root, bg=FOOT)
        foot.pack(fill="x")
        self.action = self.button(foot, "Install game", self.start, SEA, WHITE)
        self.action.configure(width=16, pady=px(10))
        self.action.pack(side="right", padx=px(28), pady=gap)
        info = tk.Frame(foot, bg=FOOT)
        info.pack(side="left", padx=(px(28), 0), pady=px(8))
        self.info = self.label(info, "", INK, 10, True)
        self.info.configure(textvariable=self.status, wraplength=px(410), justify="left")
        self.info.pack(anchor="w")
        self.notices = self.button(info, "Software notices", self.show_notices, FOOT, MUTED)
        self.notices.configure(padx=0, pady=0, font=self.font(9, "underline"))
        if NOTICES.is_file():
            self.notices.pack(anchor="w")
        for path in self.paths:
            path.trace_add("write", self.changed)
        self.paths[0].trace_add("write", self.suggest_archives)
        self.paths[2].trace_add("write", self.preview)
        self.preview()
        self.changed()
        for field in self.fields.values():
            root.after_idle(field.xview_moveto, 1)
        root.protocol("WM_DELETE_WINDOW", self.close)
        root.bind("<Return>", lambda _: self.start() if self.action["state"] == "normal" else None)

    def px(self, value):
        return round(value * self.scale)

    def font(self, size=10, style="bold"):
        # Tk interprets negative font sizes as pixels, matching the scaled form.
        return self.family, -self.px(size * 4 / 3), style

    def label(self, parent, text, color, size=10, bold=False):
        return tk.Label(parent, text=text, fg=color, bg=parent["bg"], bd=0, padx=0, pady=0,
                        font=self.font(size, "bold" if bold else "normal"),
                        justify="left", wraplength=self.px(660))

    def button(self, parent, text, command, bg, fg):
        # Aqua draws its own button background. Leave the native text color intact too.
        colors = {} if self.aqua else dict(bg=bg, fg=fg, activeforeground=fg,
                                           activebackground="#005954" if bg == SEA else "#d2e7ec")
        return tk.Button(parent, text=text, command=command, cursor="hand2", **colors,
                         font=self.font(),
                         relief="flat", bd=0, padx=self.px(16), pady=self.px(6), highlightthickness=0)

    def selection(self):
        return tuple(path.get().strip().strip('"') for path in self.paths)

    def suggest_archives(self, *_):
        source = self.selection()[0]
        if not source:
            # Clearing the source also lets a player add just the selected pack.
            self.paths[1].set("")
            return
        suggested = nearby_archives(source)
        for index, old, new in zip((1, 3), self.suggestions, suggested):
            if self.paths[index].get() in ("", old):
                self.paths[index].set(new)
                self.fields[index].xview_moveto(1)
        self.suggestions = suggested

    def preview(self, *_):
        output = self.selection()[2]
        self.target = None
        self.installed = self.has_pack = False
        label = self.default_destination
        if output:
            try:
                self.target = target_for(Path(output))
                self.installed = (self.target / "EBOOT.PBP").is_file()
                self.has_pack = (self.target / DLC_FILE).is_file()
                label = ("Installed in " if self.installed else "Will install in ") + str(self.target)
            except (OSError, ValueError):
                label = "Choose an existing drive or folder."
        self.destination.configure(text=label)

    def changed(self, *_):
        if self.busy:
            return
        self.completed = None
        self.bar.place_configure(relwidth=0)
        source, xbox, output, pack = self.selection()
        for i, clear in self.clears.items():
            if self.paths[i].get():
                clear.pack(side="right")
            else:
                clear.pack_forget()
        if self.has_pack and not pack:
            self.remove.pack(side="right")
        else:
            self.remove.pack_forget()
        pack_only = self.installed and pack and not source and not xbox
        status = ""
        if not source and not pack_only:
            status = "Choose your Windows game folder"
        elif not output or not self.target:
            status = "Choose your PSP drive or an output folder"
        ready = not status
        button = "Install pack" if pack_only else ("Update game" if self.installed else "Install game")
        self.action.configure(text=button, state="normal" if ready else "disabled")
        if not self.aqua:
            self.action.configure(bg=SEA if ready else "#d4e1e6", disabledforeground="#546f7b")
        if pack_only:
            status = "Add Director's Cut to the installed game"
        elif ready:
            status = ("Xbox 360" if xbox else "Windows") + " artwork  ·  XMB background"
            if pack:
                status += "  ·  Director's Cut"
        self.status.set(status)

    def browse(self, i):
        if i == 1:
            # LIVE files have no extension. Aqua can hide them with a wildcard filter.
            selected = filedialog.askopenfilename(parent=self.root, title="Choose a .7z archive or Xbox LIVE file")
        elif i == 3:
            selected = filedialog.askopenfilename(parent=self.root, title="Choose a Director's Cut ZIP",
                                                  filetypes=[("ZIP archive", ("*.zip", "*.ZIP"))])
        else:
            selected = filedialog.askdirectory(parent=self.root, mustexist=True,
                                               title="Choose the Windows game" if i == 0 else "Choose a Memory Stick or output folder")
        if selected:
            self.paths[i].set(str(Path(selected)))
            self.fields[i].xview_moveto(1)
            if i != 2 and not self.paths[2].get():
                self.paths[2].set(suggested_output())

    def show_notices(self):
        self.open_path(NOTICES)

    def open_path(self, path):
        try:
            if sys.platform == "win32":
                os.startfile(str(path))
            else:
                command = "/usr/bin/open" if self.aqua else "xdg-open"
                subprocess.Popen([command, str(path.absolute())], env=external_environment(),
                                 stdin=subprocess.DEVNULL)
        except OSError as error:
            messagebox.showerror(TITLE, f"Could not open {path}\n\n{error}", parent=self.root)

    def close(self):
        if self.busy:
            self.root.bell()
        else:
            self.root.destroy()

    def start(self, removing=False):
        if self.busy:
            return
        if self.completed and not removing:
            self.open_path(self.completed)
            return
        if not removing and self.action["state"] != "normal":
            return
        source, xbox, output, pack = self.selection()
        if removing:
            source = xbox = pack = ""
        self.removing = removing
        try:
            target = target_for(Path(output))
            if self.target != target:
                self.preview()
                self.changed()
                raise ValueError("The destination changed. Check the folder and try again.")
            update = bool((source and (target / "EBOOT.PBP").exists()) or
                          (pack and (target / DLC_FILE).exists()))
            if removing:
                if not messagebox.askyesno("Remove Director's Cut?",
                        f"Remove only this pack?\n\n{target / DLC_FILE}\n\n"
                        "The original game and all saves will be kept.", parent=self.root, default="no"):
                    return
            elif update:
                items = ("the game and Director's Cut" if pack else "the game") if source else "Director's Cut"
                artwork = ""
                if source and not xbox and (target / "type.bin").is_file() and (target / "type.bin").stat().st_size > 100000:
                    artwork = "This will replace the Xbox 360 artwork and languages with Windows Deluxe.\n\n"
                if not messagebox.askyesno("Update Feeding Frenzy?",
                        f"Update {items} in this folder?\n\n{target}\n\n{artwork}"
                        "Only changed files will be replaced. PSP saved data stays in place.",
                        parent=self.root, default="no"):
                    return
        except (ValueError, OSError) as error:
            messagebox.showerror("Check the output folder", str(error), parent=self.root)
            return
        self.busy = True
        for widget in self.controls:
            widget.configure(state="disabled")
        self.action.configure(text="Removing…" if removing else "Building…", state="disabled")
        if not self.aqua:
            self.action.configure(disabledforeground=WHITE)
        self.status.set("Checking the installation" if removing else "Preparing the build")
        self.bar.place_configure(relwidth=0)

        def worker():
            try:
                folder = convert(Path(source) if source else None, Path(output), xbla=Path(xbox) if xbox else None,
                                 directors_cut=Path(pack) if pack else None, remove_directors_cut=removing,
                                 overwrite=update, progress=lambda p, s: self.events.put((p, s)))
                self.events.put(("done", folder))
            except Exception as error:
                self.events.put(("error", str(error) or type(error).__name__))

        threading.Thread(target=worker, name="builder").start()
        self.root.after(35, self.poll)

    def poll(self):
        while not self.events.empty():
            event, value = self.events.get()
            if isinstance(event, int):
                self.bar.place_configure(relwidth=event / 100)
                self.status.set(value)
                continue
            self.busy = False
            for widget in self.controls:
                widget.configure(state="normal")
            self.action.configure(state="normal")
            if event == "done":
                self.preview()
                self.completed = value
                self.action.configure(text="Open folder")
                action = "Removal complete" if self.removing else "Installation complete"
                messagebox.showinfo(action, f"{self.status.get()}\n\n{value}\n\n"
                    "Safely eject the PSP and open Game → Memory Stick → Feeding Frenzy.\n"
                    "In PPSSPP, open EBOOT.PBP from the folder above.", parent=self.root)
            else:
                self.changed()
                self.status.set("Operation stopped")
                messagebox.showerror(TITLE, value, parent=self.root)
            return
        self.root.after(45, self.poll)


def run_gui(test=False):
    # Command-line conversion works on machines without Tk or a display server.
    global tk, filedialog, messagebox, tkfont, ImageTk
    try:
        import tkinter as tk
        from tkinter import filedialog, messagebox, font as tkfont
        from PIL import ImageTk
    except ImportError as error:
        raise RuntimeError("Install Tk for Python to use the window, or run with --help for CLI options.") from error
    if sys.platform == "win32":
        import ctypes
        ctypes.windll.user32.SetProcessDPIAware()
    try:
        root = tk.Tk()
    except tk.TclError as error:
        raise RuntimeError(f"Could not open the installer. {error}\nUse --help for CLI options.") from error
    app = Builder(root)
    if not test:
        root.mainloop()
        return
    try:
        root.update()
        if not all(field.winfo_ismapped() for field in app.fields.values()):
            raise RuntimeError("Some installation fields are hidden.")
        with TemporaryDirectory() as temp:
            folder = Path(temp)
            (folder / "Game Files").mkdir()
            (folder / "Game Files/FFArchive.saf").touch()
            (folder / "FFD (Xbox).zip").touch()
            (folder / LIVE_NAME).touch()
            app.paths[1].set("")
            app.paths[3].set("")
            app.paths[2].set(str(folder))
            app.paths[0].set(str(folder))
            if app.selection() != (str(folder), str(folder / LIVE_NAME), str(folder), str(folder / "FFD (Xbox).zip")):
                raise RuntimeError("Failed to fill in the game archives.")
            app.paths[1].set("")
            app.paths[3].set("")
            if app.action["text"] != "Install game" or app.action["state"] != "normal":
                raise RuntimeError("Installation is unavailable.")
            target = target_for(folder)
            target.mkdir(parents=True)
            (target / "EBOOT.PBP").touch()
            app.paths[2].set(str(target))
            if app.action["text"] != "Update game":
                raise RuntimeError("Existing installation was not detected.")
            app.paths[0].set("")
            app.paths[3].set("pack.zip")
            if app.action["text"] != "Install pack":
                raise RuntimeError("Pack installation is unavailable.")
    finally:
        root.destroy()


def main():
    args = sys.argv[1:]
    if sys.platform == "darwin" and args and args[0].startswith("-psn_"):
        args = args[1:]
    if args:
        return build_cli(args)
    try:
        run_gui()
    except RuntimeError as error:
        if not sys.stderr:
            raise
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
