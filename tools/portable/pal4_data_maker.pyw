"""Graphical entry point for the Windows OpenPAL4 data maker."""
from pathlib import Path
from queue import Empty, Queue
import os
import sys
import threading
import time
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

from pal4_data_package import STOCK_NOTICE, build_full, build_saves, verify

TITLE = "OpenPAL4 高清 UI 数据包制作器"
if getattr(sys, "frozen", False) and (Path(sys._MEIPASS) / "hd-fonts").is_dir():
    TITLE += " · 内置字体版（仅限非商用）"


class Maker:
    def __init__(self, window):
        self.window = window
        window.title(TITLE)
        window.geometry("720x470")
        window.minsize(660, 440)
        window.protocol("WM_DELETE_WINDOW", self.close)
        self.messages = Queue()
        self.cancel = threading.Event()
        self.worker = None
        self.root_path = tk.StringVar()
        self.saves_path = tk.StringVar()
        self.save_only_path = tk.StringVar()
        self.include_saves = tk.BooleanVar(value=False)
        self.unpack_saves = tk.BooleanVar(value=False)
        self.blurb = tk.StringVar(value="就绪")
        self.bar = tk.DoubleVar(value=0)
        here = Path(sys.executable if getattr(sys, "frozen", False) else __file__).resolve().parent
        for candidate in (here, Path.cwd()):
            if (candidate / "gamedata").is_dir():
                self.root_path.set(str(candidate))
                break
        content = ttk.Frame(window, padding=16)
        content.pack(fill="both", expand=True)
        ttk.Label(content, text=TITLE, font=("Microsoft YaHei UI", 17, "bold")).pack(anchor="w")
        ttk.Label(content, text=STOCK_NOTICE + "打包前将逐一校验 85 个 CPK 的 SHA-256。",
                  wraplength=610).pack(anchor="w", pady=(6, 0))
        tabs = ttk.Notebook(content)
        tabs.pack(fill="both", expand=True, pady=(14, 8))
        make = ttk.Frame(tabs, padding=14)
        save_only = ttk.Frame(tabs, padding=14)
        extract = ttk.Frame(tabs, padding=14)
        tabs.add(make, text=" 制作数据包 ")
        tabs.add(save_only, text=" 单独打包存档 ")
        tabs.add(extract, text=" 校验与解包 ")
        make.columnconfigure(1, weight=1)
        ttk.Label(make, text="游戏根目录").grid(row=0, column=0, sticky="w", padx=(0, 8))
        self.game_entry = ttk.Entry(make, textvariable=self.root_path)
        self.game_entry.grid(row=0, column=1, sticky="ew")
        self.game_button = ttk.Button(make, text="浏览…", command=self.choose_game)
        self.game_button.grid(row=0, column=2, padx=(8, 0))
        self.save_check = ttk.Checkbutton(make, text="包含游戏存档", variable=self.include_saves, command=self.save_state)
        self.save_check.grid(row=1, column=0, columnspan=3, sticky="w", pady=(16, 6))
        ttk.Label(make, text="存档目录").grid(row=2, column=0, sticky="w", padx=(0, 8))
        self.save_entry = ttk.Entry(make, textvariable=self.saves_path)
        self.save_entry.grid(row=2, column=1, sticky="ew")
        self.save_button = ttk.Button(make, text="浏览…", command=self.choose_saves)
        self.save_button.grid(row=2, column=2, padx=(8, 0))
        ttk.Label(make, text="留空则使用游戏根目录下的 save。存档可能包含玩家信息，请勿公开分享。",
                  wraplength=570).grid(row=3, column=0, columnspan=3, sticky="w", pady=(9, 14))
        self.create_button = ttk.Button(make, text="生成 .pal4data", command=self.generate)
        self.create_button.grid(row=4, column=0, columnspan=3, sticky="w")
        save_only.columnconfigure(1, weight=1)
        ttk.Label(save_only, text="存档目录").grid(row=0, column=0, sticky="w", padx=(0, 8))
        self.only_entry = ttk.Entry(save_only, textvariable=self.save_only_path)
        self.only_entry.grid(row=0, column=1, sticky="ew")
        self.only_browse = ttk.Button(save_only, text="浏览…", command=self.choose_save_only)
        self.only_browse.grid(row=0, column=2, padx=(8, 0))
        ttk.Label(save_only, text="选择含编号 .dat 的存档目录，或含 save 文件夹的原版游戏根目录。无需原版游戏资源。存档可能包含玩家信息，请勿公开分享。", wraplength=570).grid(row=1, column=0, columnspan=3, sticky="w", pady=14)
        self.only_create = ttk.Button(save_only, text="生成 .pal4save", command=self.generate_save_only)
        self.only_create.grid(row=2, column=0, columnspan=3, sticky="w")
        ttk.Label(extract, text="校验数据包，或解包到新建的 PAL4 文件夹。解包不会覆盖已有目录。",
                  wraplength=580).pack(anchor="w", pady=(2, 12))
        self.verify_button = ttk.Button(extract, text="选择并校验数据包…", command=lambda: self.check(False))
        self.verify_button.pack(anchor="w")
        self.unpack_check = ttk.Checkbutton(extract, text="解包时一并提取存档", variable=self.unpack_saves)
        self.unpack_check.pack(anchor="w", pady=(14, 3))
        self.unpack_button = ttk.Button(extract, text="选择数据包并解包…", command=lambda: self.check(True))
        self.unpack_button.pack(anchor="w")
        ttk.Label(extract, text="适用于先在电脑上解包，再把资源复制到 Switch 或其他平台。",
                  wraplength=580).pack(anchor="w", pady=12)
        status = ttk.Frame(content)
        status.pack(fill="x")
        ttk.Label(status, textvariable=self.blurb).pack(side="left")
        self.cancel_button = ttk.Button(status, text="取消制作", command=self.cancel.set, state="disabled")
        self.cancel_button.pack(side="right")
        ttk.Progressbar(content, variable=self.bar, maximum=100).pack(fill="x", pady=(5, 0))
        self.controls = (self.game_entry, self.game_button, self.save_check, self.save_entry, self.only_entry, self.only_browse, self.only_create,
                         self.save_button, self.create_button, self.verify_button, self.unpack_check, self.unpack_button)
        self.save_state()
        window.after(100, self.poll)

    def save_state(self):
        for ctl in self.save_entry, self.save_button:
            ctl.configure(state="normal" if self.include_saves.get() and not self.worker else "disabled")

    def choose_game(self):
        path = filedialog.askdirectory(title="选择含 gamedata 的游戏根目录")
        if path:
            self.root_path.set(path)
            self.saves_path.set("")

    def choose_saves(self):
        path = filedialog.askdirectory(title="选择包含编号 .dat 的存档目录")
        if path:
            self.saves_path.set(path)

    def generate(self):
        if not self.root_path.get().strip():
            messagebox.showwarning("请选择游戏目录", "选择原版游戏根目录，里面应有 gamedata 文件夹。")
            return
        output = filedialog.asksaveasfilename(title="保存 OpenPAL4 数据包", defaultextension=".pal4data",
                                              initialfile="PAL4.pal4data", filetypes=[("OpenPAL4 数据包", "*.pal4data")])
        if output:
            args = (self.root_path.get(), output, self.include_saves.get(), self.saves_path.get() or None)
            self.start(lambda report: build_full(*args, progress=report), output, True)

    def choose_save_only(self):
        path = filedialog.askdirectory(title="选择存档目录或游戏根目录")
        if path:
            self.save_only_path.set(path)

    def generate_save_only(self):
        folder = self.save_only_path.get().strip()
        if not folder:
            messagebox.showwarning("请选择存档目录", "请选择存档目录或含 save 文件夹的游戏根目录。")
            return
        output = filedialog.asksaveasfilename(title="保存 OpenPAL4 存档包", defaultextension=".pal4save",
                                              initialfile="PAL4.pal4save", filetypes=[("OpenPAL4 存档包", "*.pal4save")])
        if output:
            self.start(lambda report: build_saves(folder, output, progress=report), output, True)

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
            self.save_state()
            self.cancel_button.configure(state="disabled")
            if item[0] == "done":
                self.bar.set(100)
                self.blurb.set("完成")
                messagebox.showinfo("处理完成", f"校验或制作了 {item[1]} 个文件，包内 {item[2]} 个存档。\n\n{item[3]}")
            else:
                self.blurb.set("未完成")
                messagebox.showerror("处理未完成", item[1])
        self.window.after(100, self.poll)

    def close(self):
        if self.worker:
            messagebox.showinfo("正在处理", "请等当前操作结束。制作数据包时可点「取消制作」。")
        else:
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
