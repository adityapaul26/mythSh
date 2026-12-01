#!/usr/bin/env bash
set -e

echo "Uninstalling MythSh..."
rm -f "$HOME/.local/bin/mythsh"

remove_path_entry() {
    local rc_file="$1"
    [ -f "$rc_file" ] || return 0

    case "$(uname -s)" in
        Darwin)
            sed -i '' '/\.local\/bin/d' "$rc_file" 2>/dev/null || true
            ;;
        *)
            sed -i '/\.local\/bin/d' "$rc_file" 2>/dev/null || true
            ;;
    esac
}

remove_path_entry "$HOME/.bashrc"
remove_path_entry "$HOME/.zshrc"

echo "MythSh has been uninstalled successfully."
