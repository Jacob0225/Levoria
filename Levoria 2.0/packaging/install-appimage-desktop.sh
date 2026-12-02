#!/bin/sh
# Register the persistent AppImage path, never its temporary mount directory.
set -eu
: "${APPIMAGE:?Run this helper through the AppImage}"
case "$APPIMAGE" in
    /*) ;;
    *) exit 1 ;;
esac
# Desktop entries cannot represent line breaks in an executable filename.
case "$APPIMAGE" in
    *'
'*|*"$(printf '\r')"*) exit 1 ;;
esac
bundle=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
data=${XDG_DATA_HOME:-"$HOME/.local/share"}
applications="$data/applications"
icons="$data/icons/hicolor/256x256/apps"
desktop="$applications/io.levoria.Levoria.desktop"
mkdir -p "$applications" "$icons"
# Preserve manually maintained launchers instead of replacing their options.
if [ -e "$desktop" ] && ! grep -q '^X-Levoria-AppImage=true$' "$desktop"; then
    printf '%s\n' 'Existing custom Levoria desktop entry preserved.' >&2
    exit 0
fi
icon_tmp=$(mktemp "$icons/.levoria-icon.XXXXXX")
entry_tmp=$(mktemp "$applications/.levoria-desktop.XXXXXX")
trap 'rm -f -- "$icon_tmp" "$entry_tmp"' EXIT HUP INT TERM
cp "$bundle/io.levoria.Levoria.png" "$icon_tmp"
chmod 644 "$icon_tmp"
mv -f "$icon_tmp" "$icons/io.levoria.Levoria.png"
# Escape both desktop-string syntax and Exec argument syntax. Percent signs
# must also be doubled so filenames cannot introduce desktop field codes.
executable=$(printf '%s' "$APPIMAGE" | sed 's/\\/\\\\\\\\/g; s/"/\\\\"/g; s/`/\\\\`/g; s/\$/\\\\$/g; s/%/%%/g')
cat > "$entry_tmp" <<EOF
[Desktop Entry]
Type=Application
Name=Levoria
Comment=Manage and play Minecraft instances
Exec="$executable" %U
Icon=io.levoria.Levoria
Categories=Game;
Terminal=false
StartupWMClass=Levoria
MimeType=application/x-modrinth-modpack+zip;x-scheme-handler/levoria;
X-Levoria-AppImage=true
EOF
chmod 644 "$entry_tmp"
mv -f "$entry_tmp" "$desktop"
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$applications" >/dev/null 2>&1 || :
fi
if [ -f "$data/icons/hicolor/index.theme" ] && command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "$data/icons/hicolor" >/dev/null 2>&1 || :
fi
