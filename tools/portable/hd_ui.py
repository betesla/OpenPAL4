"""Build the native HD UI from team art and the player's own UI.CPK."""
from pathlib import Path
import os
import shutil
import tempfile

FONTS = {
    'libian': ('方正隶变简体', '方正隶变简体.ttf', 'FZLBJW.TTF', 'FZLiBian-S02S.ttf'),
    'lisu': ('隶书', 'SIMLI.TTF', 'LiSu.ttf', '隶书.ttf'),
    'simhei': ('黑体', 'simhei.ttf', '黑体.ttf'),
    'stxingkai': ('华文行楷', 'STXINGKA.TTF', '华文行楷.ttf'),
}


def resolve_fonts(game, bundled):
    roots = [bundled, game / 'Fonts', game / 'fonts', game]
    if os.environ.get('WINDIR'):
        roots.append(Path(os.environ['WINDIR']) / 'Fonts')
    if os.environ.get('LOCALAPPDATA'):
        roots.append(Path(os.environ['LOCALAPPDATA']) / 'Microsoft/Windows/Fonts')
    found = {}
    for root in roots:
        if not root.is_dir():
            continue
        files = {p.name.casefold(): p for p in root.iterdir() if p.is_file()}
        for key, (_, *aliases) in FONTS.items():
            for name in (f'pal4-{key}.ttf', *aliases):
                if name.casefold() in files:
                    found.setdefault(key, files[name.casefold()])
                    break
    missing = [names[0] for key, names in FONTS.items() if key not in found]
    if missing:
        raise FileNotFoundError('缺少高清界面字体，请将已获授权的字体放入游戏目录 Fonts 文件夹后重试。'
                                + '、'.join(missing))
    return found


def _gallery_masks(original, folder):
    """Use the player's original page-button alpha masks."""
    from PIL import Image
    from convert_ui import xml

    folder.mkdir()
    sheet = xml(original / 'imagesets/biaoti2_0.imageset')
    with Image.open(original / 'imagesets/biaoti20.png') as atlas:
        for prefix in ('shangyiye', 'xiayiye'):
            for suffix in ('1', '2', '3', 'no'):
                key = prefix + suffix
                entry = sheet.find(f"Image[@Name='{key}']")
                if entry is None:
                    raise ValueError(f'原版图集缺少翻页按钮 {key}')
                x, y, w, h = (int(entry.attrib[k]) for k in ('XPos', 'YPos', 'Width', 'Height'))
                atlas.crop((x, y, x+w, y+h)).save(folder / f'{key}.png')


def compile_hd_ui(original, destination, game, progress):
    from project_paths import ROOT, RMLUI_ASSETS
    from convert_ui import Compiler
    from deploy_runtime_assets import deploy

    fonts = resolve_fonts(game, ROOT / 'hd-fonts')
    art = RMLUI_ASSETS / 'hd'
    plates = art / 'plates/02 开始菜单/主菜单按钮'
    with tempfile.TemporaryDirectory(dir=destination.parent) as temporary:
        stage = Path(temporary)
        ui = stage / 'ui'
        gallery = stage / 'gallery'
        # The HD overlay only ships changed layouts and sequences. Keep the
        # original export untouched for ID resolution and sprite conversion.
        for directory in ('layouts', 'sequence_images'):
            shutil.copytree(original / directory, ui / directory)
        shutil.copytree(art / 'ui', ui, dirs_exist_ok=True)
        shutil.copytree(art / 'gallery', gallery)
        _gallery_masks(original, gallery / '1x')
        progress('正在生成多比例高清界面', 0, 0)
        converted = stage / 'converted'
        Compiler(original, converted, assets=RMLUI_ASSETS, adaptive_ui=ui,
                 adaptive_title=(ui / 'imagesets', plates, fonts['libian']),
                 picture_blanks=gallery, poetry_font=fonts['stxingkai'],
                 lisu_font=fonts['lisu'], simhei_font=fonts['simhei']).compile()
        progress('正在合并高清图集', 0, 0)
        deploy(converted, destination, atlas_size=4096)
