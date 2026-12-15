"""Prepare a private native RmlUi review without changing production layouts."""
import argparse
from pathlib import Path
import shutil

from project_paths import RMLUI_ASSETS

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--assets', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
source, target = args.assets.resolve(), args.output.resolve()
if target.exists() or target.is_relative_to(source) or source.is_relative_to(target):
    raise ValueError('Use a new separate private output directory')
shutil.copytree(source, target)
prototype = RMLUI_ASSETS/'prototypes/structured_button'
shutil.copyfile(prototype/'button.rcss', target/'structured_button.rcss')
shutil.copyfile(prototype/'review.rml', target/'layouts/StructuredButtonReview.rml')
shutil.copyfile(prototype/'button.rml', target/'templates/structured_button.rml')
# The gallery's existing interaction checks also open the source menu, selector
# and settings documents. Keep those resources; capture only these two pages.
(target/'catalog.txt').write_text(
    'MainWindow.xml\tlayouts/MainWindow.rml\n'
    'StructuredButtonReview.xml\tlayouts/StructuredButtonReview.rml\n', encoding='utf-8')
print(target)
