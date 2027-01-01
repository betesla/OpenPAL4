"""Bounded local assemble.py selection. The index locates files, never establishes trust."""
from pathlib import Path
import json
import re

CREDIT = "PAL4 VK 社区移植（本地测试签名）"
MAX_COUNT, MAX_BYTES = 160, 512 << 20


def require(condition, message):
    if not condition:
        raise ValueError(message)


def package_id(name):
    require(isinstance(name, str) and re.fullmatch(r"[a-z][a-z0-9._-]{0,95}", name)
            and ".." not in name and not name.endswith("."), "无效的包 ID")
    return name


def unique(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, "目录索引字段重复")
        result[key] = value
    return result


def plain(path):
    require(path == path.resolve(strict=True) and path.is_file(), "目录中存在链接或缺少文件：" + str(path))
    return path


def load(directory):
    path = plain(Path(directory).resolve(strict=True) / "index.json")
    with path.open("rb") as f:
        data = f.read((8 << 20) + 1)
    require(len(data) <= 8 << 20, "目录索引过大")
    rows = json.loads(data.decode("utf-8-sig"), object_pairs_hook=unique)["entries"]
    require(isinstance(rows, dict) and 0 < len(rows) <= 4096, "目录条目数无效")
    for name, row in rows.items():
        package_id(name)
        origin = row["origin"]
        require(origin["id"] == name and all(isinstance(origin.get(k), str) and origin[k]
                for k in ("name", "version", "author", "sourceKey", "sha256"))
                and all(isinstance(row.get(k), str) and re.fullmatch("[a-f0-9]{64}", row[k])
                        for k in ("key", "digest"))
                and isinstance(row.get("version"), str) and row["version"]
                and type(row["size"]) is int and 0 < row["size"] <= 64 << 20, "目录条目无效：" + name)
        for section in ("packages", "interfaces"):
            require(isinstance(row.get("requires", {}).get(section, {}), dict), "前置声明无效：" + name)
    return rows


def select(rows, requested, installed):
    picked = set(requested)
    require(picked and picked <= rows.keys(), "请至少选择一个有效条目")
    todo = list(picked)
    while todo:
        name = todo.pop()
        for dep in rows[name].get("requires", {}).get("packages", {}):
            package_id(dep)
            if dep in rows:
                if dep in installed and rows[dep].get("key") != rows[name].get("key"):
                    continue  # Other signer: install separately; the resolver checks versions at enable.
                if dep not in picked:
                    picked.add(dep)
                    todo.append(dep)
            else:
                require(dep in installed, "请先安装目录外的前置：" + dep)
    require(len(picked) <= MAX_COUNT and sum(rows[k]["size"] for k in picked) <= MAX_BYTES,
            "本批含前置超过 160 包或 512 MiB，请分批选择；外部块不计入")
    for name in sorted(picked):
        for api in rows[name].get("requires", {}).get("interfaces", {}):
            choices = {k for k, row in rows.items() if api in row.get("provides", {})}
            if choices and not choices.intersection(picked.union(installed)):
                raise ValueError(name + " 需要另选一个接口提供者：" + "、".join(sorted(choices)))
    return {name: rows[name] for name in sorted(picked)}


def inspected(row, manifest):
    origin = row["origin"]
    req = manifest.get("requires", {})
    require(manifest.get("role", "extension") == "extension" and manifest.get("origin") == origin
            and manifest.get("author") == origin["author"] and manifest.get("name") == origin["name"]
            and all(row.get("requires", {}).get(k, {}) == req.get(k, {}) for k in ("packages", "interfaces"))
            and set(manifest.get("provides", {})) == set(row.get("provides", {})),
            "已签名的作者、来源、角色或依赖与目录不符：" + manifest["id"])


def install(manager, directory, chosen, approved_key):
    from manager import owns, atomic
    folder = Path(directory).resolve(strict=True)
    state = manager._state()
    rows = select(load(folder), chosen, state["installed"])
    require(chosen == rows, "目录或前置发生改变，请重新选择")
    require(re.fullmatch("[0-9a-f]{64}", approved_key or ""), "请独立核对移植者的 Ed25519 公钥")
    store = folder / "store"
    require(not store.is_symlink() and store.resolve() == store, "内容块目录不能是链接")
    entries = []
    for name, row in rows.items():
        require(approved_key == row["key"], "移植者签名公钥不符，请按签名者分批选择：" + name)
        who = next((k for k, r in state["authors"].items() if owns(r, name)), "offline." + approved_key)
        manager._pin(state, who, name, approved_key)
        path = plain(folder / "packages" / (name + ".p4mod"))
        require(path.stat().st_size == row["size"], "安装包大小不符：" + name)
        entries.append(dict(id=name, author=who, path=path, sha256=row["digest"], version=row["version"],
                            store=store, source="离线目录 · " + CREDIT, collection=row))
    manager._install_batch(state, entries, approved_authors={e["author"] for e in entries})
    # The exact pins and the whole batch become visible in one transaction.
    atomic(manager.root / "state.json", state)
    return {"installed": list(rows), "active": state.get("active")}


def title(name, row):
    origin = row["origin"]
    return f'{origin["name"]} · {origin["author"]} {origin["version"]} → VK {row["version"]} · {name}'


def picker(app, directory, rows):
    from tkinter import Toplevel, Listbox, StringVar, messagebox, ttk
    win = Toplevel(app.root)
    win.title("离线移植目录 · 选择包和前置")
    win.transient(app.root)
    win.geometry("860x485")
    win.grab_set()
    ttk.Label(win, text="目录信息尚未验签。Ctrl/Shift 多选；包级前置自动加入，互斥方案只安装不一起启用。").pack(anchor="w")
    ttk.Label(win, text=CREDIT + " · 请从目录以外核对公钥；不会导入私钥。").pack(anchor="w")
    signer = StringVar(win)
    ttk.Entry(win, textvariable=signer).pack(fill="x")
    bar = ttk.Frame(win); bar.pack(side="bottom", fill="x")
    detail = StringVar(win)
    ttk.Label(win,textvariable=detail,wraplength=800).pack(side="bottom",fill="x")
    listing = Listbox(win, selectmode="extended", exportselection=False, width=88)
    scroll = ttk.Scrollbar(win, command=listing.yview)
    scroll.pack(side="right",fill="y")
    listing.configure(yscrollcommand=scroll.set)
    listing.pack(fill="both",expand=True)
    ids = sorted(rows)
    installed = app.manager.status()["installed"]
    for name in ids:
        listing.insert("end", ("[已装] " if name in installed else "") + title(name, rows[name]))

    def update(*_):
        choice = listing.curselection()
        if not choice:
            detail.set("")
            return
        row = rows[ids[choice[-1]]]
        detail.set(f"已选 {len(choice)} · " + str(row.get("description", ""))[:220])

    def choose():
        try:
            selected = [ids[i] for i in listing.curselection()]
            wanted = select(rows, selected, installed)
            key = signer.get().strip().lower()
            require(all(x["key"] == key for x in wanted.values()), "请填入独立核验的 64 位公钥，不同签名者须分批安装")
            added = sorted(wanted.keys() - set(selected))
            prompt = (f"独立核验的移植公钥：{key}\n本批共 {len(wanted)} 个包，另含自动前置："
                      + ("、".join(added) if added else "无")
                      + "\n仅为这些 ID 记录信任。将验签并按需导入外部块；新包不会自动启用。")
            if not messagebox.askyesno("核对并安装离线移植包",prompt,parent=win):return
            win.destroy()
            app.work("验签并安装离线目录",lambda:app.manager.install_collection(directory,wanted,key),
                     lambda _:app.invalidate_candidate())
        except Exception as error:messagebox.showerror("无法导入",str(error),parent=win)

    listing.bind("<<ListboxSelect>>", update)
    ttk.Button(bar,text="全选",command=lambda:(listing.select_set(0,"end"),update())).pack(side="left")
    ttk.Button(bar,text="清空选择",command=lambda:(listing.select_clear(0,"end"),update())).pack(side="left")
    ttk.Button(bar,text="检查前置并安装",command=choose).pack(side="right")
