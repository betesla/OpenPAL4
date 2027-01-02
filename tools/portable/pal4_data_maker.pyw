"""Graphical entry point for the Windows OpenPAL4 data maker."""
from pathlib import Path
from queue import Empty, Queue
import sys
import threading
import time
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

from pal4_game_detection import detect_games
from pal4_data_package import STOCK_NOTICE, build_full, build_saves, verify

TITLE = "OpenPAL4 高清 UI 数据包制作器"
if getattr(sys, "frozen", False) and (Path(sys._MEIPASS) / "hd-fonts").is_dir():
    TITLE += " · 内置字体版（仅限非商用）"


class Maker:
    def __init__(self, window):
        self.window = window
        window.title(TITLE)
        window.protocol("WM_DELETE_WINDOW", self.close)
        self.messages = Queue()
        self.cancel = threading.Event()
        self.worker = None
        self.games = detect_games()
        self.source = tk.IntVar(value=0 if self.games else -1)
        self.custom_path = tk.StringVar()
        self.package_kind = tk.StringVar(value="pal4data")
        self.saves_path = tk.StringVar()
        self.include_saves = tk.BooleanVar(value=False)
        self.unpack_saves = tk.BooleanVar(value=False)
        self.blurb = tk.StringVar(value="就绪")
        self.bar = tk.DoubleVar(value=0)
        here = Path(sys.executable if getattr(sys, "frozen", False) else __file__).resolve().parent
        for candidate in (here, Path.cwd()):
            if (candidate / "gamedata").is_dir():
                self.custom_path.set(str(candidate))
                break
        content = ttk.Frame(window, padding=16)
        content.pack(fill="both", expand=True)
        ttk.Label(content, text=TITLE, font=("Microsoft YaHei UI", 17, "bold")).pack(anchor="w")
        tabs = ttk.Notebook(content)
        tabs.pack(fill="both", expand=True, pady=(12, 8))
        make = ttk.Frame(tabs, padding=12)
        extract = ttk.Frame(tabs, padding=14)
        tabs.add(make, text=" 制作 ")
        tabs.add(extract, text=" 校验与解包 ")
        self.source_buttons = []
        self.kind_buttons = []
        self.build_sources(make)
        self.build_options(make)
        self.build_extract(extract)
        status = ttk.Frame(content)
        status.pack(fill="x")
        ttk.Label(status, textvariable=self.blurb).pack(side="left")
        self.cancel_button = ttk.Button(status, text="取消制作", command=self.cancel.set, state="disabled")
        self.cancel_button.pack(side="right")
        ttk.Progressbar(content, variable=self.bar, maximum=100).pack(fill="x", pady=(5, 0))
        self.controls = (*self.source_buttons, *self.kind_buttons, self.game_entry, self.game_button, self.save_check, self.save_entry,
                         self.save_button, self.create_button, self.verify_button, self.unpack_check, self.unpack_button)
        self.previous_root = None
        self.custom_path.trace_add("write", self.change_source)
        self.change_source()
        window.update_idletasks()
        window.minsize(max(720, window.winfo_reqwidth()), window.winfo_reqheight())
        self.poll_id = window.after(100, self.poll)

    def build_sources(self, make):
        sources = ttk.LabelFrame(make, text="游戏来源", padding=(12, 6))
        sources.pack(fill="x")
        sources.columnconfigure(1, weight=1)
        for i, (name, path) in enumerate(self.games):
            radio = ttk.Radiobutton(sources, text=name, variable=self.source, value=i, command=self.change_source)
            radio.grid(row=i, column=0, sticky="w", pady=4)
            self.source_buttons.append(radio)
            location = ttk.Entry(sources, width=72)
            location.insert(0, str(path))
            location.configure(state="readonly")
            location.grid(row=i, column=1, columnspan=2, sticky="ew", padx=(12, 0))
        row = len(self.games)
        if not self.games:
            ttk.Label(sources, text="未检测到游戏安装。请选择自定义路径，或仅指定存档目录。").grid(
                row=0, column=0, columnspan=3, sticky="w", pady=4)
            row += 1
        custom = ttk.Radiobutton(sources, text="自定义路径", variable=self.source, value=-1, command=self.change_source)
        custom.grid(row=row, column=0, sticky="w", pady=4)
        self.source_buttons.append(custom)
        self.game_entry = ttk.Entry(sources, textvariable=self.custom_path)
        self.game_entry.grid(row=row, column=1, sticky="ew", padx=(12, 8))
        self.game_button = ttk.Button(sources, text="浏览…", command=self.choose_game)
        self.game_button.grid(row=row, column=2)

    def build_options(self, make):
        options = ttk.LabelFrame(make, text="打包内容", padding=(12, 8))
        options.pack(fill="x", pady=10)
        options.columnconfigure(1, weight=1)
        choices = ttk.Frame(options)
        choices.grid(row=0, column=0, columnspan=3, sticky="w")
        for label, kind in (("游戏数据 (.pal4data)", "pal4data"), ("仅存档 (.pal4save)", "pal4save")):
            radio = ttk.Radiobutton(choices, text=label, variable=self.package_kind, value=kind, command=self.update_options)
            radio.pack(side="left", padx=(0, 24))
            self.kind_buttons.append(radio)
        self.save_check = ttk.Checkbutton(choices, text="数据包内包含存档", variable=self.include_saves,
                                          command=self.update_options)
        self.save_check.pack(side="left")
        ttk.Label(options, text="存档目录").grid(row=1, column=0, sticky="w", pady=10)
        self.save_entry = ttk.Entry(options, textvariable=self.saves_path)
        self.save_entry.grid(row=1, column=1, sticky="ew", padx=(12, 8))
        self.save_button = ttk.Button(options, text="浏览…", command=self.choose_saves)
        self.save_button.grid(row=1, column=2)
        self.hint = ttk.Label(options, wraplength=640, justify="left")
        self.hint.grid(row=2, column=0, columnspan=3, sticky="w")
        self.create_button = ttk.Button(make, command=self.generate)
        self.create_button.pack(anchor="e")

    def build_extract(self, extract):
        ttk.Label(extract, text="校验数据包或存档包，或解包到新建的 PAL4 文件夹。解包不会覆盖已有目录。",
                  wraplength=580).pack(anchor="w", pady=(2, 12))
        self.verify_button = ttk.Button(extract, text="选择并校验…", command=lambda: self.check(False))
        self.verify_button.pack(anchor="w")
        self.unpack_check = ttk.Checkbutton(extract, text="解包 .pal4data 时一并提取存档", variable=self.unpack_saves)
        self.unpack_check.pack(anchor="w", pady=(14, 3))
        self.unpack_button = ttk.Button(extract, text="选择并解包…", command=lambda: self.check(True))
        self.unpack_button.pack(anchor="w")
        ttk.Label(extract, text="适用于先在电脑上解包，再把资源复制到 Switch 或其他平台。",
                  wraplength=580).pack(anchor="w", pady=12)

    def game_root(self):
        index = self.source.get()
        return str(self.games[index][1]) if index >= 0 else self.custom_path.get().strip()

    def change_source(self, *_):
        root = self.game_root()
        if root != self.previous_root:
            self.saves_path.set(str(Path(root) / "save") if root else "")
            self.previous_root = root
        self.update_options()

    def update_options(self):
        only = self.package_kind.get() == "pal4save"
        self.game_entry.configure(state="normal" if self.source.get() == -1 else "disabled")
        self.save_check.configure(state="disabled" if only else "normal")
        for ctl in self.save_entry, self.save_button:
            ctl.configure(state="normal" if only or self.include_saves.get() else "disabled")
        notice = ("只打包编号存档和对应预览图，无需游戏资源。" if only else
                  STOCK_NOTICE + "将校验 85 个原版 CPK，并合并校验音乐和音效。")
        self.hint.configure(text=notice + "\n存档可能包含玩家信息，请勿公开分享。")
        self.create_button.configure(text="生成 ." + self.package_kind.get())

    def choose_game(self):
        path = filedialog.askdirectory(title="选择含 gamedata 或 save 的游戏根目录")
        if path:
            self.source.set(-1)
            self.custom_path.set(path)

    def choose_saves(self):
        path = filedialog.askdirectory(title="选择包含编号 .dat 的存档目录")
        if path:
            self.saves_path.set(path)

    def generate(self):
        root = self.game_root()
        only = self.package_kind.get() == "pal4save"
        saves = self.saves_path.get().strip() or None
        if not only and not root:
            messagebox.showwarning("请选择游戏目录", "选择原版游戏根目录，里面应有 gamedata 文件夹。")
            return
        if only and not (saves or root):
            messagebox.showwarning("请选择存档目录", "请选择存档目录或含 save 文件夹的游戏根目录。")
            return
        label = "OpenPAL4 存档包" if only else "OpenPAL4 数据包"
        suffix = "." + self.package_kind.get()
        output = filedialog.asksaveasfilename(title="保存 " + label, defaultextension=suffix,
                                              initialfile="PAL4" + suffix, filetypes=[(label, "*" + suffix)])
        if not output:
            return
        if only:
            self.start(lambda report: build_saves(saves or root, output, progress=report), output, True)
        else:
            include = self.include_saves.get()
            self.start(lambda report: build_full(root, output, include, saves if include else None,
                                                       progress=report), output, True)

    def check(self, unpack):
        source = filedialog.askopenfilename(title="选择 OpenPAL4 数据包或存档包", filetypes=[("OpenPAL4 包", "*.pal4data *.pal4save")])
        if not source:
            return
        target = None
        if unpack:
            parent = filedialog.askdirectory(title="选择解包位置（会创建新的 PAL4 文件夹）")
            if not parent:
                return
            target = Path(parent) / "PAL4"
        saves = self.unpack_saves.get()
        self.start(lambda _: verify(source, target, saves), target or source, False)

    def start(self, action, result_path, cancellable):
        self.cancel.clear()
        self.bar.set(0)
        self.blurb.set("正在处理，请稍候…")
        self.cancel_button.configure(state="normal" if cancellable else "disabled")
        for ctl in self.controls:
            ctl.configure(state="disabled")
        def run():
            last = 0.0
            def report(label, completed, total):
                nonlocal last
                if self.cancel.is_set():
                    raise InterruptedError("已取消制作，未留下未完成的数据包。")
                now = time.monotonic()
                if now - last >= 0.1:
                    self.messages.put(("progress", label, completed * 100 / max(1, total)))
                    last = now
            try:
                count, saves = action(report)
                self.messages.put(("done", count, saves, result_path))
            except Exception as error:
                self.messages.put(("error", str(error)))
        self.worker = threading.Thread(target=run, daemon=False)
        self.worker.start()

    def poll(self):
        while True:
            try:
                item = self.messages.get_nowait()
            except Empty:
                break
            if item[0] == "progress":
                self.blurb.set(item[1])
                self.bar.set(item[2])
                continue
            self.worker = None
            for ctl in self.controls:
                ctl.configure(state="normal")
            self.update_options()
            self.cancel_button.configure(state="disabled")
            if item[0] == "done":
                self.bar.set(100)
                self.blurb.set("完成")
                messagebox.showinfo("处理完成", f"校验或制作了 {item[1]} 个文件，包内 {item[2]} 个存档。\n\n{item[3]}")
            else:
                self.blurb.set("未完成")
                messagebox.showerror("处理未完成", item[1])
        self.poll_id = self.window.after(100, self.poll)

    def close(self):
        if self.worker:
            messagebox.showinfo("正在处理", "请等当前操作结束。制作数据包时可点「取消制作」。")
        else:
            self.window.after_cancel(self.poll_id)
            self.window.destroy()


if __name__ == "__main__":
    if len(sys.argv) > 1:
        import argparse
        parser = argparse.ArgumentParser(description=TITLE + "：" + STOCK_NOTICE)
        action = parser.add_mutually_exclusive_group(required=True)
        action.add_argument("--create", nargs=2, metavar=("GAME_ROOT", "OUTPUT"))
        action.add_argument("--create-save", nargs=2, metavar=("SAVE_DIRECTORY", "OUTPUT"))
        parser.add_argument("--include-saves", action="store_true")
        parser.add_argument("--save-dir", type=Path)
        parser.add_argument("--report", type=Path, required=True)
        argv = parser.parse_args()
        try:
            count, saves = (build_saves(*argv.create_save) if argv.create_save else
                            build_full(*argv.create, argv.include_saves, argv.save_dir))
            argv.report.write_text(f"OK {count} {saves}\n", encoding="utf-8")
        except Exception as error:
            argv.report.write_text(f"ERROR {error}\n", encoding="utf-8")
            raise SystemExit(1)
    else:
        root = tk.Tk()
        Maker(root)
        root.mainloop()
