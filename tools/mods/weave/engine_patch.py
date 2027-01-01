"""Apply an explicitly hashed engine patch in a new detached worktree, without builds."""
import argparse
import ast
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


class PatchError(Exception): pass


def _inside(child, parent):
    try:
        a = os.path.normcase(str(child)); b = os.path.normcase(str(parent))
        return os.path.commonpath((a, b)) == b
    except ValueError:
        return False  # distinct Windows drives


def _env():
    # Inherited GIT_DIR, alternate object directories or config overrides must
    # not silently redirect the repository selected by the user.
    result = {k: v for k, v in os.environ.items() if not k.upper().startswith("GIT_")}
    result.update(GIT_TERMINAL_PROMPT="0", GIT_OPTIONAL_LOCKS="0")
    return result


def _git(repo, config, *args, data=None, allow_failure=False):
    command = ["git", "-C", str(repo)]
    for item in config: command.extend(["-c", item])
    result = subprocess.run([*command, *map(str,args)], input=data, capture_output=True,
                            env=_env(), check=False)
    if result.returncode and not allow_failure:
        raise PatchError("git operation failed: " + result.stderr.decode("utf-8", "replace").strip())
    return result


def _filters(repo):
    result = _git(repo, [], "config", "--null", "--get-regexp", r"^filter\.", allow_failure=True)
    if result.returncode not in (0, 1): raise PatchError("cannot inspect configured git filters")
    names = set()
    for record in result.stdout.split(b"\0"):
        if not record: continue
        name = record.split(b"\n",1)[0].decode("utf-8", "strict")
        match = re.fullmatch(r"filter\.([A-Za-z0-9_-]+)\.(?:clean|smudge|process|required)",name, re.I)
        if not match: raise PatchError("unsupported git filter configuration")
        names.add(match.group(1))
    config=[]
    for name in sorted(names):
        for field, value in (("clean", ""), ("smudge", ""), ("process", ""), ("required", "false")):
            config.append("filter."+name+"."+field+"="+value)
    return config


def apply(repo, commit, patch, sha256, output):
    repo = Path(repo).resolve(strict=True)
    patch = Path(patch).resolve(strict=True)
    output = Path(output).absolute()
    if not re.fullmatch(r"[0-9a-f]{40}|[0-9a-f]{64}", commit):
        raise PatchError("commit must be a full lowercase git object ID")
    if not re.fullmatch(r"[0-9a-f]{64}", sha256):
        raise PatchError("patch SHA-256 must be lowercase hexadecimal")
    if not patch.is_file(): raise PatchError("patch is not a regular file")
    raw = patch.read_bytes()
    if hashlib.sha256(raw).hexdigest() != sha256: raise PatchError("patch SHA-256 mismatch")
    if not raw: raise PatchError("empty patch")
    if output.exists() or output.is_symlink(): raise PatchError("output already exists")
    parent = output.parent.resolve(strict=True)
    if not parent.is_dir(): raise PatchError("output parent must exist")
    output = parent / output.name
    resolved = _git(repo, [], "rev-parse", "--verify", commit + "^{commit}").stdout.decode().strip()
    if resolved != commit: raise PatchError("commit does not match exact requested object")
    records = _git(repo, ["core.quotePath=false"], "worktree", "list", "--porcelain").stdout.splitlines()
    for record in records:
        if not record.startswith(b"worktree "): continue
        raw_path = os.fsdecode(record[len(b"worktree "):])
        if raw_path.startswith('"'):
            try: raw_path = ast.literal_eval(raw_path)
            except (ValueError, SyntaxError) as error: raise PatchError("invalid quoted worktree path") from error
        existing = Path(raw_path).resolve()
        if _inside(output, existing) or _inside(existing, output):
            raise PatchError("output overlaps an existing worktree")
    # Tool owns only this fresh parent and the child it creates inside it.
    with tempfile.TemporaryDirectory(prefix=".pal4-patch-", dir=parent) as tmp:
        root = Path(tmp); work = root / "worktree"; hooks = root / "no-hooks"; hooks.mkdir()
        config = ["core.hooksPath=" + str(hooks), "core.fsmonitor=false", "maintenance.auto=false", "gc.auto=0", *_filters(repo)]
        created = True
        try:
            _git(repo, config, "worktree", "add", "--detach", work, commit)
            head = _git(work, config, "rev-parse", "HEAD").stdout.decode().strip()
            if head != commit: raise PatchError("detached worktree commit mismatch")
            if _git(work, config, "symbolic-ref", "-q", "HEAD", allow_failure=True).returncode == 0:
                raise PatchError("worktree is not detached")
            _git(work, config, "apply", "--check", "--whitespace=nowarn", "-", data=raw)
            _git(work, config, "apply", "--whitespace=nowarn", "-", data=raw)
            _git(repo, config, "worktree", "move", work, output)
            created = False
        finally:
            if created and work.exists():
                cleanup = _git(repo, config, "worktree", "remove", "--force", work, allow_failure=True)
                if cleanup.returncode:
                    # Never prune the repository: it could remove unrelated
                    # pre-existing worktree registrations.
                    if work.exists(): shutil.rmtree(work)
                    raise PatchError("could not remove this temporary worktree registration")
    return {"worktree": str(output), "commit": commit, "patchSha256": sha256, "detached": True,
            "executedBuilds": False, "executedPatchScripts": False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("repo", "patch", "output"): parser.add_argument("--"+name, type=Path, required=True)
    parser.add_argument("--commit", required=True); parser.add_argument("--sha256", required=True)
    args = parser.parse_args()
    try: print(json.dumps(apply(args.repo,args.commit,args.patch,args.sha256,args.output), ensure_ascii=False))
    except (PatchError, OSError, subprocess.SubprocessError, UnicodeError) as error:
        print(json.dumps({"error":str(error)},ensure_ascii=False), file=__import__("sys").stderr)
        raise SystemExit(1)


if __name__ == "__main__": main()
