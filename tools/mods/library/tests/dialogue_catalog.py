"""Cross-check the local source script/voice pair without publishing dialogue or clips."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import sys
import tempfile

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))
from converters.installed import CS, VOICE, DISPLAY_NAMES, check, editions, word


def verify(projects):
    script = projects / CS / "content/modules"
    voices = projects / VOICE / "content"
    rows = json.loads((voices / "lines.json").read_bytes())["lines"]
    script_keys = Counter()
    for path in script.glob("*.as"):
        for line in path.read_text("utf8").splitlines():
            for name, text in re.findall(r'"([^"：]{1,16})：([^"]*)"', line):
                # The dialogue renderer removes these tags before voice routing.
                text = re.sub(r"</?(?:colour(?: [^>]*)?|dc0)>", "", text)
                script_keys[word(name), word(text)] += 1
    audio = set()
    prior = ""
    seen = set()
    for i, row in enumerate(rows):
        key = row["character"], row["text"]
        check(script_keys[key] > 0, f"no displayed caption for row {i}")
        if row.get("voice") in DISPLAY_NAMES:
            check(script_keys[key] == 1, f"ambiguous alias for row {i}")
        if "previous" in row:
            check(row["previous"] == prior, f"wrong previous caption for row {i}")
        route = (*key, row.get("previous"))
        check(route not in seen, f"ambiguous routing for row {i}")
        seen.add(route)
        if "voice" in row:
            code = row["voice"]
            check((voices / "clips" / (code + ".json")).is_file(), f"missing clip {i}")
            check(code not in audio and "silence" not in row, f"ambiguous clip {i}")
            audio.add(code)
        else:
            check(row["silence"] is True, f"unexpected silent row {i}")
        prior = row["text"]
    check(len(rows)==804 and len(audio)==792 and set(DISPLAY_NAMES)<=audio,"incomplete recording catalogue")
    print(json.dumps(dict(routes=len(seen), recordings=len(audio), silent=len(rows)-len(audio),
                          history=sum("previous" in row for row in rows), aliases=len(DISPLAY_NAMES))))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("packages", type=Path)
    options = parser.parse_args()
    with tempfile.TemporaryDirectory() as out:
        src = json.loads((HERE / "sources.json").read_bytes())["entries"]
        check(len(list(editions(options.packages, Path(out), src)))==2, "need both releases")
        verify(Path(out) / "projects")
