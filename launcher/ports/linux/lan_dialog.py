"""Tk view for the launcher's paired LAN service. No networking on the UI thread."""
import tkinter as tk
from tkinter import ttk


def peer_rows(peers):
    """Display data stays separate from the opaque service identity."""
    rows = []
    for peer in peers:
        name = " ".join(str(peer.get("name") or "未知设备").split())
        status = "已配对" if peer.get("paired") else "待配对"
        rows.append((peer["id"], name, peer.get("address") or "未发现地址", status))
    return rows


def transfer_progress(state):
    total = max(0, int(state.get("total") or 0))
    if not state.get("busy") or not total or state.get("pairingCode"):
        return 0, ""
    done = min(total, max(0, int(state.get("done") or 0)))
    return done / total, f"{done * 100 // total}%"


class LanDialog:
    def __init__(self, app):
        self.app = app
        self.root = app.root
        self.service = app.lan
        self.state = dict(app.lan_state or {})
        self.closed = self.updating = False
        self.colors = self.rows = None
        self.window = app.style(tk.Toplevel(self.root), bg="BACKGROUND")
        self.window.title("局域网配对与同步")
        width = min(700, self.window.winfo_screenwidth() - 32)
        height = min(540, self.window.winfo_screenheight() - 76)
        self.window.geometry(f"{width}x{height}")
        self.window.minsize(min(490, width), min(380, height))
        self.window.transient(self.root)
        self.window.protocol("WM_DELETE_WINDOW", self.close)
        self.window.bind("<Escape>", lambda _: self.close())
        self.window.columnconfigure(0, weight=1)
        self.window.rowconfigure(1, weight=1)

        header = self.panel(0, "ew")
        header.columnconfigure(0, weight=1)
        self.name = self.label(header, font=("sans", -19, "bold"), width=1)
        self.name.grid(row=0, column=0, sticky="ew")
        self.status = self.label(header, fg="MUTED", width=1)
        self.status.grid(row=1, column=0, sticky="ew")
        self.enabled = tk.BooleanVar(self.window)
        self.share_data = tk.BooleanVar(self.window)
        self.auto_sync = tk.BooleanVar(self.window)
        self.toggle = self.check(header, "启用局域网", self.enabled)
        self.toggle.grid(row=0, rowspan=2, column=1, sticky="e")
        app.style(tk.Frame(header, height=1), bg="BORDER").grid(
            row=2, columnspan=2, sticky="ew", pady=(9, 6))
        prefs = app.style(tk.Frame(header), bg="PANEL")
        prefs.grid(row=3, columnspan=2, sticky="ew")
        self.auto = self.check(prefs, "自动同步存档", self.auto_sync)
        self.auto.pack(side="left")
        self.share = self.check(prefs, "向配对设备共享游戏数据", self.share_data)
        self.share.pack(side="left", padx=(14, 0))

        self.devices = self.panel(1, "nsew")
        self.devices.columnconfigure(0, weight=1)
        self.devices.rowconfigure(1, weight=1)
        search = app.style(tk.Frame(self.devices), bg="PANEL")
        search.grid(row=0, column=0, sticky="ew", pady=(0, 8))
        search.columnconfigure(0, weight=1)
        self.count = self.label(search, font=("sans", -15, "bold"))
        self.count.grid(row=0, column=0, sticky="w")
        self.label(search, "对方 IP（选填）", fg="MUTED").grid(row=0, column=1)
        self.address = app.style(tk.Entry(search, width=15, relief="flat", highlightthickness=1),
                                 bg="BACKGROUND", fg="TEXT", insertbackground="TEXT",
                                 highlightbackground="BORDER", highlightcolor="ACCENT",
                                 disabledbackground="BACKGROUND", disabledforeground="MUTED")
        self.address.grid(row=0, column=2, ipady=5, padx=(4, 8))
        self.address.bind("<Return>", lambda _: self.discover_button.invoke())
        self.discover_button = self.button(search, "发现设备", self.discover)
        self.discover_button.grid(row=0, column=3)

        listing = app.style(tk.Frame(self.devices), bg="PANEL")
        listing.grid(row=1, column=0, sticky="nsew")
        listing.columnconfigure(0, weight=1)
        listing.rowconfigure(0, weight=1)
        self.tree_style = ttk.Style(self.window)
        self.peers = ttk.Treeview(listing, columns=("name", "ip", "status"), show="headings",
                                  style="Lan.Treeview", height=3, selectmode="browse")
        for col, title, size in (("name", "设备名称", 160), ("ip", "局域网地址", 144), ("status", "状态", 86)):
            self.peers.heading(col, text=title, anchor="w")
            self.peers.column(col, width=size, minwidth=72, stretch=col == "name")
        self.peers.grid(row=0, column=0, sticky="nsew")
        scrollbar = app.style(tk.Scrollbar(listing, orient="vertical", command=self.peers.yview,
                                           width=11, borderwidth=0, highlightthickness=0),
                              bg="BORDER", activebackground="ACCENT", troughcolor="PANEL")
        scrollbar.grid(row=0, column=1, sticky="ns")
        self.peers.configure(yscrollcommand=scrollbar.set)
        self.peers.bind("<<TreeviewSelect>>", lambda _: self.update_buttons())
        self.empty = self.label(listing, fg="MUTED", anchor="center", justify="center", wraplength=385)
        self.empty.grid(row=0, column=0, columnspan=2, sticky="nsew")

        actions = app.style(tk.Frame(self.devices), bg="PANEL")
        actions.grid(row=2, column=0, sticky="ew", pady=(8, 0))
        actions.columnconfigure(0, weight=1)
        self.forget_button = self.button(actions, "解除配对", self.forget, warning=True)
        self.fetch_button = self.button(actions, "获取游戏数据", self.fetch_data)
        self.sync_button = self.button(actions, "同步存档", self.sync, primary=True)
        self.pair_button = self.button(actions, "发起配对", self.pair, primary=True)
        self.forget_button.grid(row=0, column=0, sticky="w")
        self.fetch_button.grid(row=0, column=1, padx=(0, 8))
        self.sync_button.grid(row=0, column=2)
        self.pair_button.grid(row=0, column=2)

        # The confirmation replaces the browser, so the full code and both
        # actions remain reachable even on a small screen.
        self.pairing = self.panel(1, "nsew")
        self.pairing.columnconfigure(0, weight=1)
        self.pairing.rowconfigure((0, 3), weight=1)
        self.partner = self.label(self.pairing, width=1, anchor="center", font=("sans", -16, "bold"))
        self.partner.grid(row=0, sticky="sew")
        self.code = self.label(self.pairing, fg="ACCENT", font=("monospace", -32, "bold"))
        self.code.grid(row=1, pady=4)
        self.label(self.pairing, "请逐位核对两端的六位数字，确认一致后在两端分别同意。",
                   fg="MUTED", wraplength=385).grid(row=2)
        confirms = app.style(tk.Frame(self.pairing), bg="PANEL")
        confirms.grid(row=3, sticky="n", pady=(10, 0))
        self.reject_button = self.button(confirms, "拒绝", lambda: self.confirm(False))
        self.accept_button = self.button(confirms, "号码一致，确认配对", lambda: self.confirm(True), primary=True)
        self.reject_button.pack(side="left", padx=(0, 10))
        self.accept_button.pack(side="left")

        footer = app.style(tk.Frame(self.window), bg="BACKGROUND")
        footer.grid(row=2, column=0, sticky="ew", padx=16, pady=(10, 14))
        footer.columnconfigure(0, weight=1)
        self.progress_text = self.label(footer, bg="BACKGROUND", fg="MUTED", width=1)
        self.progress_text.grid(row=0, column=0, sticky="ew")
        self.percent = self.label(footer, bg="BACKGROUND", fg="ACCENT")
        self.percent.grid(row=0, column=1, padx=8)
        self.cancel_button = self.button(footer, "取消传输", self.cancel, warning=True)
        self.cancel_button.grid(row=0, column=2)
        self.done_button = self.button(footer, "关闭", self.close)
        self.done_button.grid(row=0, column=3, padx=(8, 0))
        self.track = app.style(tk.Frame(footer, height=5), bg="BORDER")
        self.track.grid(row=1, column=0, columnspan=4, sticky="ew", pady=(6, 0))
        self.progress = app.style(tk.Frame(self.track), bg="ACCENT")

        self.window.grab_set()
        self.render(self.state)
        if self.service and self.state.get("enabled") and not self.state.get("busy"):
            self.discover()
        self.timer = self.window.after(400, self.tick)

    def panel(self, row, sticky):
        card = self.app.style(tk.Frame(self.window, highlightthickness=1, padx=14, pady=10),
                              bg="PANEL", highlightbackground="BORDER")
        card.grid(row=row, column=0, sticky=sticky, padx=14, pady=(12 if row == 0 else 10, 0))
        return card

    def label(self, parent, text="", bg="PANEL", fg="TEXT", anchor="w", **options):
        return self.app.style(tk.Label(parent, text=text, anchor=anchor, **options), bg=bg, fg=fg)

    def check(self, parent, text, variable):
        return self.app.style(tk.Checkbutton(parent, text=text, variable=variable, cursor="hand2",
                                             command=self.configure, highlightthickness=1, anchor="w"),
                              bg="PANEL", fg="TEXT", selectcolor="BACKGROUND", disabledforeground="MUTED",
                              activebackground="PANEL", activeforeground="ACCENT",
                              highlightcolor="ACCENT", highlightbackground="PANEL")

    def button(self, parent, text, callback, primary=False, warning=False):
        button = self.app.style(tk.Button(parent, text=text, command=callback, padx=12, pady=6,
                                          borderwidth=0, relief="flat", cursor="hand2", takefocus=True,
                                          highlightthickness=1),
                                bg="PRIMARY" if primary else "BACKGROUND",
                                fg="ON_PRIMARY" if primary else "WARNING" if warning else "TEXT",
                                activebackground="HOVER", activeforeground="ON_HOVER",
                                highlightbackground="PRIMARY" if primary else "BORDER", highlightcolor="ACCENT",
                                disabledforeground="ON_PRIMARY" if primary else "MUTED")
        button.bind("<Return>", lambda _: button.invoke())
        return button

    def apply_palette(self):
        colors = self.app.colors
        if colors == self.colors:
            return
        self.colors = colors
        self.tree_style.configure("Lan.Treeview", background=colors.PANEL, fieldbackground=colors.PANEL,
                                  foreground=colors.TEXT, borderwidth=0, rowheight=32)
        self.tree_style.configure("Lan.Treeview.Heading", background=colors.BACKGROUND,
                                  foreground=colors.MUTED, relief="flat", padding=(4, 3))
        self.tree_style.map("Lan.Treeview.Heading", background=[("active", colors.BACKGROUND)])
        self.tree_style.map("Lan.Treeview", background=[("selected", colors.PRIMARY)],
                            foreground=[("selected", colors.ON_PRIMARY)])

    def call(self, callback):
        try:
            callback()
        except (OSError, RuntimeError, ValueError) as error:
            self.progress_text.configure(text=str(error))
            return False
        self.poll()
        return True

    def configure(self):
        if self.updating or not self.service:
            return
        if not self.call(lambda: self.service.configure(self.enabled.get(), self.share_data.get(),
                                                        self.auto_sync.get())):
            self.restore_checks()

    def restore_checks(self):
        self.enabled.set(bool(self.state.get("enabled")))
        self.share_data.set(bool(self.state.get("shareData")))
        self.auto_sync.set(bool(self.state.get("autoSync", True)))

    def selected_peer(self):
        selection = self.peers.selection()
        return selection[0] if selection else None

    def discover(self):
        self.call(lambda: self.service.discover(self.address.get().strip()))

    def pair(self):
        self.call(lambda: self.service.pair(self.selected_peer()))

    def confirm(self, accept):
        self.call(lambda: self.service.confirm(accept, self.state.get("pairingCode", "")))

    def fetch_data(self):
        self.call(lambda: self.service.fetch_data(self.selected_peer()))

    def sync(self):
        self.call(lambda: self.service.sync(self.selected_peer()))

    def forget(self):
        peer = self.selected_peer()
        if not peer:
            return
        name = self.peers.set(peer, "name")
        if self.app.confirm("解除配对", f"解除与「{name}」的配对？"):
            self.call(lambda: self.service.forget(peer))
        if not self.closed:
            self.window.grab_set()

    def cancel(self):
        self.call(self.service.cancel)

    def poll(self):
        if self.closed or not self.window.winfo_exists():
            return
        self.apply_palette()
        if self.service:
            try:
                state = self.service.state()
                if state != self.state or self.app.lan_error:
                    self.app.lan_error = None
                    self.render(state)
            except (OSError, RuntimeError, ValueError) as error:
                self.app.lan_error = str(error)
                self.progress_text.configure(text=self.app.lan_error)

    def tick(self):
        if not self.closed:
            self.poll()
            self.timer = self.window.after(400, self.tick)

    def render(self, state):
        self.updating = True
        self.state = state
        self.apply_palette()
        self.restore_checks()
        enabled = bool(self.service and state.get("enabled"))
        self.name.configure(text=state.get("name") or "OpenPAL4")
        self.status.configure(text=("本机地址  " + (state.get("address") or "等待网络连接"))
                              if enabled else "本机局域网服务未开启")
        peers = (state.get("peers") or []) if enabled else []
        rows = peer_rows(peers)
        if self.rows != rows:
            # Keep selection attached to the same device across rediscovery.
            # Progress updates must not reset the list's scroll position.
            for old in set(self.peers.get_children()) - {row[0] for row in rows}:
                self.peers.delete(old)
            for index, (identity, *values) in enumerate(rows):
                if self.peers.exists(identity):
                    self.peers.item(identity, values=values)
                    self.peers.move(identity, "", index)
                else:
                    self.peers.insert("", index, iid=identity, values=values)
            self.rows = rows
            self.count.configure(text=f"设备  {len(rows)}")
        if rows:
            self.empty.grid_remove()
        else:
            self.empty.grid()
            self.empty.configure(text=("尚未发现设备\n请在另一台设备上启用局域网，或输入对方 IP 查找。"
                                       if enabled else "启用局域网后，即可发现并配对同一网络内的设备。"))
        pending = state.get("pairingCode")
        if pending:
            self.devices.grid_remove()
            self.pairing.grid()
            self.partner.configure(text=f"与「{state.get('pairingName') or '未知设备'}」配对")
            self.code.configure(text=f"{pending[:3]}  {pending[3:]}")
        else:
            self.pairing.grid_remove()
            self.devices.grid()

        ratio, label = transfer_progress(state)
        self.percent.configure(text=label)
        if label:
            self.track.grid()
            self.progress.place(x=0, y=0, relwidth=ratio, relheight=1)
        else:
            self.track.grid_remove()
        self.progress_text.configure(text=self.app.lan_error or state.get("message") or
                                     ("请选择要连接的设备" if rows else "等待配对" if enabled else "局域网已关闭"))
        self.updating = False
        self.update_buttons()

    def update_buttons(self):
        if self.closed:
            return
        state = self.state
        enabled = bool(state.get("enabled")) and self.service is not None
        peer_id = self.selected_peer()
        peer = next((item for item in state.get("peers", []) if item.get("id") == peer_id), None)
        paired = bool(peer and peer.get("paired"))
        pending = bool(state.get("pairingCode"))
        busy = bool(state.get("busy")) or pending
        ready = enabled and not busy
        self.toggle.configure(state="normal" if self.service and not busy else "disabled")
        for control in (self.auto, self.share, self.address, self.discover_button):
            control.configure(state="normal" if ready else "disabled")
        self.pair_button.configure(state="normal" if ready and peer and not paired else "disabled")
        for button in (self.fetch_button, self.sync_button, self.forget_button):
            button.configure(state="normal" if ready and paired else "disabled")
            if paired and not busy:
                button.grid()
            else:
                button.grid_remove()
        if not paired and peer and not busy:
            self.pair_button.grid()
        else:
            self.pair_button.grid_remove()
        if busy and not pending:
            self.cancel_button.grid()
        else:
            self.cancel_button.grid_remove()
        # Pairing counts as busy. These two actions must still be available.
        self.accept_button.configure(state="normal" if enabled and pending else "disabled")
        self.reject_button.configure(state="normal" if enabled and pending else "disabled")

    def close(self):
        if self.closed:
            return
        self.closed = True
        self.window.after_cancel(self.timer)
        self.window.grab_release()
        self.window.destroy()
        self.app.lan_dialog = None
