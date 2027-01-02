"""Git operations for the public OpenPAL4 mirrors. Never mirror private refs."""
import base64
import os
import subprocess

REPO = "betesla/OpenPAL4"
GITHUB = f"https://github.com/{REPO}.git"
CNB = "https://cnb.cool/OpenPAL4/OpenPAL4.git"
HOSTS = (CNB, GITHUB)  # Primary first; the fallback follows verified publication.


def git(*args, remote=None, data=None):
    env = dict(os.environ, GIT_TERMINAL_PROMPT="0")
    github = env.pop("GH_TOKEN", None)
    env.pop("GITEE_TOKEN", None)  # Strip obsolete credentials inherited from a legacy release machine.
    cnb = env.pop("CNB_TOKEN", None)
    if remote is not None:
        if remote not in HOSTS:
            raise ValueError("Unknown release host")
        user, token = ("x-access-token", github) if remote == GITHUB else ("cnb", cnb)
        if not token:
            raise RuntimeError("Missing publishing credential for " + remote)
        auth = base64.b64encode(f"{user}:{token}".encode()).decode()
        if os.getenv("GITHUB_ACTIONS"):
            print(f"::add-mask::{auth}", flush=True)
        env.update(GIT_CONFIG_COUNT="1", GIT_CONFIG_KEY_0=f"http.{remote}.extraHeader",
                   GIT_CONFIG_VALUE_0=f"Authorization: Basic {auth}")
    return subprocess.check_output(
        ["git", "-c", "credential.helper=", "-c", "http.followRedirects=false", *args],
        input=data, env=env).decode().strip()


def ref_sha(remote, ref):
    result = git("ls-remote", "--refs", remote, ref, remote=remote)
    return result.split()[0] if result else None


def sync_main():
    head = git("rev-parse", "HEAD")
    # The public CNB branch is authoritative. Never push private refs or local-only commits.
    if git("remote", "get-url", "origin").removesuffix(".git") != CNB.removesuffix(".git"):
        raise RuntimeError("Run from the public CNB clone")
    if ref_sha(CNB, "refs/heads/main") != head:
        raise RuntimeError("Expected the published CNB main tip")
    git("push", "--no-follow-tags", GITHUB, f"{head}:refs/heads/main", remote=GITHUB)
    if ref_sha(GITHUB, "refs/heads/main") != head:
        raise RuntimeError("GitHub main readback mismatch")


if __name__ == "__main__":
    sync_main()
