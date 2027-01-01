"""Explain minimum contracts before signing. Only native planning grants capabilities."""
import json
import re
from collections import defaultdict


def infer(manifest, files, available=None, device=None):
    reasons = defaultdict(list)
    optional = set()

    def use(name, reason, soft=False, version=1):
        key = f"vk.{name}@{version}"
        if len(reasons[key]) < 5 and reason not in reasons[key]:
            reasons[key].append(reason)
        if soft:
            optional.add(key)

    if manifest.get("trials"):
        use("trial", "trials")
    if manifest.get("events"):
        use("scope", "events")
    if "pal4.rules.dialogue" in manifest.get("provides", {}):
        use("presentation.advance", "provides.pal4.rules.dialogue")
    for api in ("camera.provider", "travel.sample", "scene.director"):
        if api in manifest.get("provides", {}):
            use(api, "provides." + api)
    for key, name in manifest.get("resources", {}).items():
        if key == "rules/input/pointer-drive":
            use("input.pointer-drive", key)
        if key == "rules/resources/reserve":
            use("resources.reserve", key)
        if key == "network/room":
            use("network.room", key)
        if key=="rules/locomotion/plan":
            use("actor.locomotion", key)
        if key.startswith("rules/actorfx/"):
            use("actorfx.cloth",key)
            if "skinProfile" in json.loads(files[name]):
                use("actorfx.skin",key)
        if key == "input/controller":
            use("input.controller", key)
        if key == "navigation/click":
            use("navigation.click", key)
        if key == "navigation/waypoints":
            use("navigation.waypoints", key)
            use("save.branch", key)
        if key in ("skills/respec", "trade/catalog"):
            use("save.branch", key)
        if key == "skills/respec":
            use("skills.respec", key)
        if key == "trade/catalog" or key.startswith("trade/supply/"):
            use("trade.catalog", key)
        if key.startswith("presentation/controls/"):
            use("presentation.controls", key)
            try:
                controls = json.loads(files[name])
                if isinstance(controls, dict) and any(isinstance(action, dict) and action.get("effect") == "capture"
                                                      for action in controls.get("actions", [])):
                    use("presentation.capture", key)
            except (KeyError, TypeError, ValueError):
                pass
        if key == "render/light/sun":
            use("render.sun", key)
        if key in ("presentation/focus", "presentation/audio-focus"):
            use("presentation.focus", key)
        if key.startswith("combat/hud/"):
            use("combat.hud", key)
        if key.startswith("ui/panels/"):
            try:
                panel = json.loads(files[name])
                if isinstance(panel, dict) and ("osd" in panel or any(
                    isinstance(button, dict) and any(isinstance(binding, str) and binding.startswith("press:")
                                                     for binding in button.get("bindings", []))
                    for button in panel.get("controls", []))):
                    use("ui.feedback", key)
            except (KeyError, TypeError, ValueError):
                pass
        if key == "save/routing":
            use("save.routing", key)
        if key.startswith("vfs/script-source/"):
            use("story.module", key)
            use("save.branch", key)
        if key.startswith("rules/database/"):
            try:
                data = json.loads(files[name])
            except (KeyError, ValueError, TypeError):
                data = {}
            if isinstance(data, dict) and data.get("schema") == 2:
                use("rules.database", key, version=2)
                if data.get("bulk") is True:
                    use("rules.bulk", key)
                use("save.branch", key)
            else:
                use("rules.database", key)
        if key == "combat/formation-control":
            use("combat.lineup", key)
        if key.startswith("combat/rate/"):
            use("combat.rate", key)
        if key in ("presentation/dialogue-clock","presentation/story-clock"):
            use("presentation.pacing", key)
        if key == "presentation/skip":
            use("presentation.skip",key)
        if key == "presentation/typefaces":
            use("ui.typography",key)
        if key.startswith("rules/world/"):
            use("world.spawns", key)
        if key.startswith("rules/rewards/"):
            use("battle.rewards", key)
            use("growth.layers", key)
        if key.startswith("rules/combat-policy/"):
            use("combat.policy", key)
        if key in ("interaction/combat", "interaction/leader", "interaction/save-point"):
            use("interaction", key)
        if key=="combat/formation":
            use("combat.formation", key)
        if key.startswith("render/quality/"):
            use("render.quality", key)
            if key=="render/quality/viewport":
                use("ui.viewport", key)
        if key=="battle/director":
            use("battle.director", key)
        if key.startswith("party/") or key=="battle/framework":
            try:
                spec = json.loads(files[name])
                if isinstance(spec,dict):
                    if key=="battle/framework":
                        use("battle.timeline", key)
                        if spec.get("ai"):
                            use("battle.snapshot", key)
                        if spec.get("effects"):
                            use("battle.effects", key)
                        if any(isinstance(s,dict) and "link" in s for s in spec.get("skills", [])):
                            use("battle.link", key)
                    else:
                        if spec.get("content"):
                            use("party.content", key)
                        if spec.get("persist"):
                            use("party.persist", key)
                        if spec.get("companions"):
                            use("party.recruit", key)
                        if spec.get("market"):
                            use("party.market", key)
            except (KeyError, TypeError, ValueError):
                pass
        if key=="control/scene":
            for api in ("scene.control","scene.ray","scene.navigation","scene.flight"):
                use(api,key)
        for prefix, api in (("ui/layers/","ui.layers"),("ui/layout/","ui.layout"),
                            ("media/voices/","voice.route"),("media/movie/","movie.source")):
            if key.startswith(prefix):
                use(api,key)
        if key.startswith(("vfs/", "stream/", "actors/")):
            use("resource.overlay", key)
        if key.startswith(("stream/actors/palactor/", "vfs/actors/palactor/")):
            use("wardrobe.texture", key)
        if key.startswith(("camera/layer/", "outfit/layer/")) or key in ("view/modal", "view/observer", "travel/presentation"):
            use("view.layers", key)
        if key.startswith("outfit/slot/"):
            use("outfit.slot", key)
            use("pose.sample", key)
        if key.startswith("pose/layer/"):
            use("pose.layer", key)
        if key.startswith(("economy/venue/", "story/nodes/")):
            use("layer.namespaces", key)
        if not key.startswith(("story/nodes/", "scene/", "view/", "travel/")):
            continue
        try:
            doc = json.loads(files[name])
        except (ValueError, KeyError, TypeError):
            continue  # mount validation, not best-effort hints, diagnoses invalid resources
        if not isinstance(doc, dict):
            continue
        if key.startswith("story/nodes/"):
            use("story.anchor", key)
            if doc.get("mode") in ("before", "around", "after"):
                use("story.compose", key)
            if "migrations" in doc:
                use("checkpoint.migrate", key)
            for step in doc.get("steps", []):
                if not isinstance(step, dict):
                    continue
                op = step.get("op")
                if op == "await":
                    use("story.wait" if "source" in step else "story.await", key)
                if op == "checkpoint":
                    use("checkpoint.publish", key)
                if op == "battle":
                    use("encounter.begin", key)
                    if "settlement" in step:
                        use("encounter.settle", key)
        if key.startswith("scene/"):
            interaction = doc.get("interaction")
            if isinstance(interaction, dict) and interaction.get("nativeActors"):
                use("actor.resolve", key)
        if key in ("view/observer", "view/modal") and doc.get("schema") == 3:
            use("camera.provider" if key == "view/observer" else "travel.sample", key)
            use("actor.resolve", key)
            if key == "view/modal":
                use("travel.handoff", key)
            if doc.get("bindings"):
                use("input.action", key)
        if key == "camera/director":
            use("camera.director", key)
        if key == "camera/input":
            use("camera.input", key)
        if key == "travel/presentation" and doc.get("schema") == 2:
            use("travel.sample", key)
    for name, data in files.items():
        if not name.startswith("src/") or not name.endswith((".ts", ".c")):
            continue
        source = data.decode("utf-8", "replace")
        # Literal commands are hints, not a claim to analyze arbitrary generated code.
        for op in re.findall(r"""["']?op["']?\s*:\s*["']([a-z.]+)["']""", source):
            if op in ("scene.patch", "fx.emit", "hit.bind", "hit.clear"):
                use("fx.emit" if op == "fx.emit" else "scene.patch", name + ":" + op)
            if op == "story.cancel":
                use("story.wait", name + ":" + op)
        if "scene.patch" in source:
            if re.search(r"\bhide\s*:", source):
                use("visibility.lease", name)
            if re.search(r"\bsample\s*:", source):
                use("pose.sample", name)
        if re.search(r"\bviewport\s*:", source):
            use("viewport.request", name, True)
    hard, soft = (set(manifest.get(group, {}).get("capabilities", [])) for group in ("requires", "optional"))
    # An explicitly declared fallback wins over a conservative literal scan.
    required = (set(reasons) - optional - soft) | hard
    suggested = (optional | soft) - hard

    def domain(k):
        return "launcher" if k == "vk.trial@1" else ("engine" if k.startswith("vk.") else "device")

    def missing(flags):
        return sorted(k for k in flags if (available is not None and domain(k) != "device" and k not in available)
                      or (device is not None and domain(k) == "device" and k not in device))
    return dict(package=manifest["id"], requires=sorted(required), optional=sorted(suggested),
                undeclared=sorted(set(reasons)-hard-soft), reasons=dict(reasons),
                domains={k:domain(k) for k in sorted(required | suggested)},
                missing=missing(required), degraded=missing(suggested),
                deviceUnchecked=sorted(k for k in required | suggested if device is None and domain(k)=="device"))


def declare(manifest, report):
    """Called explicitly on the in-memory, unsigned build input only."""
    for field in ("requires", "optional"):
        if report[field]:
            manifest.setdefault(field, {})["capabilities"] = report[field]
