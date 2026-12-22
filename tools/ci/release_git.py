"""Git operations for the public OpenPAL4 mirrors. Never mirror private refs."""
import base64
import os
import subprocess
import time

REPO = "betesla/OpenPAL4"
GITHUB = f"https://github.com/{REPO}.git"
GITEE = f"https://gitee.com/{REPO}.git"


def git(*args, remote=None, data=None):
    env = dict(os.environ, GIT_TERMINAL_PROMPT="0")
    github = env.pop("GH_TOKEN", None)
    gitee = env.pop("GITEE_TOKEN", None)
    if remote is not None:
        user, token = {GITHUB: ("x-access-token", github), GITEE: ("betesla", gitee)}[remote]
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
    # Only export the trusted public checkout, never a developer worktree.
    origin = git("remote", "get-url", "origin").removesuffix(".git")
    if origin != GITHUB.removesuffix(".git") or head != git("rev-parse", "origin/main"):
        raise RuntimeError("Expected the public GitHub main checkout")
    for delay in (0, 5, 20):
        time.sleep(delay)
        try:
            git("push", "--no-follow-tags", GITEE, f"{head}:refs/heads/main", remote=GITEE)
            if ref_sha(GITEE, "refs/heads/main") == head:
                print("Verified Gitee main:", head)
                return
        except subprocess.CalledProcessError:
            if delay == 20:
                raise
    raise RuntimeError("Gitee main readback mismatch")


if __name__ == "__main__":
    sync_main()
