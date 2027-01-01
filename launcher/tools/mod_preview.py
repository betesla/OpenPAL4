"""Read-only launcher view of the host's plan; no resolver or guest runtime."""
import json
import subprocess
import sys


def main():
    if len(sys.argv) not in (5, 6):
        print(json.dumps({"ok": False, "error": {"code": "usage", "message": "HOST LIBRARY TRUST PROFILE [LOCK]"}}))
        return 1
    try:
        result = subprocess.run([sys.argv[1], "plan", *sys.argv[2:]], capture_output=True, text=True, encoding="utf-8")
        response = json.loads(result.stdout)
        if not response.get("ok"):
            print(json.dumps(response, ensure_ascii=False))
            return result.returncode or 1
        data = response["data"]
        lock = data["lock"]
        previous = {}
        if len(sys.argv) == 6:
            with open(sys.argv[5], encoding="utf-8") as f:
                previous = json.load(f)
        changes = {key: {"before": previous.get(key), "after": lock.get(key)}
                   for key in ("order", "providers", "resources", "hooks", "settings")
                   if previous.get(key) != lock.get(key)}
        data["preview"] = {"providers": lock.get("providers", {}), "resources": lock.get("resources", {}),
                           "changes": changes}
        print(json.dumps(response, ensure_ascii=False))
        return 0
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(json.dumps({"ok": False, "error": {"code": "client.error", "message": str(error)}}, ensure_ascii=False))
        return 1


if __name__ == "__main__":
    sys.exit(main())
