#!/usr/bin/env bash
set -e

REPO_URL="https://github.com/adityapaul26/mythSh.git"
INSTALL_DIR="$HOME/.local/bin"
TEMP_DIR="$(mktemp -d)"

cleanup() {
    rm -rf "$TEMP_DIR"
}
trap cleanup EXIT

echo "Installing MythSh..."

# Check required commands (git, make, and a C compiler)
for cmd in git make; do
    if ! command -v "$cmd" >/dev/null 2>&1; then
        echo "Missing dependency: $cmd"
        echo "Please install it using your package manager (or Xcode Command Line Tools on macOS)."
        exit 1
    fi
done

if command -v cc >/dev/null 2>&1; then
    C_COMPILER="cc"
elif command -v gcc >/dev/null 2>&1; then
    C_COMPILER="gcc"
elif command -v clang >/dev/null 2>&1; then
    C_COMPILER="clang"
else
    echo "Missing dependency: C compiler (cc, gcc, or clang)"
    echo "Please install it using your package manager (or Xcode Command Line Tools on macOS)."
    exit 1
fi

# Clone repository
echo "Cloning repository..."
git clone --depth=1 "$REPO_URL" "$TEMP_DIR/mythSh" >/dev/null 2>&1

cd "$TEMP_DIR/mythSh"

# Clean any pre-built objects/binary and build for the current OS/architecture
echo "Building MythSh..."
make clean >/dev/null 2>&1 || true
make CC="$C_COMPILER" >/dev/null

# Install binary
mkdir -p "$INSTALL_DIR"
if [ -f mythsh ]; then
    cp mythsh "$INSTALL_DIR/mythsh"
    chmod +x "$INSTALL_DIR/mythsh"
else
    echo "Error: mythsh binary not found after build."
    exit 1
fi

# Determine shell rc file for macOS (zsh default) and Linux (bash/zsh)
case "${SHELL:-}" in
    */zsh)  SHELL_RC="$HOME/.zshrc" ;;
    */bash) SHELL_RC="$HOME/.bashrc" ;;
    *)
        if [ "$(uname -s)" = "Darwin" ] || [ -f "$HOME/.zshrc" ]; then
            SHELL_RC="$HOME/.zshrc"
        else
            SHELL_RC="$HOME/.bashrc"
        fi
        ;;
esac

# Add ~/.local/bin to PATH if needed
case ":$PATH:" in
    *":$HOME/.local/bin:"*) ;;
    *)
        touch "$SHELL_RC"
        if ! grep -q '\.local/bin' "$SHELL_RC" 2>/dev/null; then
            echo 'export PATH="$HOME/.local/bin:$PATH"' >> "$SHELL_RC"
            echo "Added ~/.local/bin to PATH in $SHELL_RC"
        fi
        ;;
esac

echo "MythSh installed successfully to $INSTALL_DIR/mythsh."
echo "Restart your terminal or run: source $SHELL_RC"
echo "Then launch with: mythsh"
