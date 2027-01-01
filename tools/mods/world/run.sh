#!/system/bin/sh
# Run once under a fresh private /data/local/tmp child. Never use APK directories.
set -eu
cd "$(dirname "$0")"
root="$(pwd -P)"
case "$root" in
    /data/local/tmp/*) ;;
    *) test "${1:-}" = "--desktop-test" && test -f input.sha256 && test -f 22.dat || exit 2 ;;
esac
test ! -e world/saves
mkdir receipts
export LD_LIBRARY_PATH="$root"
chmod 700 ./probe ./world_cli
./probe "$root" >receipts/layer.json
./world_cli "$root/world" >receipts/play.jsonl <<'EOF'
{"op":"move","direction":"east"}
{"op":"move","direction":"east"}
{"op":"interact"}
{"op":"move","direction":"west"}
{"op":"move","direction":"west"}
{"op":"move","direction":"south"}
{"op":"move","direction":"south"}
{"op":"move","direction":"east"}
{"op":"move","direction":"east"}
{"op":"move","direction":"east"}
{"op":"attack"}
{"op":"attack"}
{"op":"attack"}
{"op":"move","direction":"east"}
{"op":"move","direction":"east"}
{"op":"move","direction":"east"}
{"op":"interact"}
{"op":"save"}
{"op":"exit"}
EOF
./world_cli "$root/world" >receipts/resume.jsonl <<'EOF'
{"op":"load"}
{"op":"exit"}
EOF
cp world/saves/world.dat receipts/world.dat
while read -r expected file; do
    sha256sum "$file"
done <input.sha256 >receipts/input.sha256
cat receipts/layer.json
tail -n 2 receipts/resume.jsonl
