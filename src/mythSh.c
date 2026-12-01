#include "todo.h"
#include <errno.h>
#include <limits.h>
#include <pwd.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h> // for MAXHOSTNAMELEN fallback
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <ctype.h>

#ifndef HOST_NAME_MAX
#ifdef MAXHOSTNAMELEN
#define HOST_NAME_MAX MAXHOSTNAMELEN
#else
#define HOST_NAME_MAX 64
#endif
#endif

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define MAX_INPUTS 1024
#define MAX_ARGS 64
#define MAX_PROMPT 1024
#define MAX_HISTORY 1000
#define HISTORY_FILE ".mythsh_history"
char theme[16] = "mini";

struct termios orig_term;
bool raw_mode_enabled = false;

void load_myshrc(void);
void save_history(void);
void disable_raw_mode(void);

char *history[MAX_HISTORY];
int history_count = 0;
int history_index = 0;

char current_prompt[MAX_PROMPT] = "mythsh> "; // default prompt
char current_prompt_template[MAX_PROMPT] = ""; // empty means no dynamic template
bool has_prompt_template = false;

/* Simple tokenization on whitespace. Note: this does NOT support quoted args.
   If you want quoting (e.g. "some arg with spaces") you'll need a tokenizer
   that recognizes quotes. */

void load_history() {
  FILE *file = fopen(HISTORY_FILE, "r");
  if (!file)
    return;

  char line[1024];
  while (fgets(line, sizeof(line), file)) {
    line[strcspn(line, "\n")] = '\0'; // Remove newline
    if (strlen(line) > 0 && history_count < MAX_HISTORY)
      history[history_count++] = strdup(line);
  }
  fclose(file);
  history_index = history_count;
}

void save_history() {
  FILE *file = fopen(HISTORY_FILE, "w");
  if (!file)
    return;
  for (int i = 0; i < history_count; i++) {
    fprintf(file, "%s\n", history[i]);
  }
  fclose(file);
}

void parse_input(char *input, char **args) {
  char *token;
  int i = 0;

  token = strtok(input, " \t\n");
  while (token != NULL && i < MAX_ARGS - 1) {
    args[i++] = token;
    token = strtok(NULL, " \t\n");
  }
  args[i] = NULL;
}

bool is_git_repo() {
  struct stat st;
  return (stat(".git", &st) == 0 && S_ISDIR(st.st_mode));
}

void get_git_branch(char *branch, size_t size) {
  FILE *fp = popen("git rev-parse --abbrev-ref HEAD 2>/dev/null", "r");
  if (!fp) {
    branch[0] = '\0';
    return;
  }
  if (fgets(branch, size, fp) != NULL)
    branch[strcspn(branch, "\n")] = '\0'; // strip newline
  else
    branch[0] = '\0';
  pclose(fp);
}

static bool is_utf8_locale(void) {
  const char *vars[] = {getenv("LC_ALL"), getenv("LC_CTYPE"), getenv("LANG")};
  for (size_t i = 0; i < sizeof(vars) / sizeof(vars[0]); i++) {
    if (vars[i] && (strstr(vars[i], "UTF-8") || strstr(vars[i], "utf8"))) {
      return true;
    }
  }
  return false;
}

/* Replace literal backslash-n sequences ("\\n") with actual newline characters.
   Works in-place; 'str' buffer must be at most size bytes long. */
void replace_escaped_newlines(char *str, size_t size) {
  char buffer[MAX_PROMPT];
  size_t i = 0, j = 0;
  (void)size; // size not used now; we limit by MAX_PROMPT
  while (str[i] != '\0' && j < MAX_PROMPT - 1) {
    if (str[i] == '\\' && str[i + 1] == 'n') {
      buffer[j++] = '\n';
      i += 2;
    } else {
      buffer[j++] = str[i++];
    }
  }
  buffer[j] = '\0';
  /* Copy back safely */
  strncpy(str, buffer, MAX_PROMPT - 1);
  str[MAX_PROMPT - 1] = '\0';
}

void set_prompt_by_preset(const char *preset) {
  if (strcmp(preset, "modern") == 0) {
    strncpy(current_prompt_template, "╭─%u%h%d%g\\n╰─>", MAX_PROMPT - 1);
  } else if (strcmp(preset, "clean") == 0) {
    strncpy(current_prompt_template, "%u@%h %d %g > ", MAX_PROMPT - 1);
  } else if (strcmp(preset, "minimal") == 0) {
    strncpy(current_prompt_template, "%d %g > ", MAX_PROMPT - 1);
  } else if (strcmp(preset, "retro") == 0) {
    strncpy(current_prompt_template, "[%u@%h %d]$ ", MAX_PROMPT - 1);
  } else {
    // default fallback
    strncpy(current_prompt_template, "%u%h%d%g> ", MAX_PROMPT - 1);
  }
  current_prompt_template[MAX_PROMPT - 1] = '\0';
  replace_escaped_newlines(current_prompt_template, MAX_PROMPT);
  has_prompt_template = true;
}

/* Build prompt from a template with %u (user), %h (hostname), %d (cwd). */
void build_prompt(const char *input_template, char *output) {
  bool use_utf8 = is_utf8_locale();
  if (strcmp(theme, "graphic") == 0) {
    char temp[MAX_PROMPT];
    int i = 0, j = 0;

    while (input_template[i] != '\0' && j < MAX_PROMPT - 1) {
      if (input_template[i] == '%' && input_template[i + 1] != '\0') {
        i++;
        if (input_template[i] == 'u') {
          struct passwd *pw = getpwuid(getuid());
          const char *name = (pw && pw->pw_name) ? pw->pw_name : "unknown";
          const char *sep74 = use_utf8 ? "\033[38;5;74m\ue0b0\033[0m" : " | ";
          int written = snprintf(&temp[j], MAX_PROMPT - j,
                                 "\033[48;5;74m\033[38;5;232m %s \033[0m%s",
                                 name, sep74);
          if (written > 0)
            j += (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
        } else if (input_template[i] == 'h') {
          char hostname[HOST_NAME_MAX];
          if (gethostname(hostname, sizeof(hostname)) == 0) {
            hostname[sizeof(hostname) - 1] = '\0';
            const char *sep208 = use_utf8 ? "\033[38;5;208m\ue0b0\033[0m" : " | ";
            int written = snprintf(&temp[j], MAX_PROMPT - j,
                                   "\033[48;5;208m\033[38;5;232m %s \033[0m%s",
                                   hostname, sep208);
            if (written > 0)
              j +=
                  (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          } else {
            const char *sep208 = use_utf8 ? "\033[38;5;208m\ue0b0\033[0m" : " | ";
            int written = snprintf(&temp[j], MAX_PROMPT - j,
                                   "\033[48;5;208m\033[38;5;232m %s \033[0m%s",
                                   "host", sep208);
            if (written > 0)
              j +=
                  (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          }
        } else if (input_template[i] == 'd') {
          char cwd[PATH_MAX];
          if (getcwd(cwd, sizeof(cwd)) != NULL) {
            const char *sep183 = use_utf8 ? "\033[38;5;183m\ue0b0\033[0m" : " | ";
            int written = snprintf(&temp[j], MAX_PROMPT - j,
                                   "\033[48;5;183m\033[38;5;232m %s \033[0m%s",
                                   cwd, sep183);
            if (written > 0)
              j +=
                  (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          } else {
            const char *sep183 = use_utf8 ? "\033[38;5;183m\ue0b0\033[0m" : " | ";
            int written = snprintf(&temp[j], MAX_PROMPT - j,
                                   "\033[48;5;183m\033[38;5;232m %s \033[0m%s",
                                   ".", sep183);
            if (written > 0)
              j +=
                  (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          }
        } else if (input_template[i] == 'g') {
          char branch[64] = "";
          if (is_git_repo()) {
            get_git_branch(branch, sizeof(branch));
            const char *sep114 = use_utf8 ? "\033[38;5;114m\ue0b0\033[0m" : " | ";
            int written = snprintf(&temp[j], MAX_PROMPT - j,
                                   "\033[48;5;114m\033[38;5;232m %s \033[0m%s",
                                   branch[0] ? branch : "git", sep114);
            if (written > 0)
              j += (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          } else {
            int written = snprintf(&temp[j], MAX_PROMPT - j, "%s",
                                   use_utf8 ? "\033[38;5;240m\ue0b0\033[0m"
                                            : "-");
            if (written > 0)
              j += (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          }
        } else {
          /* Unknown directive: emit %<char> literally */
          if (j < MAX_PROMPT - 2) {
            temp[j++] = '%';
            temp[j++] = input_template[i];
          } else if (j < MAX_PROMPT - 1) {
            temp[j++] = '%';
          }
        }
      } else {
        temp[j++] = input_template[i];
      }
      i++;
    }
    if (j < MAX_PROMPT - 5) {
      int written = snprintf(&temp[j], MAX_PROMPT - j, "\033[0m");
      if (written > 0)
        j += (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
    }
    temp[j] = '\0';
    /* Ensure output is null-terminated and fits */
    strncpy(output, temp, MAX_PROMPT - 1);
    output[MAX_PROMPT - 1] = '\0';
  } else {
    char temp[MAX_PROMPT];
    int i = 0, j = 0;

    while (input_template[i] != '\0' && j < MAX_PROMPT - 1) {
      if (input_template[i] == '%' && input_template[i + 1] != '\0') {
        i++;
        if (input_template[i] == 'u') {
          struct passwd *pw = getpwuid(getuid());
          const char *sym = use_utf8 ? "\uf007" : "usr";
          const char *name = (pw && pw->pw_name) ? pw->pw_name : "unknown";
          int written = snprintf(&temp[j], MAX_PROMPT - j,
                                 "\033[1;38;5;81m[\033[0m\033[38;5;117m%s "
                                 "%s\033[0m\033[1;38;5;81m]\033[0m ",
                                 sym, name);
          if (written > 0)
            j += (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
        } else if (input_template[i] == 'h') {
          char hostname[HOST_NAME_MAX];
          const char *sym = use_utf8 ? "\uf233" : "host";
          if (gethostname(hostname, sizeof(hostname)) == 0) {
            hostname[sizeof(hostname) - 1] = '\0';
            int written = snprintf(&temp[j], MAX_PROMPT - j,
                                   "\033[1;38;5;214m[\033[0m\033[38;5;222m%s "
                                   "%s\033[0m\033[1;38;5;214m]\033[0m",
                                   sym, hostname);
            if (written > 0)
              j +=
                  (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          } else {
            int written = snprintf(&temp[j], MAX_PROMPT - j,
                                   "\033[1;38;5;214m[\033[0m\033[38;5;222m%s "
                                   "%s\033[0m\033[1;38;5;214m]\033[0m",
                                   sym, "host");
            if (written > 0)
              j +=
                  (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          }
        } else if (input_template[i] == 'd') {
          char cwd[PATH_MAX];
          const char *sym = use_utf8 ? "\uf07c" : "dir";
          if (getcwd(cwd, sizeof(cwd)) != NULL) {
            int written = snprintf(&temp[j], MAX_PROMPT - j,
                                   "\033[1;38;5;213m[\033[0m\033[38;5;219m%s "
                                   "%s\033[0m\033[1;38;5;213m]\033[0m",
                                   sym, cwd);
            if (written > 0)
              j +=
                  (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          } else {
            int written = snprintf(&temp[j], MAX_PROMPT - j,
                                   "\033[1;38;5;213m[\033[0m\033[38;5;219m%s "
                                   "%s\033[0m\033[1;38;5;213m]\033[0m",
                                   sym, ".");
            if (written > 0)
              j +=
                  (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          }
        } else if (input_template[i] == 'g') {
          const char *sym = use_utf8 ? "\ue725" : "git";
          char branch[64] = "";
          if (is_git_repo()) {
            get_git_branch(branch, sizeof(branch));
            int written = snprintf(&temp[j], MAX_PROMPT - j,
                                   "\033[1;38;5;114m[\033[0m\033[38;5;120m%s "
                                   "%s\033[0m\033[1;38;5;114m]\033[0m",
                                   sym, branch);
            if (written > 0)
              j +=
                  (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          } else {
            // Optional: visual separator if not in git repo
            int written =
                snprintf(&temp[j], MAX_PROMPT - j, "%s",
                         use_utf8 ? "\033[38;5;240m\ue0b0\033[0m" : "-");
            if (written > 0)
              j +=
                  (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
          }
        } else {
          /* Unknown directive: emit %<char> literally */
          if (j < MAX_PROMPT - 2) {
            temp[j++] = '%';
            temp[j++] = input_template[i];
          } else if (j < MAX_PROMPT - 1) {
            temp[j++] = '%';
          }
        }
      } else {
        temp[j++] = input_template[i];
      }
      i++;
    }
    /* Ensure prompt ends with a reset so colors don't bleed even if truncated */
    if (j < MAX_PROMPT - 5) {
      int written = snprintf(&temp[j], MAX_PROMPT - j, "\033[0m");
      if (written > 0)
        j += (written < (MAX_PROMPT - j) ? written : (MAX_PROMPT - j - 1));
    }
    temp[j] = '\0';
    /* Ensure output is null-terminated and fits */
    strncpy(output, temp, MAX_PROMPT - 1);
    output[MAX_PROMPT - 1] = '\0';
  }
}

int handle_builtin(char **args) {
  if (args[0] == NULL)
    return 0;

  // exit
  if (strcmp(args[0], "exit") == 0) {
    printf("Goodbye!\n");
    disable_raw_mode();
    save_history();
    exit(0);
  }

  // help
  if (strcmp(args[0], "help") == 0) {
    printf("MythSh built-in commands:\n"
           "  cd [dir]             Change working directory\n"
           "  config               Reload configuration from ~/.config/.mythsh or ~/.mythrc\n"
           "  theme <graphic|mini> Switch prompt theme\n"
           "  setprompt <template> Set custom prompt template (%%u, %%h, %%d, %%g, \\n)\n"
           "  mood <name>          Use preset mood (hacker, chill, gamer, lofi, ghoul)\n"
           "  todo <add|list|done> Manage tasks in ~/.myth_todo\n"
           "  help                 Show this help message\n"
           "  exit                 Exit MythSh\n");
    return 1;
  }

  // config
  if (strcmp(args[0], "config") == 0) {
    load_myshrc();
    printf("Configuration reloaded.\n");
    return 1;
  }

  // cd
  if (strcmp(args[0], "cd") == 0) {
    const char *target = args[1];
    if (target == NULL) {
      target = getenv("HOME");
      if (!target) {
        fprintf(stderr, "mythsh: cd: HOME not set\n");
        return 1;
      }
    }
    if (chdir(target) != 0) {
      perror("mythsh");
    }
    return 1;
  }

  // mood (predefined prompts)
  if (strcmp(args[0], "mood") == 0) {
    if (args[1] == NULL) {
      printf("Usage: mood <hacker|chill|gamer|lofi|ghoul>\n");
    } else if (strcmp(args[1], "hacker") == 0) {
      strncpy(current_prompt,
              "╭─\033[48;5;208m\033[38;5;232m \uf21b "
              "\033[0m\033[38;5;208m\ue0b0\033[0m mythsh-hacker "
              "\033[38;5;208m\ue0b0\033[0m\n"
              "╰─\uf061 ",
              MAX_PROMPT - 1);
      has_prompt_template = false;
    } else if (strcmp(args[1], "chill") == 0) {
      strncpy(current_prompt,
              "╭─\033[48;5;74m\033[38;5;232m \uea85 "
              "\033[0m\033[38;5;74m\ue0b0\033[0m mythsh-chill "
              "\033[38;5;74m\ue0b0\033[0m\n"
              "╰─\uf061 ",
              MAX_PROMPT - 1);
      has_prompt_template = false;
    } else if (strcmp(args[1], "gamer") == 0) {
      strncpy(current_prompt,
              "╭─\033[48;5;170m\033[38;5;232m \uf11b "
              "\033[0m\033[38;5;170m\ue0b0\033[0m mythsh-gamer "
              "\033[38;5;170m\ue0b0\033[0m\n"
              "╰─\uf061 ",
              MAX_PROMPT - 1);
      has_prompt_template = false;
    } else if (strcmp(args[1], "lofi") == 0) {
      strncpy(current_prompt,
              "╭─\033[48;5;183m\033[38;5;232m \uf001 "
              "\033[0m\033[38;5;183m\ue0b0\033[0m mythsh-lofi "
              "\033[38;5;183m\ue0b0\033[0m\n"
              "╰─\uf061 ",
              MAX_PROMPT - 1);
      has_prompt_template = false;
    } else if (strcmp(args[1], "ghoul") == 0) {
      strncpy(current_prompt,
              "╭─\033[48;5;250m\033[38;5;232m \ueefe "
              "\033[0m\033[38;5;250m\ue0b0\033[0m mythsh-ghoul "
              "\033[38;5;250m\ue0b0\033[0m\n"
              "╰─\uf061 ",
              MAX_PROMPT - 1);
      has_prompt_template = false;
    } else {
      printf("Unknown mood: %s\n", args[1]);
    }
    current_prompt[MAX_PROMPT - 1] = '\0';
    return 1;
  }

  // todo builtins: add/list/done
  if (strcmp(args[0], "todo") == 0) {
    if (args[1] == NULL) {
      printf("Usage: todo [add|list|done]\n");
    } else if (strcmp(args[1], "add") == 0) {
      if (args[2] == NULL) {
        printf("Usage: todo add <task>\n");
      } else {
        /* join remaining args into one string so tasks can have spaces */
        char task[MAX_INPUTS];
        task[0] = '\0';
        size_t pos = 0;
        for (int k = 2; args[k] != NULL; k++) {
          size_t need = strlen(args[k]);
          if (pos + need + 2 >= sizeof(task))
            break;
          if (pos != 0) {
            task[pos++] = ' ';
          }
          memcpy(&task[pos], args[k], need);
          pos += need;
          task[pos] = '\0';
        }
        todo_add(task);
      }
    } else if (strcmp(args[1], "list") == 0) {
      todo_list();
    } else if (strcmp(args[1], "done") == 0) {
      if (args[2] == NULL) {
        printf("Usage: todo done <id>\n");
      } else {
        todo_done(atoi(args[2]));
      }
    } else {
      printf("Invalid todo command\n");
    }
    return 1;
  }

  // setprompt: all remaining args are joined to form the template
  if (strcmp(args[0], "setprompt") == 0 && args[1] != NULL) {
    char new_prompt[MAX_PROMPT];
    size_t pos = 0;
    new_prompt[0] = '\0';
    for (int k = 1; args[k] != NULL; k++) {
      size_t need = strlen(args[k]);
      if (pos + need + 2 >= sizeof(new_prompt))
        break;
      if (pos != 0)
        new_prompt[pos++] = ' ';
      memcpy(&new_prompt[pos], args[k], need);
      pos += need;
      new_prompt[pos] = '\0';
    }
    new_prompt[MAX_PROMPT - 1] = '\0';
    replace_escaped_newlines(new_prompt, sizeof(new_prompt));
    strncpy(current_prompt_template, new_prompt, MAX_PROMPT - 1);
    current_prompt_template[MAX_PROMPT - 1] = '\0';
    has_prompt_template = true;
    build_prompt(current_prompt_template, current_prompt);
    return 1; // handled
  }

  if (strcmp(args[0], "theme") == 0 && args[1] != NULL) {
    strncpy(theme, args[1], sizeof(theme) - 1);
    theme[sizeof(theme) - 1] = '\0';
    return 1;
  }

  return 0;
}

char *trim_whitespace(char *str) {
  char *end;

  while (isspace((unsigned char)*str))
    str++;

  if (*str == 0)
    return str;

  end = str + strlen(str) - 1;
  while (end > str && isspace((unsigned char)*end))
    end--;

  end[1] = '\0';

  return str;
}

void load_myshrc() {
  char path[PATH_MAX];
  FILE *file = NULL;

  const char *home = getenv("HOME");
  if (!home)
    return;

  // 1. Try ~/.config/.mythsh
  snprintf(path, sizeof(path), "%s/.config/.mythsh", home);
  file = fopen(path, "r");

  // 2. Fallback to ~/.mythrc
  if (!file) {
    snprintf(path, sizeof(path), "%s/.mythrc", home);
    file = fopen(path, "r");
  }

  if (!file)
    return; // no rc file, skip

  char line[MAX_INPUTS];

  while (fgets(line, sizeof(line), file)) {
    char *p = line;
    // Skip leading whitespace
    while (isspace((unsigned char)*p))
      p++;

    // Skip comments and empty lines
    if (*p == '#' || *p == '\0' || *p == '\n')
      continue;

    // Look for '='
    char *delim = strchr(p, '=');
    if (delim) {
      *delim = '\0';
      char *key = trim_whitespace(p);
      char *val = trim_whitespace(delim + 1);

      if (strcmp(key, "theme") == 0) {
        strncpy(theme, val, sizeof(theme) - 1);
        theme[sizeof(theme) - 1] = '\0';
      } else if (strcmp(key, "style") == 0) {
        set_prompt_by_preset(val);
      } else if (strcmp(key, "prompt") == 0) {
        strncpy(current_prompt_template, val, MAX_PROMPT - 1);
        current_prompt_template[MAX_PROMPT - 1] = '\0';
        replace_escaped_newlines(current_prompt_template, MAX_PROMPT);
        has_prompt_template = true;
      }
    }
  }
  
  // Refresh prompt after loading config
  if (has_prompt_template) {
    build_prompt(current_prompt_template, current_prompt);
  }

  fclose(file);
}

void enable_raw_mode(void) {
  if (!isatty(STDIN_FILENO) || raw_mode_enabled)
    return;
  if (tcgetattr(STDIN_FILENO, &orig_term) == -1) // save original terminal state
    return;
  struct termios term = orig_term;
  term.c_lflag &= ~(ICANON | ECHO); // disable canonical mode and echo
  term.c_cc[VMIN] = 1;              // minimum number of characters for read
  term.c_cc[VTIME] = 0;             // timeout in deciseconds
  if (tcsetattr(STDIN_FILENO, TCSANOW, &term) == 0)
    raw_mode_enabled = true;
}

void disable_raw_mode(void) {
  if (!raw_mode_enabled)
    return;
  tcsetattr(STDIN_FILENO, TCSANOW, &orig_term);
  raw_mode_enabled = false;
}
void execute_pipeline(char *input) {
  char *commands[MAX_ARGS];
  int num_cmds = 0;

  // Split by |
  char *cmd = strtok(input, "|");
  while (cmd != NULL && num_cmds < MAX_ARGS) {
    commands[num_cmds++] = cmd;
    cmd = strtok(NULL, "|");
  }

  int i;
  int pipefd[2];
  int prev_fd = -1;

  for (i = 0; i < num_cmds; i++) {
    if (i < num_cmds - 1) {
      if (pipe(pipefd) < 0) {
        perror("pipe");
        return;
      }
    }

    pid_t pid = fork();
    if (pid == 0) {
      // Child
      if (prev_fd != -1) {
        dup2(prev_fd, STDIN_FILENO);
        close(prev_fd);
      }
      if (i < num_cmds - 1) {
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        close(pipefd[0]); // Close read end
      }

      char *args[MAX_ARGS];
      parse_input(commands[i], args);

      if (args[0] == NULL)
        exit(0);

      // Handle builtins in pipeline
      if (handle_builtin(args)) {
        exit(0);
      }

      execvp(args[0], args);
      fprintf(stderr, "mythsh: %s: %s\n", args[0], strerror(errno));
      exit(127);

    } else if (pid < 0) {
      perror("fork");
      return;
    }

    // Parent
    if (prev_fd != -1) {
      close(prev_fd);
    }
    if (i < num_cmds - 1) {
      close(pipefd[1]);
      prev_fd = pipefd[0];
    }
  }

  // Wait for all children
  for (i = 0; i < num_cmds; i++) {
    wait(NULL);
  }
}

static void clear_prompt_lines(void) {
  printf("\r\033[K");
  int lines = 0;
  for (int i = 0; current_prompt[i]; i++) {
    if (current_prompt[i] == '\n')
      lines++;
  }
  for (int i = 0; i < lines; i++) {
    printf("\033[A\033[K");
  }
}

int main(void) {
  load_myshrc();
  enable_raw_mode();
  load_history();

  char input[MAX_INPUTS];
  char *args[MAX_ARGS];
  int pos = 0;
  bool interactive = isatty(STDIN_FILENO);

  pid_t pid;
  int status;

  while (1) {
    pos = 0;
    if (has_prompt_template) {
      build_prompt(current_prompt_template, current_prompt);
    }
    memset(input, 0, sizeof(input));
    if (interactive) {
      printf("%s", current_prompt);
      fflush(stdout);
    }

    bool got_eof = false;
    while (1) {
      int c = getchar();

      if (c == EOF) {
        got_eof = true;
        break;
      } else if (c == 4 && pos == 0) { // Ctrl+D on empty line
        putchar('\n');
        got_eof = true;
        break;
      } else if (c == 12) { // Ctrl+L
        printf("\033[2J\033[H%s%s", current_prompt, input);
        fflush(stdout);
      } else if (c == '\n' || c == '\r') { // Enter
        if (interactive)
          putchar('\n');
        break;
      } else if (c == 127 || c == '\b') { // Backspace
        if (pos > 0) {
          pos--;
          input[pos] = '\0';
          printf("\b \b");
          fflush(stdout);
        }
      } else if (c == '\033') { // Arrow keys
        int c2 = getchar();
        if (c2 == '[') {
          int dir = getchar();

          if (dir == 'A') { // UP
            if (history_index > 0) {
              history_index--;
              clear_prompt_lines();
              printf("\r%s%s", current_prompt, history[history_index]);
              fflush(stdout);
              strncpy(input, history[history_index], sizeof(input) - 1);
              input[sizeof(input) - 1] = '\0';
              pos = (int)strnlen(input, sizeof(input));
            }
          } else if (dir == 'B') { // DOWN
            if (history_index < history_count - 1) {
              history_index++;
              clear_prompt_lines();
              printf("\r%s%s", current_prompt, history[history_index]);
              fflush(stdout);
              strncpy(input, history[history_index], sizeof(input) - 1);
              input[sizeof(input) - 1] = '\0';
              pos = (int)strnlen(input, sizeof(input));
            } else {
              clear_prompt_lines();
              printf("\r%s", current_prompt);
              fflush(stdout);
              input[0] = '\0';
              pos = 0;
              history_index = history_count;
            }
          }
        }
      } else if (c >= 32 || (unsigned char)c >= 128) { // printable / UTF-8 byte
        if (pos < (int)sizeof(input) - 1) {
          input[pos++] = (char)c;
          if (interactive) {
            putchar(c);
            fflush(stdout);
          }
        } else {
          if (interactive) {
            putchar('\a');
            fflush(stdout);
          }
        }
      }
    }

    if (got_eof && pos == 0)
      break;

    if (pos > 0) {
      input[pos] = '\0';

      // add to history
      if (history_count == 0 ||
          strcmp(history[history_count - 1], input) != 0) {
        if (history_count < MAX_HISTORY)
          history[history_count++] = strdup(input);
      }
      history_index = history_count;
    }

    if (strcmp(input, "exit") == 0)
      break;

    if (strchr(input, '|')) {
      disable_raw_mode();
      execute_pipeline(input);
      enable_raw_mode();
      if (got_eof)
        break;
      continue;
    }

    parse_input(input, args);

    if (args[0] == NULL) {
      if (got_eof)
        break;
      continue;
    }

    if (handle_builtin(args)) {
      if (got_eof)
        break;
      continue;
    }

    disable_raw_mode();
    pid = fork();

    if (pid == 0) { // child
      execvp(args[0], args);
      fprintf(stderr, "mythsh: %s: %s\n", args[0], strerror(errno));
      _exit(127);
    } else if (pid > 0) { // parent
      waitpid(pid, &status, 0);
    } else {
      perror("mythsh: fork error");
    }
    enable_raw_mode();

    if (got_eof)
      break;
  }

  disable_raw_mode();
  save_history();

  return 0;
}
