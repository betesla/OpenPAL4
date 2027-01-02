#!/usr/bin/env bash
# Linux x64 HarmonyOS Command Line Tools 6.1.1.280, split archive mirror.
set -euo pipefail
cd "$RUNNER_TEMP"
base=https://github.com/ErBWs/ohos-sdk/releases/download/6.1.1.280/ohos-sdk-linux-amd64.tar.gz
for part in aa ab; do
    curl -fsSL --retry 3 "$base.$part" -o "sdk.$part"
done
sha256sum -c - <<'SUMS'
c9bc62586835cb952094349dfd5857a7387d80b34e72562ab8e930aa9bdae02b  sdk.aa
fb964dc01cd385abc9f4d19eb96fa69f841e3a64b87ac94508ae48a8268cee06  sdk.ab
SUMS
cat sdk.aa sdk.ab | tar xzf -
rm sdk.aa sdk.ab
tools="$RUNNER_TEMP/command-line-tools"
native="$tools/sdk/default/openharmony/native"
test -x "$native/llvm/bin/clang"
echo "$tools/bin" >> "$GITHUB_PATH"
echo "$tools/tool/node/bin" >> "$GITHUB_PATH"
{
    echo "DEVECO_SDK_HOME=$tools/sdk"
    echo "HOS_SDK_HOME=$tools/sdk"
    echo "OHOS_SDK_NATIVE=$native"
    echo "JAVA_HOME=$JAVA_HOME_17_X64"
    echo "PAL4_CI_DEPS=$GITHUB_WORKSPACE/game/ports/harmonyos/thirdparty/prebuilt"
} >> "$GITHUB_ENV"
"$native/llvm/bin/clang" --version
ls "$native/build/cmake"
df -h .
