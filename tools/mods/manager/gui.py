"""Local VK MOD manager: Tk frontend for native plan and engine/session APIs."""
import argparse
import json
from pathlib import Path
import queue
import sys
import threading
import tempfile
import tkinter as tk
from tkinter import filedialog, messagebox, simpledialog, ttk

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE.parent / "dev"))
from manager import Manager, ManagerError, atomic, file_digest, release_version
from works import Works
from engines import progress_summary
from handoff import local_entry_config, verified_game, bind_engine, rollback_engine, rollback_engine_base, recover_engine
from live_proposals import preview as preview_live_proposal, commit as commit_live_proposal, archive as archive_live_proposal, root_for as live_root_for, writer as live_writer, read as live_read
from selection import (toggle, choose_world, dependency_options, conflict_choices,
                       saved_choices, reopen_choice)


class DecisionDialog(simpledialog.Dialog):
    """Bounded modal: the target, competitors and full effects stay scrollable."""
    def __init__(self,parent,title,summary,labels):
        self.summary,self.labels=summary,labels
        super().__init__(parent,title)

    def body(self,frame):
        width=max(32,min(78,self.winfo_screenwidth()//13))
        detail=tk.Text(frame,width=width,height=6,wrap="char",relief="flat")
        scroll=ttk.Scrollbar(frame,command=detail.yview)
        detail.configure(yscrollcommand=scroll.set)
        detail.grid(row=0,column=0,sticky="nsew")
        scroll.grid(row=0,column=1,sticky="ns")
        detail.insert("1.0",self.summary)
        detail.configure(state="disabled")
        self.list=tk.Listbox(frame,width=width,height=min(7,len(self.labels)),exportselection=False)
        self.list.grid(row=1,column=0,sticky="nsew",pady=(6,0))
        for label in self.labels:self.list.insert("end",label)
        y=ttk.Scrollbar(frame,command=self.list.yview)
        x=ttk.Scrollbar(frame,command=self.list.xview,orient="horizontal")
        self.list.configure(yscrollcommand=y.set,xscrollcommand=x.set)
        y.grid(row=1,column=1,sticky="ns")
        x.grid(row=2,column=0,sticky="ew")
        ttk.Label(frame,text="取消不更改配置。全部检查通过后生效；可用「回退」恢复上一组合。",wraplength=width*8).grid(row=3,column=0,sticky="w")
        return self.list

    def buttonbox(self):
        row=ttk.Frame(self)
        btn=ttk.Button(row,text="验证并应用",command=self.ok,state="disabled")
        btn.pack(side="left")
        self.list.bind("<<ListboxSelect>>",lambda _:btn.configure(state="normal" if self.list.curselection() else "disabled"))
        ttk.Button(row,text="取消",command=self.cancel).pack(side="left",padx=5)
        row.pack(pady=6)
        self.bind("<Escape>",self.cancel)
        self.bind("<Return>",self.ok)

    def validate(self):return bool(self.list.curselection())
    def apply(self):self.result=self.list.curselection()[0]


def work_nodes(groups, enabled):
    nodes=[];membership={}
    for work_id, record in sorted(groups.items()):
        members=[item["id"] for item in record["current"]["packages"]]
        if not members or any(name in membership for name in members):
            raise ValueError("作品分片重复或为空")
        membership.update({name:work_id for name in members})
        status="已启用" if all(name in enabled for name in members) else "未启用" if not any(name in enabled for name in members) else "状态异常"
        nodes.append((work_id,record["current"]["version"],status))
    return nodes,membership

def family_profile(profile, families, owner=""):
    proposed=json.loads(json.dumps(profile)); choices={key:(owner or value) for key,value in families.items()}
    proposed.setdefault("resourceFamilies",{}).update(choices)
    per_key=proposed.get("resources",{})
    for key in list(per_key):
        if any(key.startswith(prefix) for prefix in choices):del per_key[key]
    return proposed


class App:
    def __init__(self, root, manager, engine_root, dev_session=None, manager_exe=None, data=None, ui=None):
        self.root = root; self.manager = manager; self.works = Works(manager); self.engine_root = Path(engine_root)
        self.dev_session = Path(dev_session) if dev_session else None
        self.manager_exe = manager_exe
        self.data = data
        self.ui = ui
        self.candidate = None; self.candidate_profile = None; self.queue = queue.Queue(); self.busy = False
        self.root.title("OpenPAL4 MOD 管理器 · 开发版")
        self.root.geometry("1080x720")
        self.status = tk.StringVar(value="选中扩展后启用或停用，返回启动器开始游戏")
        self.profile = tk.StringVar(value='{"base":"pal4.base","enabled":[]}')
        self.buttons = {}
        outer = ttk.Frame(root, padding=10); outer.pack(fill="both", expand=True)
        bar = ttk.Frame(outer); bar.pack(fill="x")
        for label, action in [("合并游戏设置", self.merge_live_settings), ("归档游戏设置", self.archive_live_settings), ("检查基础更新", self.check_base_update), ("基础回退", self.rollback_base), ("信任作者", self.trust), ("导入包", self.install), ("导入作品", self.install_work), ("卸载包", self.uninstall), ("作品回退", self.rollback_work), ("整套来源", self.choose_work_source), ("修复内容块", self.repair_signed_blocks), ("存储统计", self.storage_report), ("刷新", self.refresh),
                              ("启用", self.toggle_selected), ("回退", self.rollback),
                              ("停用扩展", self.disable), ("试玩入口", self.launch_trial), ("详情", self.diagnose),
                              ("导出资料", self.export_documents), ("高级配置", self.advanced)]:
            if self.buttons and len(self.buttons)%7==0:
                bar = ttk.Frame(outer); bar.pack(fill="x")
            button = ttk.Button(bar, text=label, command=action); button.pack(side="left", padx=2); self.buttons[label] = button
        line = self.line = ttk.Frame(outer)
        ttk.Label(line, text="配置 JSON").pack(side="left")
        ttk.Entry(line, textvariable=self.profile).pack(side="left", fill="x", expand=True, padx=6)
        ttk.Button(line, text="预演", command=self.preview).pack(side="left")
        ttk.Button(line, text="应用配置", command=self.apply).pack(side="left")
        split = ttk.Panedwindow(outer, orient="vertical"); split.pack(fill="both", expand=True)
        table = ttk.Frame(split); split.add(table, weight=2)
        self.split = split
        self.packages = ttk.Treeview(table, columns=("state","version", "author", "source"), show="tree headings", selectmode="browse")
        self.packages.heading("state", text="状态")
        self.packages.column("state", width=75, stretch=False)
        self.packages.heading("#0", text="已安装 ID"); self.packages.heading("version", text="版本")
        self.packages.heading("author", text="作者"); self.packages.heading("source", text="来源")
        self.packages.column("#0", width=240); self.packages.column("version", width=90)
        self.packages.column("author", width=150); self.packages.column("source", width=340)
        scroll = ttk.Scrollbar(table, orient="vertical",command=self.packages.yview)
        scroll.pack(side="right",fill="y")
        self.packages.configure(yscrollcommand=scroll.set)
        self.packages.pack(side="left",fill="both", expand=True)
        self.packages.bind("<<TreeviewSelect>>", self.selected)
        self.packages.bind("<Double-1>", lambda event:self.diagnose() if self.packages.identify_row(event.y) else None)
        lower = ttk.Frame(split); split.add(lower, weight=3)
        extra = ttk.Frame(lower); extra.pack(fill="x")
        ttk.Button(extra, text="离线移植目录", command=self.collection).pack(side="left", padx=2)
        for label, action in [("引擎状态", self.engines), ("信任引擎", self.engine_trust), ("安装引擎", self.engine_install),
                              ("试启引擎", self.engine_activate), ("恢复引擎", self.engine_recover),
                              ("开发会话", self.session_inspect), ("调用轨迹", self.trace)]:
            ttk.Button(extra, text=label, command=action).pack(side="left", padx=2)
        self.output = tk.Text(lower, wrap="word", height=16); self.output.pack(fill="both", expand=True, pady=5)
        ttk.Label(outer, textvariable=self.status).pack(anchor="w")
        root.after(50, self._drain)
        self.refresh()

    def export_documents(self):
        selection = self.packages.selection()
        package = selection[0] if selection else ""
        row = self.manager.status()["installed"].get(package)
        if not row:
            self.status.set("请先选择已安装的资料包。")
            return
        sha = row["sha256"]
        path = filedialog.asksaveasfilename(parent=self.root, title="导出资料到新 ZIP",
                                           initialfile=f"{package}-{sha[:8]}.zip", defaultextension=".zip",
                                           filetypes=[("ZIP 压缩包", "*.zip")])
        if path:
            self.work("导出资料", lambda: self.manager.export_documents(package, sha, path))

    def advanced(self):
        if self.line.winfo_manager(): self.line.pack_forget()
        else: self.line.pack(fill="x",pady=6,before=self.split)

    def selected(self, event=None):
        selection = self.packages.selection()
        state = self.packages.set(selection[0],"state") if selection else ""
        label = {"已启用": "停用", "其他世界": "切换世界"}.get(state, "启用")
        self.buttons["启用"].configure(text=label,
                                     state="normal" if state in ("已启用","未启用","其他世界") else "disabled")
        self.buttons["整套来源"].configure(text="整套来源" if self._selected_work() else "冲突选择")

    def load_active_profile(self):
        active = self.manager.status()["planned"]
        if active:
            path = self.manager.root / "generations" / active / "profile.json"
            self.profile.set(json.dumps(json.loads(path.read_text(encoding="utf-8")), ensure_ascii=False))

    def _drain(self):
        try:
            while True:
                ok, title, value, callback = self.queue.get_nowait()
                self.busy = False
                self.status.set(title + ("完成" if ok else "失败"))
                if not ok or not getattr(callback,"decision_only",False):
                    self.show({"operation": title, "ok": ok, "data" if ok else "error": value})
                if callback:
                    try: callback(value)
                    except Exception as exc: self.show({"error":str(exc)})
        except queue.Empty:
            pass
        self.root.after(50, self._drain)

    def show(self, value):
        self.output.delete("1.0", "end")
        self.output.insert("1.0", json.dumps(value, ensure_ascii=False, indent=2, default=str))

    def work(self, title, operation, callback=None, failed=None):
        if self.busy:
            self.status.set("已有操作进行中")
            return
        self.busy = True; self.status.set(title + "进行中…")
        def run():
            try: self.queue.put((True, title, operation(), callback))
            except Exception as exc:
                self.queue.put((False, title, getattr(exc, "diagnostic", {"message": str(exc)}), failed))
        threading.Thread(target=run, daemon=True).start()

    def refresh(self):
        state = self.manager.status()
        self.load_active_profile()
        profile = self._profile() if state["planned"] else {}
        enabled = set(profile.get("enabled",[]))
        selection = self.packages.selection()
        top = self.packages.yview()[0]
        self.packages.delete(*self.packages.get_children())
        groups=self.manager._state().get("works", {})
        nodes,self.work_members=work_nodes(groups,enabled)
        for work_id, version, status in nodes:
            self.packages.insert("", "end", iid="work:"+work_id, text="作品 · "+work_id,
                                 values=(status,version,"", "点击展开分片"),open=False)
        for package, row in sorted(state["installed"].items()):
            status = ("基础包" if package == profile.get("base") else "其他世界" if row.get("role") == "base"
                      else "已启用" if package in enabled else "未启用")
            owner=self.work_members.get(package)
            self.packages.insert("work:"+owner if owner else "", "end", iid=package, text=(row["name"]+" · "+package if row.get("name") else package),
                                 values=(status,row["version"], row.get("authorCredit",row["author"]), row.get("source", "")))
        if selection and self.packages.exists(selection[0]): self.packages.selection_set(selection[0])
        self.packages.yview_moveto(top)
        self.selected()
        self.show({"基础包": profile.get("base"), "已启用扩展":sorted(enabled),
                   "引擎":(state.get("binding") or {}).get("slot"), "已安装": len(state["installed"]),
                   **progress_summary(self.engine_root, state.get("binding"))})

    def trust(self):
        author = simpledialog.askstring("作者信任", "作者 ID", parent=self.root)
        if not author: return
        prefixes = simpledialog.askstring("作者信任", "准确包 ID，或以点结尾的作者前缀（多个前缀以逗号分隔）", parent=self.root)
        key = simpledialog.askstring("作者信任", "已独立核对的 Ed25519 公钥（64 位十六进制）", parent=self.root)
        if not prefixes or not key: return
        if not prefixes.endswith(".") and "," not in prefixes:
            self.work("信任指定包",lambda:self.manager.trust_package(author,prefixes.strip(),key))
            return
        self.work("信任作者", lambda: self.manager.trust_author(author, [x.strip() for x in prefixes.split(",")], key))

    def archive_live_settings(self):
        def prepare():
            store=self._engine_store();root=live_root_for(self.manager,store)
            with live_writer(root):proposal=live_read(root)
            return root,proposal
        def confirm(value):
            root,proposal=value
            if not messagebox.askyesno("归档游戏设置？","不应用这批设置；将保存在管理器私有历史。",parent=self.root):return
            self.work("归档游戏设置",lambda:archive_live_proposal(self.manager,self._engine_store(),root,proposal),lambda _:self.refresh())
        self.work("检查游戏设置",prepare,confirm)

    def merge_live_settings(self):
        def prepare():
            root,proposal,candidate=preview_live_proposal(self.manager,self._engine_store())
            return {"root":root,"proposal":proposal,"candidate":candidate}
        def confirm(value):
            proposal=value["proposal"]
            message="来源与设置：\n"+json.dumps({k:v["edits"] for k,v in proposal["owners"].items()},ensure_ascii=False)+"\n\n重新验证签名及锁；冲突时保留原设置与提案。"
            if not messagebox.askyesno("合并游戏实时设置？",message,parent=self.root):return
            self.work("合并游戏设置",lambda:commit_live_proposal(self.manager,self._engine_store(),
                value["root"],proposal,value["candidate"],self.commit),lambda _:self.invalidate_candidate())
        self.work("检查游戏设置",prepare,confirm)

    def check_base_update(self):
        directory = filedialog.askdirectory(parent=self.root, title="选择已下载的官方离线目录")
        if not directory: return
        profile = self._profile(); package = profile.get("base")
        if not package:
            self.show({"error":"当前配置没有基础包"}); return
        def inspect():
            state=self.manager._state(); old=state["installed"].get(package)
            if not old or old.get("role") != "base": raise ValueError("当前基础包不可用")
            folder=Path(directory).resolve(strict=True)
            index=json.loads((folder/"index.json").read_text(encoding="utf-8"))
            entries=[r for r in index.get("packages",[]) if r.get("id")==package]
            if len(entries)!=1: raise ValueError("目录未提供唯一的当前基础包")
            row=entries[0]
            if row.get("key")!=old["key"]: raise ValueError("目录签名者不同；不会覆盖您的基础包")
            source=folder/"packages"/(package+".p4mod")
            if source.is_symlink() or not source.is_file(): raise ValueError("基础包路径无效")
            sha=file_digest(source)
            if sha!=row.get("sha256"): raise ValueError("目录摘要与包不一致")
            with tempfile.TemporaryDirectory(dir=self.manager.root) as temp:
                trust=Path(temp)/"trust.json"; atomic(trust,{package:old["key"]})
                signed=self.manager._call("inspect",source,trust)
            if signed.get("id")!=package or signed.get("role")!="base" or signed.get("version")!=row.get("version"):
                raise ValueError("签名包和目录声明不一致")
            if sha==old["sha256"]: return {"same":True,"version":old["version"]}
            if release_version(signed["version"])<=release_version(old["version"]):
                raise ValueError("不是严格更新版本；同版本不同内容或降级不能覆盖")
            return {"same":False,"id":package,"old":old,"new":signed["version"],"sha256":sha,"path":str(source)}
        def present(candidate):
            if candidate["same"]:
                messagebox.showinfo("检查基础更新", "当前已是此目录中的版本。", parent=self.root); return
            old=candidate["old"]
            if not messagebox.askyesno("发现基础包新版", "当前版本 %s → %s\n签名者未改变，确认安装？\n安装不自动更改正在使用的配置；之后需预演并应用，可回退原配置。" % (old["version"],candidate["new"]),parent=self.root): return
            def install():
                current=self.manager._state()["installed"].get(candidate["id"])
                if current!=old: raise ValueError("已安装版本已变，请重新检查")
                return self.manager.install_batch([{"author":old["author"],"id":candidate["id"],"path":candidate["path"],
                    "sha256":candidate["sha256"],"version":candidate["new"],"source":"offline:"+directory}])
            self.work("安装基础包更新",install,lambda _: (self.invalidate_candidate(),messagebox.showinfo("已安装", "请预演并应用当前配置；需要撤销时使用基础回退。",parent=self.root)))
        self.work("核验基础包更新",inspect,present)

    def rollback_base(self):
        if not messagebox.askyesno("回退基础包", "恢复上一配置的基础包与锁；保留存档。继续？",parent=self.root): return
        def restore():
            return rollback_engine_base(self.manager,self._engine_store()) if self.manager.status().get("binding") else self.manager.rollback_base()
        self.work("回退基础包", restore, lambda _:self.invalidate_candidate())

    def collection(self):
        import offline_collection
        directory = filedialog.askdirectory(parent=self.root, title="选择离线移植目录（含 index.json 和 packages）")
        if directory:
            rows = {}
            def read_index():
                rows.update(offline_collection.load(directory))
                return {"未验签目录项目": len(rows)}
            self.work("读取离线目录", read_index, lambda _: offline_collection.picker(self, directory, rows))

    def install(self):
        path = filedialog.askopenfilename(parent=self.root, title="选择已签名 .p4mod", filetypes=[("MOD 包", "*.p4mod")])
        if not path: return
        author = simpledialog.askstring("导入包", "已信任作者 ID", parent=self.root)
        package = simpledialog.askstring("导入包", "包 ID", parent=self.root)
        if not author or not package: return
        self.work("导入包", lambda: self.manager.install_batch([{"author": author, "id": package,
                     "path": path, "source": "本地导入"}]), lambda _: self.refresh())

    def _selected_work(self):
        selected=self.packages.selection()
        if not selected: return None
        node=selected[0]
        return node[5:] if node.startswith("work:") else self.work_members.get(node)

    def install_work(self):
        paths=filedialog.askopenfilenames(parent=self.root,title="选择作品全部签名分片",filetypes=[("MOD 包","*.p4mod")])
        if not paths: return
        author=simpledialog.askstring("导入作品","已信任作者 ID；文件名必须等于包 ID",parent=self.root)
        if not author:return
        entries=[{"id":Path(path).stem,"path":path} for path in paths]
        self.work("导入作品",lambda:self.works.import_entries(author,entries),lambda _:self.refresh())

    def rollback_work(self):
        work=self._selected_work()
        if not work:return
        if not messagebox.askyesno("作品版本回退","将整个作品恢复到上一版本，保留存档。继续？",parent=self.root):return
        try: profile=self._profile()
        except ValueError as error:self.show({"error":str(error)});return
        def rollback_and_apply():
            self.works.rollback(work)
            # Installed snapshots change first; runtime remains on its old lock
            # until this independently verified candidate is committed.
            try: return self.commit(self.manager.preview(profile))
            except Exception as failure:
                try: self.works.rollback(work)
                except Exception as recovery: raise RuntimeError(f"作品回退失败：{failure}；恢复安装索引也失败：{recovery}") from failure
                raise
        self.work("回退作品并应用",rollback_and_apply,lambda _:self.invalidate_candidate())

    def choose_work_source(self):
        work=self._selected_work()
        if not work:
            if self.busy:return
            self.load_active_profile()
            current=self._profile()
            choices=saved_choices(current)
            if not choices:
                messagebox.showinfo("冲突选择","尚未指定单项来源。唯一实现和单个基础覆盖由引擎自动选择；整套作品请先选中该作品。",parent=self.root)
                return
            selected=DecisionDialog(self.root,"重选冲突来源",
                "选择要重新解析的一项。若仍有冲突，会要求重新选择；只有一个实现时将自动采用。其余选择和启用状态不变。",
                [row[0] for row in choices]).result
            if selected is not None:self.submit(reopen_choice(current,*choices[selected][1:]))
            return
        owner=simpledialog.askstring("整套资源来源","留空使用本作品；或输入竞争包 ID（例如另一个整套作品）",parent=self.root,initialvalue="")
        if owner is None:return
        try: profile=self._profile()
        except ValueError as error:self.show({"error":str(error)});return
        def prepare():
            return family_profile(profile,self.works.families(work),owner)
        self.work("准备整套来源",prepare,lambda value:self.submit(value))

    def storage_report(self):
        from storage import report
        self.work("核验内容库和回退引用",lambda:report(self.manager,self._engine_store()))

    def repair_signed_blocks(self):
        from block_distribution import repair
        selection=self.packages.selection()
        if not selection or selection[0].startswith("work:"):
            self.show({"error":"请选择一个已安装包或作品的具体分片"});return
        package=selection[0];row=self.manager._state()["installed"].get(package)
        if not row:self.show({"error":"安装包已变化"});return
        index=filedialog.askopenfilename(parent=self.root,title="选择作者签名的 blocks.json",filetypes=[("JSON 索引","*.json")])
        if not index:return
        signature=filedialog.askopenfilename(parent=self.root,title="选择对应的 64 字节 .sig 签名")
        if not signature:return
        if not messagebox.askyesno("下载并修复内容块","将验证签名与包内块清单，并从签名索引的 HTTPS 地址下载缺失或损坏内容。继续？",parent=self.root):return
        def operation():
            raw=Path(index).read_bytes();sig=Path(signature).read_bytes()
            return repair(self.manager,row["author"],self.manager.root/"store"/(row["sha256"]+".p4mod"),raw,sig)
        self.work("验证并修复内容块",operation,lambda _:self.refresh())

    def _profile(self):
        value = json.loads(self.profile.get())
        if not isinstance(value, dict): raise ValueError("配置必须是 JSON 对象")
        return value

    def uninstall(self):
        selection = self.packages.selection()
        if not selection: self.show({"error": "请选择已安装包"}); return
        package = selection[0]
        work=self._selected_work()
        if work:
            if messagebox.askyesno("卸载作品", "卸载整个作品所有分片，保留存档和历史内容。继续？", parent=self.root):
                self.work("卸载作品",lambda:self.works.uninstall(work),lambda _:self.refresh())
            return
        if not messagebox.askyesno("卸载包", "移除安装索引，保留存档、设置和历史内容。继续？", parent=self.root): return
        self.work("卸载包", lambda: self.manager.uninstall(package), lambda _: self.refresh())

    def preview(self):
        try: profile = self._profile()
        except (ValueError, KeyError) as exc: self.show({"error": str(exc)}); return
        def done(value):
            self.candidate = value
            self.candidate_profile = profile
        self.work("预演", lambda: self.manager.preview(profile), done)

    def apply(self):
        if not self.candidate: self.show({"error": "请先成功预演"}); return
        try:
            if self._profile() != self.candidate_profile: raise ValueError("配置已修改，请重新预演")
        except ValueError as exc:
            self.show({"error": str(exc)}); return
        candidate = self.candidate
        self.work("应用配置", lambda: self.commit(candidate), lambda _: self.invalidate_candidate())

    def commit(self, candidate):
        binding = self.manager.status().get("binding")
        if binding:
            return bind_engine(self.manager,self._engine_store(),binding["slot"],candidate=candidate)
        return self.manager.activate(candidate)

    def toggle_selected(self):
        selection = self.packages.selection()
        if not selection or self.busy: return
        self.load_active_profile()
        try:
            package = selection[0]
            work=self._selected_work()
            if work:
                enabled=all(item["id"] in self._profile().get("enabled",[]) for item in self.manager._state()["works"][work]["current"]["packages"])
                profile=self._profile()
                self.work("准备作品配置",lambda:self.works.profile(profile,work,not enabled),lambda value:self.submit(value))
                return
            installed = self.manager.status()["installed"]
            if installed[package].get("role") == "base":
                proposed = choose_world(self._profile(), package, installed)
                if messagebox.askyesno("切换世界", f"切换到 {package}？将停用当前扩展并使用此世界和作者专属的存档分支。", parent=self.root):
                    self.submit(proposed)
            else:
                self.submit(toggle(self._profile(), package))
        except (ValueError, KeyError, TypeError) as exc:
            self.show({"error": str(exc)})

    def submit(self, profile):
        def choose(target, items):
            i=DecisionDialog(self.root,"同时启用依赖",target,items).result
            return items[i] if i is not None else None
        def rejected(error):
            cause=error.get("cause") or {}
            if cause.get("code") in ("dependency.missing", "provider.missing"):
                def dependency_catalog():
                    state = self.manager._state(); catalog = {}
                    field = cause.get("field", "")
                    exact = field.removeprefix("requires.packages.") if cause.get("code") == "dependency.missing" else None
                    # The host verifies signed manifests. Full works must be read as a unit.
                    ids = set(state["installed"]) if exact is None else {exact}
                    for record in state.get("works", {}).values():
                        members = {row["id"] for row in record["current"]["packages"]}
                        if ids & members: ids |= members
                    for package in sorted(ids):
                        row = state["installed"].get(package)
                        if not row: continue
                        path = self.manager.root / "store" / (row["sha256"] + ".p4mod")
                        if file_digest(path) != row["sha256"]: raise ValueError("安装包摘要已变化：" + package)
                        with tempfile.TemporaryDirectory(dir=self.manager.root) as temp:
                            trust = Path(temp) / "trust.json"; atomic(trust, {package: row["key"]})
                            catalog[package] = self.manager._call("inspect", path, trust)
                    return dependency_options(profile, error, catalog, state.get("works", {}))
                def dependency_selected(options):
                    if not options:
                        self.show({"error": error, "message": "没有找到已安装且已验签的候选，请先安装兼容依赖。"}); return
                    selected = choose("需要依赖：" + cause.get("field", "") + "\n候选将再次由宿主检查版本与冲突", [x["label"] for x in options])
                    if selected is not None:
                        self.submit(options[[x["label"] for x in options].index(selected)]["profile"])
                self.work("检查已安装依赖", dependency_catalog, dependency_selected)
                return
            if cause.get("code") not in ("package.conflict","provider.choice","resource.choice","replacement.choice"):
                return
            def options():
                # Re-read verified, enabled package manifests in this worker;
                # never hash or verify large packages on the Tk thread.
                state=self.manager._state();catalog={}
                for package in set(profile.get("enabled",[])) | {profile.get("base")}:
                    record=state["installed"].get(package)
                    if not record: continue
                    path=self.manager.root/"store"/(record["sha256"]+".p4mod")
                    if file_digest(path)!=record["sha256"]: raise ValueError("安装包摘要已变化："+package)
                    with tempfile.TemporaryDirectory(dir=self.manager.root) as temp:
                        trust=Path(temp)/"trust.json";atomic(trust,{package:record["key"]})
                        catalog[package]=self.manager._call("inspect",path,trust)
                return conflict_choices(profile,error,catalog)
            def resolved(decision):
                if not decision:
                    self.show({"error":error,"message":"没有可用的安全取舍，原配置未改变。"})
                    return
                title,summary,items=decision
                selected=DecisionDialog(self.root,title,summary,[row[0] for row in items]).result
                if selected is not None and items[selected][1]!=profile:self.submit(items[selected][1])
                else:
                    self.status.set("未更改当前配置")
                    self.show({"冲突":summary,"状态":"未更改当前配置"})
            resolved.decision_only=True  # do not dump all candidate profiles in the JSON panel
            self.work("检查冲突来源",options,resolved)
        def validate():
            state=self.manager._state()
            active=state["active"]
            candidate=self.manager.preview(profile)
            candidate["expectedActive"]=active
            if active:
                previous=self.manager.root/"generations"/active
                if (profile==json.loads((previous/"profile.json").read_bytes())
                        and candidate["installed"]==json.loads((previous/"installed.json").read_bytes())
                        and candidate["plan"]["lock"]==json.loads((previous/"lock.json").read_bytes())):
                    return {"unchanged":True}
            return self.commit(candidate)
        self.work("更新扩展",validate,
                  lambda _:self.invalidate_candidate(),rejected)

    def invalidate_candidate(self):
        self.candidate = self.candidate_profile = None
        self.refresh()

    def rollback(self):
        def restore():
            state=self.manager._state()
            active,previous=state.get("active"),state.get("previous")
            if active and previous:
                current=self.manager.root/"generations"/active
                prior=self.manager.root/"generations"/previous
                p=json.loads((current/"profile.json").read_text(encoding="utf-8"))
                q=json.loads((prior/"profile.json").read_text(encoding="utf-8"))
                base=p.get("base")
                a=json.loads((current/"installed.json").read_text(encoding="utf-8"))
                b=json.loads((prior/"installed.json").read_text(encoding="utf-8"))
                if base and q.get("base")==base and base in a and base in b and a[base]["sha256"]!=b[base]["sha256"]:
                    return rollback_engine(self.manager,self._engine_store()) if state.get("binding") else self.manager.rollback_base()
            return rollback_engine(self.manager,self._engine_store()) if state.get("binding") else self.manager.rollback()
        self.work("回退配置",restore,lambda _:self.invalidate_candidate())

    def disable(self):
        try:
            existing = self._profile()
            profile = {"base": existing["base"], "enabled": []}
            if "capabilities" in existing: profile["capabilities"] = existing["capabilities"]
        except (ValueError, KeyError) as exc: self.show({"error": str(exc)}); return
        if not messagebox.askyesno("停用扩展", "仅修改计划配置，保留包、设置和存档。继续？", parent=self.root): return
        self.profile.set(json.dumps(profile, ensure_ascii=False))
        def apply_disabled():
            candidate = self.manager.preview(profile)
            return self.commit(candidate)
        self.work("停用扩展", apply_disabled, lambda _: self.invalidate_candidate())

    def launch_trial(self):
        from launch_trial import list_trials, run
        from handoff import _generation
        from trials import preview
        def select(rows):
            if not rows:
                self.show({"message":"当前已启用作品没有签名试玩入口"});return
            labels=[str(row.get("name",row["id"]))+" · "+row["package"] for row in rows]
            prompt="\n".join(f"{i+1}. {label}" for i,label in enumerate(labels))
            index=simpledialog.askinteger("选择试玩",prompt+"\n\n使用独立新存档，取消不启动",minvalue=1,maxvalue=len(labels),parent=self.root)
            if index is None:return
            item=rows[index-1]
            def confirm(image):
                window=None
                if image is not None:
                    try:
                        import base64
                        window=tk.Toplevel(self.root);window.title("试玩预览")
                        picture=tk.PhotoImage(data=base64.b64encode(image))
                        if picture.width()>800 or picture.height()>500:
                            scale=max((picture.width()+799)//800,(picture.height()+499)//500);picture=picture.subsample(scale,scale)
                        label=ttk.Label(window,image=picture);label.image=picture;label.pack()
                    except (tk.TclError,ValueError) as error:
                        if window:window.destroy()
                        self.show({"error":"预览图解码失败："+str(error)});return
                accepted=messagebox.askyesno("启动试玩",str(item.get("instructions") or item.get("description") or item["name"])+"\n\n将新建独立存档并启动已验证引擎。",parent=window or self.root)
                if window:window.destroy()
                if accepted:self.work("运行试玩",lambda:run(self.manager,self._engine_store(),item["package"],item["id"],data=self.data,manager_exe=self.manager_exe,ui=self.ui))
            if not item.get("preview"):confirm(None);return
            def load():
                import tempfile
                root,_=_generation(self.manager,self.manager._state().get("active"))
                with tempfile.TemporaryDirectory(dir=self.manager.root) as tmp:
                    path=preview(self.manager.host,root,item["package"],item["id"],Path(tmp)/"preview.png")
                    return path.read_bytes()
            self.work("读取签名预览",load,confirm)
        self.work("查询试玩入口",lambda:list_trials(self.manager),select)

    def diagnose(self):
        selection = self.packages.selection(); state = self.manager.status()
        selected = selection[0] if selection else None
        report = {"selected": selected, "source": state["installed"].get(selected),
                  "planned": state["planned"], "runtimeLoaded": None,
                  "execution": "未知；预演和探针不代表实际命中",
                  "preview": self.candidate["plan"] if self.candidate else None}
        if not self.dev_session:
            self.show(report); return
        def inspect():
            reply = self._session("session.inspect")
            return {**report, "session": reply, "execution": "会话锁可查；是否实战命中未知"}
        self.work("来源诊断", inspect)

    def _engine_store(self):
        from engines import EngineStore
        return EngineStore(self.engine_root)

    def engines(self): self.work("引擎状态", lambda: self._engine_store().status())

    def engine_trust(self):
        publisher = simpledialog.askstring("原生引擎作者", "来源 owner/repository", parent=self.root)
        if not publisher: return
        key = simpledialog.askstring("原生引擎作者", "已独立核对的 Ed25519 公钥", parent=self.root)
        if not key: return
        if not messagebox.askyesno("原生引擎风险", "原生代码具有当前用户权限。仅信任已独立核对的作者。继续？", parent=self.root): return
        self.work("信任引擎", lambda: self._engine_store().trust(publisher, key, accept_native=True))

    def engine_install(self):
        manifest = filedialog.askopenfilename(parent=self.root, title="选择签名引擎清单")
        if not manifest: return
        signature = filedialog.askopenfilename(parent=self.root, title="选择清单签名")
        if not signature: return
        self.work("安装引擎", lambda: self._engine_store().install(manifest, signature))

    def engine_activate(self):
        slot = simpledialog.askstring("试启引擎", "引擎槽 ID", parent=self.root)
        if not slot: return
        state = self.manager.status()
        if not state["planned"]: self.show({"error": "请先应用计划配置锁"}); return
        if not messagebox.askyesno("原生引擎风险", "原生引擎具有当前用户权限，私有分支不是系统沙箱。继续试启？", parent=self.root): return
        self.work("试启引擎", lambda: bind_engine(self.manager,self._engine_store(),slot),lambda _:self.invalidate_candidate())

    def engine_recover(self):
        self.work("恢复引擎",lambda:recover_engine(self.manager,self._engine_store()),lambda _:self.invalidate_candidate())

    def _session(self, method):
        if not self.dev_session: raise ValueError("未配置开发会话目录")
        from protocol import Channel
        reply = Channel(self.dev_session).send(method, {})
        if not reply.get("ok"): raise RuntimeError(json.dumps(reply.get("error"), ensure_ascii=False))
        return reply

    def session_inspect(self): self.work("开发会话", lambda: self._session("session.inspect"))
    def trace(self): self.work("调用轨迹", lambda: self._session("trace.explain"))


def self_test(root, options):
    """Exercise actual Tk widgets and real native host on fresh private files."""
    fixture = options.fixture.resolve(strict=True); output = options.output.resolve()
    if output.exists(): raise ValueError("self-test output must not exist")
    output.mkdir(parents=True)
    manager = Manager(output / "manager", options.host)
    app = App(root, manager, output / "engines", options.dev_session)
    trust = json.loads((fixture / "trust.json").read_text(encoding="utf-8"))
    profile = json.loads((fixture / "profile.json").read_text(encoding="utf-8"))
    if any(str(control.cget("text")) == "启动游戏" for control in app.buttons.values()):
        raise RuntimeError("gameplay must be launched from Launcher only")
    entries = []
    for package, key in trust.items():
        author = "offline." + key
        manager.trust_package(author, package, key)
        entries.append({"author": author, "id": package, "path": fixture / "library" / (package + ".p4mod")})
    manager.install_batch(entries, approved_authors=list({e["author"] for e in entries}))
    app.buttons["刷新"].invoke(); root.update_idletasks(); root.update()
    if not app.packages.get_children(): raise RuntimeError("package table is empty")
    app.packages.selection_set(app.packages.get_children()[0])
    saved_session = app.dev_session; app.dev_session = None
    app.buttons["详情"].invoke(); app.dev_session = saved_session
    diagnostic = json.loads(app.output.get("1.0", "end"))
    if not diagnostic.get("source"): raise RuntimeError("selected source not displayed")
    first = manager.preview(profile); manager.activate(first)
    disabled = {"base": profile["base"], "enabled": []}
    if "capabilities" in profile: disabled["capabilities"] = profile["capabilities"]
    second = manager.preview(disabled); manager.activate(second); manager.rollback()
    app.refresh()
    app.packages.selection_set(profile["base"]); app.selected()
    if str(app.buttons["启用"].cget("state")) != "disabled":
        raise RuntimeError("base package can be disabled")
    worlds = [key for key, row in manager.status()["installed"].items()
              if key != profile["base"] and row.get("role") == "base"]
    for other in worlds:
        app.packages.selection_set(other); app.selected()
        if str(app.buttons["启用"].cget("text")) != "切换世界":
            raise RuntimeError("alternate base not selectable")
    # Exercise the same asynchronous widgets used by the player, without
    # opening any message boxes or running the game.
    toggled = None
    if "demo.power" in trust and not profile.get("enabled"):
        import time
        toggled = "demo.power"
        app.packages.selection_set(toggled); app.selected()
        for expected in ("已启用", "未启用"):
            app.buttons["启用"].invoke()
            deadline = time.monotonic() + 90
            while app.busy and time.monotonic() < deadline:
                root.update()
                time.sleep(.01)
            if app.busy or app.packages.set(toggled,"state") != expected:
                raise RuntimeError("failed widget toggle: " + app.output.get("1.0","end"))
    report = {"worldChoices":worlds,"widgetToggle":toggled, "installed": list(manager.status()["installed"]), "first": first["plan"]["lockSha256"],
              "disabled": second["plan"]["lockSha256"], "afterRollback": manager.status(),
              "widgetRows": list(app.packages.get_children()), "sourceDiagnostic": diagnostic,
              "engineStatus": app._engine_store().status()}
    if options.dev_session:
        report["session"] = app._session("session.inspect")
        report["trace"] = app._session("trace.explain")
    (output / "gui-self-test.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps(report, ensure_ascii=False))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", type=Path)
    parser.add_argument("--manager-root", type=Path)
    parser.add_argument("--engine-root", type=Path)
    parser.add_argument("--dev-session", type=Path)
    parser.add_argument("--data", type=Path)
    parser.add_argument("--managed-play",action="store_true",help="Launcher only: start the verified active engine")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--fixture", type=Path)
    parser.add_argument("--output", type=Path)
    options = parser.parse_args()
    local_ui = None
    if options.managed_play and (options.self_test or (options.data and not options.data.is_absolute())):
        parser.error("invalid launcher arguments")
    if not options.host and not options.self_test:
        # The game settings page passes no package-controlled arguments.
        # A packaged executable uses only its own adjacent local config.
        if not getattr(sys, "frozen", False): parser.error("--host required outside packaged entry")
        config = local_entry_config(Path(sys.executable).resolve().with_name("manager-launch.json"))
        options.host = Path(config["host"]); options.manager_root = Path(config["managerRoot"])
        options.engine_root = Path(config["engineRoot"])
        local_ui = config.get("ui")
        if not options.managed_play:
            options.data = Path(config["data"]) if config.get("data") else None
        options.dev_session = Path(config["devSession"]) if config.get("devSession") else None
    if options.self_test and (not options.host or not options.fixture or not options.output): parser.error("--self-test requires --fixture and --output")
    if not options.self_test and (not options.manager_root or not options.engine_root): parser.error("--manager-root and --engine-root required")
    if options.managed_play:
        from engines import EngineStore
        try:
            manager = Manager(options.manager_root, options.host)
            verified_game(manager,EngineStore(options.engine_root),
                          manager_exe=Path(sys.executable).resolve() if getattr(sys,"frozen",False) else None,
                          data=options.data, require_data=True, ui=local_ui)
        except Exception as error:
            detail = json.dumps(getattr(error,"diagnostic",str(error)),ensure_ascii=False,default=str)
            if not getattr(sys,"frozen",False): raise
            messagebox.showerror("无法启动游戏","配置或引擎验证失败，未回落到无 MOD 启动。\n"+detail)
            raise SystemExit(1)
        return
    root = tk.Tk()
    if options.self_test:
        root.withdraw()
        try:
            self_test(root, options)
        except Exception:
            if not getattr(sys, "frozen", False):
                raise
            import traceback
            if options.output.is_dir() and not (options.output / "self-test-error.txt").exists():
                (options.output / "self-test-error.txt").write_text(traceback.format_exc(), encoding="utf-8")
            raise SystemExit(1)
        finally:
            root.destroy()
    else:
        App(root, Manager(options.manager_root, options.host), options.engine_root, options.dev_session,
            Path(sys.executable).resolve() if getattr(sys, "frozen", False) else None, options.data, local_ui)
        root.mainloop()


if __name__ == "__main__":
    main()
