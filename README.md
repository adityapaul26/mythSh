# MythSh - A Minimal Custom Shell

MythSh (*Mythical Shell*) is a lightweight, customizable shell written in C, designed to run on both **macOS** and **Linux** with zero external dependencies. It provides a Powerlevel10k-inspired prompt, git branch integration, persistent command history, pipelines, and a built-in task manager.

---

## Screenshots

### Minimal Theme (`mini`)
![MythSh Minimal Theme Screenshot](./assets/minimal-mythsh.png)

### Graphic Theme (`graphic`)
![MythSh Graphic Theme Screenshot](./assets/mythsh-prompts-ss.png)

---

## Features

* **Command Execution & Pipelines** - Run system commands and pipe commands together with `|`
* **Command History** - Navigate previous commands using Up / Down arrow keys
* **Persistent History** - Saves command history to `.mythsh_history` across sessions
* **Prompt Themes & Presets** - Switch between `graphic` (Powerline-style) and `mini` themes, plus `style` and `mood` presets
* **Git Integration** - Displays the active Git branch in the prompt when inside a repository
* **Configurable** - Customize prompt layout, theme, and style via `~/.config/.mythsh` or `~/.mythrc`
* **Built-in Todo Manager** - Track tasks in `~/.myth_todo` with `todo add`, `todo list`, and `todo done`
* **Cross-Platform & Fast** - Pure POSIX C with no external libraries; builds and runs on macOS and Linux

```bash
$ (echo exit | ./mythsh)
0.01s user 0.01s system 102% cpu 0.015 total
```

---

## Prerequisites

MythSh requires `git`, `make`, and a C compiler (`cc`, `gcc`, or `clang`):

* **macOS**: Install Xcode Command Line Tools:
  ```bash
  xcode-select --install
  ```
* **Linux (Debian/Ubuntu)**:
  ```bash
  sudo apt update && sudo apt install -y git build-essential
  ```
* **Linux (Fedora/RHEL)**:
  ```bash
  sudo dnf install -y git gcc make
  ```
* **Linux (Arch)**:
  ```bash
  sudo pacman -S git base-devel
  ```

---

## Installation

### Quick Install (macOS and Linux)

```bash
curl -fsSL https://raw.githubusercontent.com/adityapaul26/mythSh/main/install.sh | bash
```

This script will:
* Check for `git`, `make`, and a C compiler (`cc`, `gcc`, or `clang`)
* Clone the repository into a temporary directory
* Build the `mythsh` binary for your system
* Install it to `~/.local/bin/mythsh`
* Add `~/.local/bin` to your `PATH` in `~/.zshrc` (macOS / zsh) or `~/.bashrc` (Linux / bash) if needed

After installation, reload your shell configuration and run `mythsh`:

```bash
# macOS / zsh
source ~/.zshrc

# Linux / bash
source ~/.bashrc

mythsh
```

### Build from Source

```bash
git clone https://github.com/adityapaul26/mythSh.git
cd mythSh
make clean && make
./mythsh
```

Or compile manually without `make`:

```bash
cc -Wall -Wextra -Isrc src/mythSh.c src/todo.c -o mythsh
```

To install the compiled binary to your `PATH`:

```bash
mkdir -p ~/.local/bin
cp mythsh ~/.local/bin/
```

Or install system-wide:

```bash
sudo cp mythsh /usr/local/bin/mythsh
```

---

## Uninstallation

Remove the binary manually:

```bash
rm -f ~/.local/bin/mythsh
```

Or run the uninstall script (removes `~/.local/bin/mythsh` and cleans `.local/bin` entries from `~/.bashrc` and `~/.zshrc`):

```bash
curl -fsSL https://raw.githubusercontent.com/adityapaul26/mythSh/main/uninstall.sh | bash
```

Verify removal:

```bash
which mythsh
```

---

## Configuration

MythSh reads configuration from `~/.config/.mythsh` first, and falls back to `~/.mythrc` if that file does not exist. You can copy the included [mythrc](./mythrc) file as a starting point:

```bash
cp mythrc ~/.mythrc
```

Example `~/.mythrc`:

```ini
# Theme options: graphic, mini
theme = graphic

# Prompt style presets:
#   modern  -> multi-line Powerline-style prompt
#   clean   -> user@host dir git >
#   minimal -> dir git >
#   retro   -> [user@host dir]$
style = modern

# Or define a custom prompt template:
#   %u = username, %h = hostname, %d = current directory, %g = git branch, \n = newline
# prompt = %u@%h %d %g\n> 
```

To apply configuration changes without restarting, run `config` inside MythSh.

---

## Usage, Keybindings, and Built-in Commands

| Input / Command | Description |
| --- | --- |
| `Up` / `Down` | Navigate command history |
| `Ctrl + L` | Clear the screen |
| `Ctrl + D` | Exit MythSh (on an empty line) |
| `cd [dir]` | Change working directory (defaults to `$HOME`) |
| `help` | List built-in commands |
| `config` | Reload `~/.config/.mythsh` or `~/.mythrc` |
| `theme <graphic\|mini>` | Switch prompt theme |
| `setprompt <template>` | Set a custom prompt template (`%u`, `%h`, `%d`, `%g`, `\n`) |
| `mood <hacker\|chill\|gamer\|lofi\|ghoul>` | Switch to a preset mood prompt |
| `todo add <task>` | Add a task to `~/.myth_todo` |
| `todo list` | List all saved tasks |
| `todo done <id>` | Mark a task as done and remove it |
| `exit` | Exit MythSh |

---

## Installing a Nerd Font (Optional)

The `graphic` and `mini` themes use Powerline and Nerd Font glyphs when a UTF-8 locale is active (`LANG`, `LC_CTYPE`, or `LC_ALL` contains `UTF-8` or `utf8`).

1. Download a patched font from [nerdfonts.com/font-downloads](https://www.nerdfonts.com/font-downloads) (such as **FiraCode Nerd Font**, **JetBrainsMono Nerd Font**, or **Hack Nerd Font**).
2. Install the font:
   * **macOS**: Open the font files and click **Install Font** (or place them in `~/Library/Fonts`).
   * **Linux**: Extract the font files to `~/.local/share/fonts` and run `fc-cache -fv`.
3. Select the Nerd Font in your terminal emulator's font preferences and restart the terminal.

---

## Folder Structure

```text
mythSh/
├── assets/
│   ├── minimal-mythsh.png
│   └── mythsh-prompts-ss.png
├── src/
│   ├── mythSh.c
│   ├── todo.c
│   └── todo.h
├── LICENSE
├── Makefile
├── README.md
├── install.sh
├── mythrc
└── uninstall.sh
```

---

## Contributing

Pull requests are welcome. To contribute:

1. Fork the repository
2. Create your feature branch (`git checkout -b feature-name`)
3. Commit your changes (`git commit -m "Add feature"`)
4. Push to your branch (`git push origin feature-name`)
5. Open a pull request

---

## License

MIT License (c) 2025 adityapaul26. See [LICENSE](./LICENSE) for details.
