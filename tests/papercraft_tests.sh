#!/bin/bash
set -euo pipefail

(( EUID != 0 )) || exit 77

installer=$1
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export HOME="$work/home"
export PATH="$work/bin:$PATH"
export ICON_LOG="$work/icons.log"
mkdir -p "$HOME" "$work/bin"

cat > "$work/bin/omarchy" <<'FAKE'
#!/bin/bash
case "$*" in
    "icons current --id") printf '%s\n' "$ACTIVE_SET" ;;
    "theme set icons") printf '%s\n' "$*" >> "$ICON_LOG" ;;
    *) exit 1 ;;
esac
FAKE
chmod +x "$work/bin/omarchy"

# Arch without Omarchy installs only the packaged hicolor icon.
PATH="$work/bin/absent" /bin/bash "$installer"
test ! -e "$HOME/.config"

export ACTIVE_SET=papercraft
icon_dir="$HOME/.config/omarchy/icons/papercraft"
(cd -- "${installer%/*}" && bash "${installer##*/}")
cmp "${installer%/*}/c200-studio.svg.tpl" "$icon_dir/c200-studio.svg.tpl"
grep -Fxq "theme set icons" "$ICON_LOG"

# Replace only the previous stock icon and save a recovery copy.
export ACTIVE_SET=arcade
old_template="${BASH_SOURCE[0]%/*}/fixtures/papercraft-0.1.1.svg.tpl"
cp -- "$old_template" "$icon_dir/c200-studio.svg.tpl"
bash "$installer"
cmp "${installer%/*}/c200-studio.svg.tpl" "$icon_dir/c200-studio.svg.tpl"
backups=("$icon_dir"/c200-studio.svg.tpl.bak.*)
test "${#backups[@]}" -eq 1
cmp "$old_template" "${backups[0]}"

# Reinstalling preserves custom templates and does not switch icon sets.
printf 'Personal template\n' > "$icon_dir/c200-studio.svg.tpl"
bash "$installer"
grep -Fxq 'Personal template' "$icon_dir/c200-studio.svg.tpl"
test "$(wc -l < "$ICON_LOG")" -eq 1

mv -- "$icon_dir/c200-studio.svg.tpl" "$icon_dir/c200-studio.svg"
bash "$installer"
test ! -e "$icon_dir/c200-studio.svg.tpl"
grep -Fxq 'Personal template' "$icon_dir/c200-studio.svg"
