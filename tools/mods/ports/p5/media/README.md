# P5 media

`dialogue_gain.h` 对原生 signed-16 PCM 做 0–300% 独立增益和硬限幅；`audio.cpp` 对对白通道安装 SDL_mixer effect，播放时更新增益。`scene_audio.cpp` 从签名 VFS 读取 `scene-audio/<包ID>/<名字>.mp3`，通过实际 mixer PCM 回调计数作为媒体时钟；pause、focus、stop 操作实际声道。seek 在已解码 PCM 的帧边界使用非拥有片段重启；暂停中先记录目标，恢复时才播放。该时钟是交付 mixer 的帧，不是 DAC 播出时间，存在输出缓冲延迟。`main.cpp` 对话 sound reader 优先读取 `vfs/palsound/<id>.mp3`，不存在则沿用原资源读取。

Windows VK 的 `pal4_mod_audio_tests` 链接真实 SDL2/SDL2_mixer，使用 `SDL_AUDIODRIVER=dummy` 和自备的至少 3 秒对白 MP3 验证混音回调、暂停、seek、失焦和取消。共享的 `pal4_mod_p5_tests` 另测 PCM 增益和媒体轨。测试包不自带音乐：

```powershell
python -B tools/mods/ports/p5/media/build_fixture.py --voice <用户对白MP3> --output I:/PAL4/objs/mod-s4/p5/media/<新目录> --key <私有测试pem> --host <pal4_mod.exe>
```

PC postmix 实测对白 100/200/300/0% 分别得到 12000/24000/32767/0，同放的独立声道为 1860。见 [舞台联测](../feast/README.md) 的 audio 用例。此处不证明扬声器响度、音频硬件延迟或 Android 系统后台切换。

## 独立时间轨

将 `track-example.json` 按 `media/track/<scene名称>` 声明为签名文本资源，场景键为 `scene/<scene名称>`，且两者必须由同一已验证作者签名。场景必须声明 audio，示例中的 `lead` 和 `j01` 必须出现在该场景的 actors/对应 clips。所有时间为毫秒，字幕和演员动作按绝对时间采样；marker 是当前状态诊断，不在 seek 时重复调用行为。字幕使用非输入捕获的 InteractionHints。样例不含声音或音乐。
