"""Pure profile edits; never infer the winner of a native conflict."""
from copy import deepcopy


def toggle(profile, package):
    result = deepcopy(profile)
    if package == result["base"]:
        raise ValueError("当前世界的基础包不可单独停用。可停用全部扩展。")
    enabled = result["enabled"]
    if not isinstance(enabled, list):
        raise ValueError("扩展列表无效")
    if package not in enabled:
        enabled.append(package)
        return result
    enabled.remove(package)
    # Disabled owners cannot have active settings (resolver.cpp). The previous
    # generation still contains them for rollback. Leave unrelated rows intact.
    result.get("settings", {}).pop(package,None)
    for category in ("providers", "resources", "resourceFamilies", "replacements"):
        if category in result:
            result[category] = {k:v for k,v in result[category].items()
                                if v.split("/", 1)[0] != package and
                                not (category=="replacements" and k.startswith(package+"/"))}
    for key, phases in list(result.get("hookOrder", {}).items()):
        if key.startswith(package+"/"):
            del result["hookOrder"][key]
            continue
        for phase, handlers in list(phases.items()):
            phases[phase] = [name for name in handlers if name.split("/",1)[0] != package]
            if not phases[phase]:
                del phases[phase]
        if not phases:
            del result["hookOrder"][key]
    return result


def resolve_choice(profile, diagnostic, select):
    cause = diagnostic.get("cause") or {}
    category, _, target = cause.get("field", "").partition(".")
    items = (cause.get("details") or {}).get("candidates")
    if category not in ("providers","resources","replacements") or not target or not isinstance(items,list):
        return None
    if not items or not all(isinstance(item,str) for item in items):
        return None
    value = select(target, items)
    if value not in items:
        return None
    result = deepcopy(profile)
    result.setdefault(category,{})[target] = value
    return result


def choose_world(profile, package, installed):
    """Switch worlds explicitly without leaking extensions or choices across bases."""
    row = installed.get(package)
    if not row or row.get("role") != "base":
        raise ValueError("只能切换到已安装的签名基础包。")
    if profile.get("base") == package:
        raise ValueError("当前世界已经启用。")
    return {"base": package, "enabled": []}


def family_conflict_options(profile, diagnostic, catalog):
    """Return whole-work and single-bundle choices only for complete coverage.

    catalog is already authenticated by the caller; native resolve is still
    authoritative and must validate the returned profile before activation.
    """
    cause=diagnostic.get("cause") or {}
    category, _, target=cause.get("field", "").partition(".")
    candidates=(cause.get("details") or {}).get("candidates")
    if category!="resources" or not target or not isinstance(candidates,list): return []
    active=set(profile.get("enabled",[])) | {profile.get("base")}
    options=[]
    seen=set()
    def option(label,mapping):
        identity=tuple(sorted(mapping.items()))
        if identity not in seen:
            seen.add(identity)
            options.append({"label":label,"families":mapping})
    for member in candidates:
        manifest=catalog.get(member,{})
        work=manifest.get("work")
        if not isinstance(work,dict): continue
        members=work.get("members");families=work.get("families")
        if not isinstance(members,list) or not members or not set(members).issubset(active) or not isinstance(families,list) or not families: continue
        if not all(isinstance(prefix,str) and prefix.endswith("/") for prefix in families): continue
        if not any(target.startswith(prefix) for prefix in families): continue
        versions={catalog.get(name,{}).get("version") for name in members}
        signers={catalog.get(name,{}).get("workSigner") for name in members}
        if len(versions)!=1 or len(signers)!=1 or None in signers or "" in signers: continue
        if any(catalog.get(name,{}).get("work")!=work for name in members): continue
        all_keys={prefix:{key for name in active for key in catalog.get(name,{}).get("resources",{}) if key.startswith(prefix)} for prefix in families}
        mapping={}
        for prefix,keys in all_keys.items():
            owners=[name for name in members if keys and keys.issubset(catalog.get(name,{}).get("resources",{}))]
            if len(owners)!=1: break
            mapping[prefix]=owners[0]
        if len(mapping)!=len(families): continue
        option("作品 · "+str(work.get("name",work.get("id",""))),mapping)
        for other in candidates:
            other_manifest=catalog.get(other,{})
            if other in members or other not in active or other_manifest.get("work") is not None: continue
            keys=other_manifest.get("resources",{})
            if all(group and group.issubset(keys) for group in all_keys.values()):
                option("完整单包 · "+other,{prefix:other for prefix in families})
    return options if len(options)>1 else []


def apply_family_choice(profile, mapping):
    result=deepcopy(profile); families=result.setdefault("resourceFamilies",{})
    for prior in list(families):
        if any(prior.startswith(prefix) or prefix.startswith(prior) for prefix in mapping): del families[prior]
    families.update(mapping)
    choices=result.get("resources",{})
    for key in list(choices):
        if any(key.startswith(prefix) for prefix in mapping): del choices[key]
    return result


def dependency_options(profile, diagnostic, catalog, works):
    """Propose enabling verified installed dependencies; host decides compatibility."""
    cause = diagnostic.get("cause") or {}
    code = cause.get("code")
    field = cause.get("field", "")
    prefix = {"dependency.missing": "requires.packages.",
              "provider.missing": "requires.interfaces."}.get(code)
    if not prefix or not field.startswith(prefix): return []
    need = field[len(prefix):]
    if not need: return []
    active = set(profile.get("enabled", [])) | {profile.get("base")}
    options, seen = [], set()
    for package, manifest in sorted(catalog.items()):
        if package in active or manifest.get("role") == "base": continue
        offers = manifest.get("provides", {})
        if code == "dependency.missing":
            if package != need: continue
        elif not isinstance(offers, dict) or need not in offers: continue
        ids = [package]
        work = manifest.get("work")
        if work is not None:
            record = works.get(work.get("id"), {}).get("current", {}) if isinstance(work, dict) else {}
            rows = record.get("packages", [])
            ids = sorted(row.get("id", "") for row in rows)
            members = work.get("members", []) if isinstance(work, dict) else []
            if not ids or sorted(members) != ids or any(i not in catalog for i in ids): continue
            if any(catalog[i].get("work") != work for i in ids): continue
        missing = tuple(i for i in ids if i not in active)
        if not missing or missing in seen: continue
        seen.add(missing)
        proposed = deepcopy(profile)
        proposed["enabled"].extend(missing)
        label = ("作品 " + work.get("name", work.get("id", "")) if work else package)
        options.append({"label": label + " · " + ", ".join(missing), "profile": proposed})
    return options


CHOICE_NAMES = {"resources": "资源", "providers": "接口", "replacements": "替换函数"}


def _owner_text(catalog, candidate):
    owner = candidate.split("/", 1)[0]
    mod = catalog[owner]
    name = (mod.get("work") or {}).get("name") or mod.get("name") or owner
    # Names are signed author text, not control labels or identity.
    label = " ".join(str(name).split())[:80]
    return f"{label} · {candidate} ({mod.get('version', '?')})"


def _resource_peers(profile, catalog, key, owners):
    """Only direct siblings with the *same* complete set of competing packages."""
    prefix, slash, _ = key.rpartition("/")
    if not slash or not 2<=len(owners)<=16 or key in profile.get("resources", {}):
        return []
    if any(catalog[x].get("work") for x in owners):
        return []
    all_owners = {}
    for owner in [profile["base"], *profile["enabled"]]:
        for other in catalog[owner].get("resources", {}):
            if other.rpartition("/")[:2] == (prefix, "/"):
                all_owners.setdefault(other, set()).add(owner)
    explicit = profile.get("resources", {})
    families = tuple(profile.get("resourceFamilies", {}))
    keys = sorted(k for k, ids in all_owners.items() if ids == owners and
                  k not in explicit and not k.startswith(families))
    return keys if key in keys and 1 < len(keys) <= 512 else []


def conflict_choices(profile, diagnostic, catalog):
    """Build explicit retry plans from one resolver diagnostic and verified manifests."""
    err = diagnostic.get("cause") or {}
    code = err.get("code")
    details = err.get("details") or {}
    base = profile["base"]
    active = {base, *profile["enabled"]}
    choices = []
    if code == "package.conflict":
        a, b = err.get("package"), details.get("other")
        if a == b or not {a, b} <= active.intersection(catalog):
            return None
        for keep, drop in ((a, b), (b, a)):
            work = catalog[drop].get("work")
            group = set(work["members"]) if work else {drop}
            if drop not in group or keep in group or base in group or not group <= active.intersection(catalog):
                continue
            if work and any(catalog[x].get("work") != work for x in group):
                continue
            updated = profile
            for member in sorted(group):
                updated = toggle(updated, member)
            label = "保留 " + _owner_text(catalog, keep) + "；停用 " + "、".join(sorted(group))
            choices.append((label, updated))
        return ("作品互斥", "不能同时启用：\n"+_owner_text(catalog,a)+"\n"+_owner_text(catalog,b)+
                "\n移除停用包的当前设置及绑定，不卸载或删除存档。", choices) if choices else None
    section, _, target = err.get("field", "").partition(".")
    if {"resource.choice":"resources", "provider.choice":"providers",
        "replacement.choice":"replacements"}.get(code) != section or not target:
        return None
    items = details.get("candidates")
    if not isinstance(items,list) or not items or not all(isinstance(x,str) for x in items):
        return None
    owners = {x.split("/",1)[0] for x in items}
    if not owners <= active.intersection(catalog):
        return None
    message = "目标："+target+"\n"+"\n".join(_owner_text(catalog,x) for x in items)
    if details.get("requested"):
        message += "\n原选择已不可用："+str(details["requested"])
    if section=="resources":
        families=family_conflict_options(profile,diagnostic,catalog)
        if families:
            for row in families:
                label=row["label"]+" · "+"、".join(sorted(set(row["families"].values())))
                choices.append((label,apply_family_choice(profile,row["families"])))
            return ("整套来源冲突",message+"\n替换整套目录内的旧选择。",choices)
    peers=_resource_peers(profile,catalog,target,owners) if section=="resources" else []
    for winner in items:
        updated=deepcopy(profile)
        updated.setdefault(section,{})[target]=winner
        choices.append(("仅此项 · "+_owner_text(catalog,winner),updated))
    if peers:
        for winner in items:
            updated=deepcopy(profile)
            updated.setdefault(section,{}).update(dict.fromkeys(peers,winner))
            choices.append((f"同目录 {len(peers)} 项 · "+_owner_text(catalog,winner),updated))
        message+="\n同目录只含相同竞争方的未选项；已指定的来源不变。"
    return (CHOICE_NAMES[section]+"冲突",message+"\n只决定生效来源，不停用其他包。",choices)


def saved_choices(profile):
    """Actions are *requests* for re-resolution; do not infer installed providers."""
    return [(f"{label} · {target} ← {owner}",section,target)
            for section,label in CHOICE_NAMES.items()
            for target,owner in sorted(profile.get(section,{}).items())]


def reopen_choice(profile,section,target):
    if section not in CHOICE_NAMES or target not in profile.get(section,{}):
        raise ValueError("该选择已失效，请刷新。")
    result=deepcopy(profile)
    del result[section][target]
    if not result[section]:
        del result[section]
    return result
