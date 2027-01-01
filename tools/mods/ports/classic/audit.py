"""Snapshot the seven classic ports. Source contracts are not device tests."""
import argparse
import json
from pathlib import Path
import re
import subprocess

from xuliang import HERE, patch


ROOT = HERE.parents[3]
RW_SRC = "source/official/src/official/"
# Keep the historical IDs separate from any VK experiment's package/signing ID.
RW = {
    "M01": ("cs_scripts", "cs_scripts/implementation.cpp", "*mode = 0"),
    "M02": ("dialogue_volume", "dialogue_volume/implementation.cpp", "ApplyGiTalkVolumeToSample"),
    "M03": ("gamepad", "gamepad/gamepad_runtime.cpp", "XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE"),
    "M04": ("graphics", "graphics/implementation.cpp", "ComputeAspectFillWidthRect"),
    "M05": ("steamvr", "steamvr/vr_session.cpp", "WaitGetPoses"),
    "M06": ("widescreen", "widescreen/implementation.cpp", "kTutorialWindowRules"),
    "M13": ("audio_focus", "source/native/beifeng7p.audio_focus/src/audio_focus_fix.cpp", "focus.ForSave"),
}
VK = {
    "M01": [
        ("game/core/session/game_session.cpp", 'package.Read(std::string(name)+".csb")'),
        ("game/core/resources/package.cpp", "gameResources.open(name)"),
        ("game/core/mods/streams.cpp", "mounts.files.contains(fold(path))"),
        ("game/core/scripting/game_function_catalog.inc", "92, \"void giAddCombatMonster"),
        ("game/core/combat/scripts.cpp", "executor.commands.Push(monster,position)"),
        ("game/core/scripting/csb_execution.cpp", "M10 func7006"),
    ],
    "M02": [
        ("game/media/audio/sound.cpp", "sample.dialogue=true"),
        ("game/media/audio/audio.cpp", "owner->DialogueGain()"),
        ("game/media/audio/audio.cpp", "Mix_VolumeChunk(chunk,volume)"),
        ("game/media/audio/audio.cpp", "if(Mix_Playing(i->second->channel)){i->second->RefreshVoice()"),
    ],
    "M03": [
        ("game/core/session/modern_gamepad.cpp", "deadzone=7849.f/32767.f"),
        ("game/core/session/modern_gamepad.cpp", "deadzone=8689.f/32767.f"),
        ("game/core/objects/game_camera.cpp", "std::clamp(pitch+pitch_delta,-89.f,89.f)"),
        ("game/app/sdl/main.cpp", "SDL_CONTROLLERDEVICEREMOVED"),
        ("game/app/sdl/main.cpp", "keyboardMouse=false"),
        ("game/app/sdl/main.cpp", "if(pad_left&&!previous_left)(void)ui.DispatchCombatKey"),
        ("game/app/sdl/main.cpp", "ModernGamepadCameraDelta(controller.Axis"),
    ],
    "M04": [
        ("game/render/vulkan/vulkan_render_device.cpp", "framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts"),
        ("game/render/vulkan/vulkan_render_device.cpp", "SupportedSamples(depthFormat_"),
        ("game/render/vulkan/vulkan_host.cpp", "selected.limits.maxSamplerAnisotropy"),
        ("game/render/vulkan/scene_sampling.h", "case 2: case 4: case 8: case 16:"),
        ("game/render/vulkan/rmlui_vulkan_host.cpp", "std::min(w/width,h/height)"),
        ("game/render/vulkan/sdl_player_platform.cpp", "SetFrameCaptureHooks"),
    ],
    "M06": [
        ("game/ui/rmlui/views/viewport.h", "ToSource(float x,float y)"),
        ("game/ui/rmlui/views/viewport.h", "ToPixels(float x,float y)"),
        ("assets/rmlui/layouts/TutorialWindow.rml", 'control="di" class="widget image fill-viewport"'),
        ("assets/rmlui/layouts/minimap.rml", "screen-bottom-left"),
        ("assets/rmlui/layouts/portrait.rml", "screen-right"),
        ("game/render/vulkan/rmlui_scene_damage_feedback.cpp", ".ToSource(pixel[0],pixel[1])"),
    ],
    "M13": [
        ("game/app/sdl/vulkan_player_options.cpp", "SetAudioLevel(0,music/100.f)"),
        ("game/app/sdl/audio_bindings.h", "host.global_snapshot->AudioLevel(0)"),
        ("game/media/audio/audio.cpp", "if(s.app_paused==paused)return"),
        ("game/app/sdl/main.cpp", "SDL_APP_DIDENTERFOREGROUND"),
        ("game/app/sdl/presentation_bindings.h", "media->Pause(!focus || service_->Paused())"),
    ],
}


def git(repo, *args):
    return subprocess.check_output(["git", "-C", repo, *args])


def evidence(path, text, needle):
    hit = next((n for n, line in enumerate(text.splitlines(), 1) if needle in line), 0)
    if not hit:
        raise ValueError(f"review required: {path} no longer contains {needle}")
    return f"{path}:{hit}"


def audit(args):
    commit = git(args.rw, "rev-parse", "--verify", args.ref+"^{commit}").decode().strip()

    def blob(path):
        return git(args.rw, "show", commit+":"+path).decode("utf-8-sig")

    def vk(path):
        return (ROOT/path).read_text(encoding="utf-8-sig")

    official = json.loads(blob("source/official/mods/official.json"))["mods"]
    mods = {m["feature"]: m for m in official}
    mods["audio_focus"] = json.loads(blob("source/native/beifeng7p.audio_focus/mod.json"))
    records = {}
    for code, (name, file, anchor) in RW.items():
        path = file if file.startswith("source/") else RW_SRC+file
        records[code] = dict(rw=mods[name]["id"], version=mods[name]["version"],
                             upstream=evidence(path, blob(path), anchor),
                             vk=[evidence(f, vk(f), phrase) for f, phrase in VK.get(code, [])])
    rev = mods["cs_scripts"]["script_source"]["revision"]
    src = git(args.scripts, "show", rev+":script/M19.cs").decode("gb18030")
    target = "giAddCombatMonster(2726, 1);"
    body = src.split("void func2001()", 1)[1].split("\n}", 1)[0]
    if "global_mvar == 161100" not in body or body.count(target) != 1:
        raise ValueError("review required: upstream M19.func2001 changed")
    records["M01"].update(revision=rev, target=evidence("script/M19.cs", src, target),
                          csb=patch(args.csb.read_bytes())[1])
    if args.cache:
        cache = args.cache.read_text(encoding="utf-8")
        records["M03"]["gamepadBuildEnabled"] = "PAL4_MODERN_GAMEPAD:BOOL=ON" in cache.splitlines()
    sdk = json.loads(args.surface.read_bytes())["functions"]
    hook, = json.loads((HERE/"dialogue/mod.json").read_bytes())["hooks"]
    sites = [t for t in sdk if t.get("frame", {}).get("target") == hook["target"]]
    records["M02"]["frame"] = len(sites) == 1 and (
        sites[0]["signature"] == "pal4::portable::SoundServices::DialogueGain()const noexcept" and
        hook["fingerprint"] == sites[0]["frame"]["fingerprint"] and
        hook["phase"] in sites[0]["frame"]["phases"])
    # Name hits require review. No static scan proves hardware support.
    xr = re.compile(r"openxr|steamvr|openvr|xrsession|xrcreate|waitgetposes|xrendframe", re.I)
    records["M05"]["candidateSites"] = [t["id"] for t in sdk if xr.search(t["signature"])]
    checks = {
        "M01.node": "giAddCombatMonster" in vk("game/app/mods/story_rules.cpp"),
        "M02.above100": "gain<=1.f" not in vk("game/media/audio/sound.cpp"),
        "M04.8x": "VK_SAMPLE_COUNT_8_BIT" in vk("game/render/vulkan/vulkan_render_device.cpp"),
        "M04.crop": "fill_width_crop" in vk("game/render/vulkan/rmlui_vulkan_host.cpp"),
        "M05.xr": bool(records["M05"]["candidateSites"]),
    }
    if any(checks.values()) or not records["M02"]["frame"]:
        raise ValueError(f"capability drift: review ports before using {checks}")
    if "SetAudioLevel" in vk("game/media/audio/audio.cpp").split("void Audio::Pause(bool paused){", 1)[1].split("\n}", 1)[0]:
        raise ValueError("M13: pause now writes persisted settings")
    return dict(rwCommit=commit, records=records, missingSourceSignals=list(checks), hardwareTested=False)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("rw", "scripts", "csb", "surface"):
        p.add_argument(name, type=Path)
    p.add_argument("--ref", default="origin/host-v2")
    p.add_argument("--cache", type=Path, help="optional PC VK CMakeCache.txt")
    print(json.dumps(audit(p.parse_args()), indent=2, ensure_ascii=False))
