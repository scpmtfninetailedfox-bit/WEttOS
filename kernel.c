typedef unsigned int size_t;

/* ACPI структуры */
typedef unsigned int uint32_t;
typedef unsigned char uint8_t;

struct RSDPDescriptor {
    char Signature[8];
    uint8_t Checksum;
    char OEMID[6];
    uint8_t Revision;
    uint32_t RsdtAddress;
} __attribute__((packed));

struct ACPISDTHeader {
    char Signature[4];
    uint32_t Length;
    uint8_t Revision;
    uint8_t Checksum;
    char OEMID[6];
    char OEMTableID[8];
    uint32_t OEMRevision;
    uint32_t CreatorID;
    uint32_t CreatorRevision;
} __attribute__((packed));

struct ACPISDTHeader *rsdt = 0;
struct ACPISDTHeader *fadt = 0;
int acpi_ready = 0;

/* Конец. */

/* Прототипы функций */
void print_kofetch(void);

/* VGA colours */
enum vga_color {
    VGA_COLOR_BLACK = 0, VGA_COLOR_BLUE = 1, VGA_COLOR_GREEN = 2, VGA_COLOR_CYAN = 3,
    VGA_COLOR_RED = 4, VGA_COLOR_MAGENTA = 5, VGA_COLOR_BROWN = 6, VGA_COLOR_LIGHT_GREY = 7,
    VGA_COLOR_DARK_GREY = 8, VGA_COLOR_LIGHT_BLUE = 9, VGA_COLOR_LIGHT_GREEN = 10,
    VGA_COLOR_LIGHT_CYAN = 11, VGA_COLOR_LIGHT_RED = 12, VGA_COLOR_LIGHT_MAGENTA = 13,
    VGA_COLOR_LIGHT_BROWN = 14, VGA_COLOR_WHITE = 15,
};

enum ui_theme {
    THEME_DARK = 0,
    THEME_BLUE = 1,
    THEME_GREEN = 2
};

static inline unsigned char vga_entry_color(enum vga_color fg, enum vga_color bg) { return fg | bg << 4; }
static inline unsigned short vga_entry(unsigned char uc, unsigned char color) { return (unsigned short) uc | (unsigned short) color << 8; }

size_t terminal_row;
size_t terminal_column;
unsigned char terminal_color;
unsigned short *terminal_buffer;
int ui_theme = THEME_BLUE;
int clock_enabled = 1;
int random_seed = 1337;
int guess_target = -1;

/* Буфер прокрутки */
#define SCROLLBACK_LINES 200
char scrollback_buffer[SCROLLBACK_LINES][80];
int scrollback_count = 0;
int scrollback_view = 0;
static unsigned short scrollback_saved_screen[25][80];
static int scrollback_screen_saved = 0;
static size_t scrollback_saved_row = 0;
static size_t scrollback_saved_column = 0;

void scrollback_add_line(void) {
    // Сохраняем верхнюю строку экрана перед скроллингом
    if (scrollback_count < SCROLLBACK_LINES) {
        for (int x = 0; x < 80; x++) {
            scrollback_buffer[scrollback_count][x] = 
                (char)(terminal_buffer[x] & 0xFF);
        }
        scrollback_count++;
    } else {
        // Сдвигаем весь буфер вверх
        for (int i = 0; i < SCROLLBACK_LINES - 1; i++) {
            for (int x = 0; x < 80; x++) {
                scrollback_buffer[i][x] = scrollback_buffer[i + 1][x];
            }
        }
        for (int x = 0; x < 80; x++) {
            scrollback_buffer[SCROLLBACK_LINES - 1][x] = 
                (char)(terminal_buffer[x] & 0xFF);
        }
    }
}

static inline unsigned char inb(unsigned short port) {
    unsigned char ret;
    __asm__ __volatile__("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static inline void outb(unsigned short port, unsigned char val) {
    __asm__ __volatile__("outb %0, %1" : : "a"(val), "Nd"(port));
}

void update_cursor(int x, int y) {
    unsigned short pos = y * 80 + x;
    outb(0x3D4, 0x0F);
    outb(0x3D5, (unsigned char)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (unsigned char)((pos >> 8) & 0xFF));
}

void terminal_set_default_color(void) {
    if (ui_theme == THEME_GREEN) {
        terminal_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    } else if (ui_theme == THEME_DARK) {
        terminal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    } else {
        terminal_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLUE);
    }
}

void terminal_initialize(void) {
    terminal_row = 0;
    terminal_column = 0;
    terminal_set_default_color();
    terminal_buffer = (unsigned short *)0xB8000;
    for (size_t y = 0; y < 25; y++) {
        for (size_t x = 0; x < 80; x++) {
            terminal_buffer[y * 80 + x] = vga_entry(' ', terminal_color);
        }
    }
    update_cursor(terminal_column, terminal_row);
}

void terminal_putentryat(char c, unsigned char color, size_t x, size_t y) {
    terminal_buffer[y * 80 + x] = vga_entry(c, color);
}

void terminal_scroll(void) {
    // Сохраняем верхнюю строку перед удалением
    scrollback_add_line();
    
    for (size_t y = 1; y < 25; y++) {
        for (size_t x = 0; x < 80; x++) {
            terminal_buffer[(y - 1) * 80 + x] = terminal_buffer[y * 80 + x];
        }
    }
    for (size_t x = 0; x < 80; x++) {
        terminal_buffer[24 * 80 + x] = vga_entry(' ', terminal_color);
    }
    terminal_row = 24;
    update_cursor(terminal_column, terminal_row);
}

void terminal_putchar(char c) {
    if (c == '\n') {
        terminal_column = 0;
        if (++terminal_row == 25) terminal_scroll();
        update_cursor(terminal_column, terminal_row);
        return;
    }
    if (c == '\r') {
        terminal_column = 0;
        update_cursor(terminal_column, terminal_row);
        return;
    }
    if (c == '\t') {
        for (int i = 0; i < 4; i++) {
            terminal_putchar(' ');
        }
        return;
    }
    if (c == '\b') {
        if (terminal_column > 0) {
            terminal_column--;
            terminal_putentryat(' ', terminal_color, terminal_column, terminal_row);
        }
        update_cursor(terminal_column, terminal_row);
        return;
    }
    terminal_putentryat(c, terminal_color, terminal_column, terminal_row);
    if (++terminal_column == 80) {
        terminal_column = 0;
        if (++terminal_row == 25) terminal_scroll();
    }
    update_cursor(terminal_column, terminal_row);
}

void terminal_write(const char *data) {
    size_t i = 0;
    while (data[i] != '\0') {
        terminal_putchar(data[i]);
        i++;
    }
}

void terminal_write_dec(int value) {
    char buffer[16];
    int idx = 0;
    if (value == 0) {
        terminal_putchar('0');
        return;
    }
    while (value > 0) {
        buffer[idx++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while (idx > 0) {
        terminal_putchar(buffer[--idx]);
    }
}

const char scancode_to_char[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0,  'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',
    0, '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0,  ' ', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    '-', 0, 0, 0, '+', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

int strcmp(const char *s1, const char *s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char *)s1 - *(const unsigned char *)s2;
}

size_t strlen(const char *s) {
    size_t len = 0;
    while (s[len] != '\0') len++;
    return len;
}

void strcpy(char *dst, const char *src) {
    size_t i = 0;
    while (src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

int isspace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

int atoi(const char *s) {
    int result = 0;
    int sign = 1;
    if (*s == '-') {
        sign = -1;
        s++;
    }
    while (*s >= '0' && *s <= '9') {
        result = result * 10 + (*s - '0');
        s++;
    }
    return result * sign;
}

char cmd_buffer[256];
int cmd_len = 0;

void read_rtc_time(int *hour, int *minute, int *second) {
    unsigned char regb;
    unsigned char h, m, s;

    outb(0x70, 0x0B);
    regb = inb(0x71);

    outb(0x70, 0x00);
    s = inb(0x71);
    outb(0x70, 0x02);
    h = inb(0x71);
    outb(0x70, 0x01);
    m = inb(0x71);

    if (!(regb & 0x04)) {
        s = ((s >> 4) * 10) + (s & 0x0F);
        m = ((m >> 4) * 10) + (m & 0x0F);
        h = ((h >> 4) * 10) + (h & 0x0F);
    }

    *hour = h;
    *minute = m;
    *second = s;
}

void init_random_seed(void) {
    int hour, minute, second;
    read_rtc_time(&hour, &minute, &second);
    random_seed = (hour * 60 + minute) * 60 + second + 17;
}

int rand_int(void) {
    random_seed = random_seed * 1103515245 + 12345;
    return (random_seed / 65536) % 32768;
}

void print_time(void) {
    int hour, minute, second;
    read_rtc_time(&hour, &minute, &second);
    terminal_write("Time: ");
    if (hour < 10) terminal_putchar('0');
    terminal_write_dec(hour);
    terminal_putchar(':');
    if (minute < 10) terminal_putchar('0');
    terminal_write_dec(minute);
    terminal_putchar(':');
    if (second < 10) terminal_putchar('0');
    terminal_write_dec(second);
    terminal_write("\n");
}

void print_prompt(void) {
    if (clock_enabled) {
        int hour, minute, second;
        read_rtc_time(&hour, &minute, &second);
        terminal_write("WEttOS [");
        if (hour < 10) terminal_putchar('0');
        terminal_write_dec(hour);
        terminal_putchar(':');
        if (minute < 10) terminal_putchar('0');
        terminal_write_dec(minute);
        terminal_putchar(':');
        if (second < 10) terminal_putchar('0');
        terminal_write_dec(second);
        terminal_write("]> ");
    } else {
        terminal_write("WEttOS> ");
    }
}

void print_logo(void) {
    terminal_write(" __        __ _____ _   _    ___  ____  \n");
    terminal_write(" \\ \\      / /| ____| |_| |_ / _ \\/ ___| \n");
    terminal_write("  \\ \\ /\\ / / |  _| | __| __| | | \\___ \\ \n");
    terminal_write("   \\ V  V /  | |___| |_| |_| |_| |___) |\n");
    terminal_write("    \\_/\\_/   |_____|\\__|\\__|\\___/|____/ \n");
}

void print_boot_screen(void) {
    terminal_initialize();
    terminal_color = vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLUE);
    terminal_write("====================================\n");
    terminal_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLUE);
    terminal_write("      WEttOS - Baremetal Desktop\n");
    terminal_color = vga_entry_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLUE);
    terminal_write("    [games] [settings] [time] [help]\n");
    terminal_color = vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLUE);
    terminal_write("====================================\n");
    terminal_color = vga_entry_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLUE);
    terminal_write("    Open-source | Built with AI for fun\n");
    terminal_write("    Try help, desktop, games, settings\n");
    terminal_color = vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK);
    terminal_write("\n");
}

void print_desktop(void) {
    terminal_initialize();
    terminal_color = vga_entry_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLUE);
    terminal_write("+----------------------------------+\n");
    terminal_write("| WEttOS Desktop                   |\n");
    terminal_write("| Apps: games settings time help   |\n");
    terminal_write("| Status: ready                    |\n");
    terminal_write("+----------------------------------+\n");
    terminal_color = vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK);
    terminal_write("\n");
    terminal_write("Type help to see the command menu.\n");
}

void print_help(void) {
    terminal_write("Available commands:\n");
    terminal_write("  help        - show this help\n");
    terminal_write("  info        - show info about this OS\n");
    terminal_write("  whoami      - show profile\n");
    terminal_write("  clear       - clear the screen\n");
    terminal_write("  desktop     - show the desktop\n");
    terminal_write("  time        - show the time\n");
    terminal_write("  settings    - open the settings\n");
    terminal_write("  reboot      - restart the PC\n");
    terminal_write("  games       - list of games\n");
    terminal_write("  dice        - roll a die\n");
    terminal_write("  guess <n>   - guess a number 1..10\n");
    terminal_write("  echo <text> - print text\n");
    terminal_write("  logo        - print the logo\n");
    terminal_write("  repeat n x  - print x n times\n");
    terminal_write("  setcolor    - change text color\n");
    terminal_write("  resetcolor  - reset to the default color\n");
}

void set_terminal_color_from_name(const char *name) {
    if (strcmp(name, "black") == 0) {
        terminal_color = vga_entry_color(VGA_COLOR_BLACK, VGA_COLOR_BLACK);
    } else if (strcmp(name, "blue") == 0) {
        terminal_color = vga_entry_color(VGA_COLOR_BLUE, VGA_COLOR_BLACK);
    } else if (strcmp(name, "green") == 0) {
        terminal_color = vga_entry_color(VGA_COLOR_GREEN, VGA_COLOR_BLACK);
    } else if (strcmp(name, "cyan") == 0) {
        terminal_color = vga_entry_color(VGA_COLOR_CYAN, VGA_COLOR_BLACK);
    } else if (strcmp(name, "red") == 0) {
        terminal_color = vga_entry_color(VGA_COLOR_RED, VGA_COLOR_BLACK);
    } else if (strcmp(name, "magenta") == 0) {
        terminal_color = vga_entry_color(VGA_COLOR_MAGENTA, VGA_COLOR_BLACK);
    } else if (strcmp(name, "yellow") == 0) {
        terminal_color = vga_entry_color(VGA_COLOR_BROWN, VGA_COLOR_BLACK);
    } else if (strcmp(name, "white") == 0) {
        terminal_color = vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK);
    } else {
        terminal_write("Unknown color. Try black, blue, green, cyan, red, magenta, yellow, white\n");
    }
}

void print_settings(void) {
    terminal_write("Settings:\n");
    terminal_write("  theme: ");
    if (ui_theme == THEME_DARK) {
        terminal_write("dark\n");
    } else if (ui_theme == THEME_GREEN) {
        terminal_write("green\n");
    } else {
        terminal_write("blue\n");
    }
    terminal_write("  clock: ");
    terminal_write(clock_enabled ? "on\n" : "off\n");
    terminal_write("Commands: settheme, clock\n");
}

void set_theme_from_name(const char *name) {
    if (strcmp(name, "dark") == 0) {
        ui_theme = THEME_DARK;
        terminal_write("Theme: dark\n");
    } else if (strcmp(name, "blue") == 0) {
        ui_theme = THEME_BLUE;
        terminal_write("Theme: blue\n");
    } else if (strcmp(name, "green") == 0) {
        ui_theme = THEME_GREEN;
        terminal_write("Theme: green\n");
    } else {
        terminal_write("Use dark, blue or green\n");
    }
}

void show_games(void) {
    terminal_write("Games:\n");
    terminal_write("  dice        - roll a die\n");
    terminal_write("  guess <n>   - guess a number 1..10\n");
}

void play_dice(void) {
    int value = (rand_int() % 6) + 1;
    terminal_write("Die: ");
    terminal_write_dec(value);
    terminal_write("\n");
}

void play_guess(const char *arg) {
    int value = atoi(arg);
    if (guess_target < 0) {
        guess_target = (rand_int() % 10) + 1;
    }
    if (value < 1 || value > 10) {
        terminal_write("Enter a number from 1 to 10\n");
        return;
    }
    if (value == guess_target) {
        terminal_write("Correct! A new round has started.\n");
        guess_target = -1;
    } else if (value < guess_target) {
        terminal_write("Too low!\n");
    } else {
        terminal_write("Too high!\n");
    }
}

/* ========== НАЧАЛО ФУНКЦИЙ ACPI ========== */

struct RSDPDescriptor *find_rsdp(void) {
    unsigned char *start = (unsigned char *)0x000E0000;
    unsigned char *end = (unsigned char *)0x000FFFFF;
    const char *signature = "RSD PTR ";
    
    terminal_write("ACPI: Searching for RSDP...\n");
    
    for (unsigned char *ptr = start; ptr < end; ptr += 16) {
        int found = 1;
        for (int i = 0; i < 8; i++) {
            if (ptr[i] != signature[i]) {
                found = 0;
                break;
            }
        }
        
        if (found) {
            struct RSDPDescriptor *rsdp = (struct RSDPDescriptor *)ptr;
            
            unsigned char sum = 0;
            for (unsigned int i = 0; i < sizeof(struct RSDPDescriptor); i++) {
                sum += ptr[i];
            }
            
            if (sum == 0) {
                terminal_write("ACPI: RSDP found and checksum valid!\n");
                return rsdp;
            }
        }
    }
    
    terminal_write("ACPI: RSDP not found!\n");
    return 0;
}

int acpi_check_checksum(struct ACPISDTHeader *table) {
    unsigned char sum = 0;
    for (unsigned int i = 0; i < table->Length; i++) {
        sum += ((unsigned char *)table)[i];
    }
    return sum == 0;
}

struct ACPISDTHeader *find_acpi_table(const char *signature) {
    if (!rsdt || !acpi_ready) return 0;
    
    unsigned int entries = (rsdt->Length - sizeof(struct ACPISDTHeader)) / 4;
    uint32_t *entry = (uint32_t *)((unsigned char *)rsdt + sizeof(struct ACPISDTHeader));
    
    terminal_write("ACPI: Searching for ");
    terminal_write(signature);
    terminal_write("...\n");
    
    char sig[5];
    for (unsigned int i = 0; i < entries; i++) {
        struct ACPISDTHeader *table = (struct ACPISDTHeader *)(unsigned int)entry[i];
        
        for (int j = 0; j < 4; j++) sig[j] = table->Signature[j];
        sig[4] = '\0';
        
        int match = 1;
        for (int j = 0; j < 4 && signature[j]; j++) {
            if (sig[j] != signature[j]) {
                match = 0;
                break;
            }
        }
        
        if (match && acpi_check_checksum(table)) {
            terminal_write("ACPI: Found ");
            terminal_write(sig);
            terminal_write(" table!\n");
            return table;
        }
    }
    
    terminal_write("ACPI: ");
    terminal_write(signature);
    terminal_write(" not found\n");
    return 0;
}

void acpi_init(void) {
    terminal_write("=== ACPI Initialization ===\n");
    
    struct RSDPDescriptor *rsdp = find_rsdp();
    if (!rsdp) {
        terminal_write("ACPI: Disabled (no RSDP)\n");
        return;
    }
    
    rsdt = (struct ACPISDTHeader *)(unsigned int)rsdp->RsdtAddress;
    
    if (!acpi_check_checksum(rsdt)) {
        terminal_write("ACPI: RSDT checksum invalid!\n");
        return;
    }
    
    terminal_write("ACPI: RSDT is valid\n");
    terminal_write("ACPI: OEM: ");
    for (int i = 0; i < 6; i++) {
        terminal_putchar(rsdt->OEMID[i]);
    }
    terminal_write("\n");
    
    fadt = find_acpi_table("FACP");
    
    if (fadt) {
        terminal_write("ACPI: FADT loaded successfully!\n");
        acpi_ready = 1;
    }
    
    terminal_write("=== ACPI Init Complete ===\n");
}

void acpi_info(void) {
    if (!acpi_ready) {
        terminal_write("ACPI is not available\n");
        return;
    }
    
    terminal_write("ACPI Information:\n");
    terminal_write("  Status: active\n");
    terminal_write("  RSDT loaded: yes\n");
    terminal_write("  FADT loaded: yes\n");
}

/* kofetch (сохранён в коде, но отключён в execute_command) */
void print_kofetch(void) {
    /* Сохраняем текущий цвет */
    unsigned char old_color = terminal_color;
    
    /* ASCII арт (синий) */
    terminal_color = vga_entry_color(VGA_COLOR_LIGHT_BLUE, VGA_COLOR_BLACK);
    
    const char *art[] = {
        " __        __ _____ _   _    ___  ____  ",
        " \\ \\      / /| ____| |_| |_ / _ \\/ ___| ",
        "  \\ \\ /\\ / / |  _| | __| __| | | \\___ \\ ",
        "   \\ V  V /  | |___| |_| |_| |_| |___) |",
        "    \\_/\\_/   |_____|\\__|\\__|\\___/|____/ "
    };
    
    /* Выводим арт */
    for (int i = 0; i < 5; i++) {
        terminal_write(art[i]);
        terminal_write("\n");
    }
    
    /* Информация о системе (белый) */
    terminal_color = vga_entry_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK);
    
    terminal_write("\n");
    terminal_write("+-------------------------------------------+\n");
    terminal_write("|              WEttOS v1.0.0                |\n");
    terminal_write("+-------------------------------------------+\n");
    
    /* Информация об ОС */
    terminal_write("| OS:      WEttOS (32-bit, open-source)     |\n");
    terminal_write("| Kernel:  Bare-metal monolithic            |\n");
    terminal_write("| Shell:   WEttOS Shell                     |\n");
    
    /* Время */
    int hour, minute, second;
    read_rtc_time(&hour, &minute, &second);
    terminal_write("| Uptime:  ");
    if (hour < 10) terminal_putchar('0');
    terminal_write_dec(hour);
    terminal_putchar(':');
    if (minute < 10) terminal_putchar('0');
    terminal_write_dec(minute);
    terminal_putchar(':');
    if (second < 10) terminal_putchar('0');
    terminal_write_dec(second);
    terminal_write("                          |\n");
    
    /* Память */
    terminal_write("| Memory:  32 MB (QEMU default)             |\n");
    terminal_write("| Display: 80x25 VGA Text Mode              |\n");
    
    /* ACPI статус */
    terminal_write("| ACPI:    ");
    terminal_write(acpi_ready ? "Enabled" : "Not available");
    terminal_write("                        |\n");
    
    /* Тема */
    terminal_write("| Theme:   ");
    if (ui_theme == THEME_DARK) terminal_write("Dark");
    else if (ui_theme == THEME_GREEN) terminal_write("Green");
    else terminal_write("Blue");
    terminal_write("                            |\n");
    
    /* Описание */
    terminal_write("| Built:   with AI just for fun             |\n");
    terminal_write("| License: Open Source                      |\n");
    
    terminal_write("+-------------------------------------------+\n");
    terminal_write("\n");
    terminal_write("   \"");
    
    /* Случайная цитата */
    const char *quotes[] = {
        "Making an OS is fun!",
        "Born to code, forced to debug",
        "Bare metal is the way",
        "echo 'Hello, World!' > /dev/life",
        "Keep calm and kernel on",
        "Real programmers write their own OS",
        "Roses are red, violets are blue, unexpected '{' on line 42"
    };
    terminal_write(quotes[rand_int() % 7]);
    terminal_write("\"\n");
    
    /* Восстанавливаем цвет */
    terminal_color = old_color;
}

/* ========== КОНЕЦ ФУНКЦИЙ ACPI ========== */

void execute_command(void) {
    if (cmd_len == 0) return;

    cmd_buffer[cmd_len] = '\0';

    char command[32];
    char args[256];
    char *p = cmd_buffer;

    while (*p && isspace(*p)) p++;
    size_t i = 0;
    while (*p && !isspace(*p) && i < 31) {
        command[i++] = *p++;
    }
    command[i] = '\0';

    while (*p && isspace(*p)) p++;
    strcpy(args, p);

    if (strcmp(command, "help") == 0) {
        print_help();
    } else if (strcmp(command, "acpi") == 0) {
        acpi_info();
    /* kofetch временно отключён:
    } else if (strcmp(command, "kofetch") == 0 || strcmp(command, "neofetch") == 0) {
        print_kofetch();
    */
    } else if (strcmp(command, "info") == 0 || strcmp(command, "about") == 0) {
        terminal_write("WEttOS is an open-source bare-metal OS built with AI for fun.\n");
        terminal_write("It has a VGA terminal, keyboard input and a simple shell.\n");
    } else if (strcmp(command, "whoami") == 0) {
        terminal_write("WEttOS is an open-source project built with AI just for fun.\n");
        terminal_write("Running bare-metal x86.\n");
    } else if (strcmp(command, "clear") == 0 || strcmp(command, "cls") == 0) {
        terminal_initialize();
    } else if (strcmp(command, "echo") == 0) {
        terminal_write(args);
        terminal_write("\n");
    } else if (strcmp(command, "logo") == 0) {
        print_logo();
    } else if (strcmp(command, "repeat") == 0) {
        char count_str[32];
        char text[256];
        char *arg_ptr = args;

        while (*arg_ptr && isspace(*arg_ptr)) arg_ptr++;
        size_t j = 0;
        while (*arg_ptr && !isspace(*arg_ptr) && j < 31) {
            count_str[j++] = *arg_ptr++;
        }
        count_str[j] = '\0';
        while (*arg_ptr && isspace(*arg_ptr)) arg_ptr++;
        strcpy(text, arg_ptr);

        int count = atoi(count_str);
        if (count > 0 && count <= 20) {
            for (int k = 0; k < count; k++) {
                terminal_write(text);
                terminal_write("\n");
            }
        } else {
            terminal_write("Repeat count should be between 1 and 20.\n");
        }
    } else if (strcmp(command, "setcolor") == 0) {
        char color_name[32];
        char *arg_ptr = args;
        size_t n = 0;

        while (*arg_ptr && isspace(*arg_ptr)) arg_ptr++;
        while (*arg_ptr && !isspace(*arg_ptr) && n < 31) {
            color_name[n++] = *arg_ptr++;
        }
        color_name[n] = '\0';
        set_terminal_color_from_name(color_name);
    } else if (strcmp(command, "resetcolor") == 0) {
        terminal_set_default_color();
    } else if (strcmp(command, "desktop") == 0) {
        print_desktop();
    } else if (strcmp(command, "time") == 0) {
        print_time();
    } else if (strcmp(command, "settings") == 0) {
        print_settings();
    } else if (strcmp(command, "settheme") == 0) {
        char theme_name[16];
        char *arg_ptr = args;
        size_t n = 0;
        while (*arg_ptr && isspace(*arg_ptr)) arg_ptr++;
        while (*arg_ptr && !isspace(*arg_ptr) && n < 15) {
            theme_name[n++] = *arg_ptr++;
        }
        theme_name[n] = '\0';
        set_theme_from_name(theme_name);
    } else if (strcmp(command, "clock") == 0) {
        char state[8];
        char *arg_ptr = args;
        size_t n = 0;
        while (*arg_ptr && isspace(*arg_ptr)) arg_ptr++;
        while (*arg_ptr && !isspace(*arg_ptr) && n < 7) {
            state[n++] = *arg_ptr++;
        }
        state[n] = '\0';
        if (strcmp(state, "on") == 0) {
            clock_enabled = 1;
            terminal_write("Clock enabled\n");
        } else if (strcmp(state, "off") == 0) {
            clock_enabled = 0;
            terminal_write("Clock disabled\n");
        } else {
            terminal_write("Use on or off\n");
        }
    } else if (strcmp(command, "reboot") == 0) {
        terminal_write("Rebooting...\n");
        outb(0x64, 0xFE);
        for (;;) {
            __asm__ __volatile__("hlt");
        }
    } else if (strcmp(command, "games") == 0) {
        show_games();
    } else if (strcmp(command, "dice") == 0) {
        play_dice();
    } else if (strcmp(command, "guess") == 0) {
        play_guess(args);
    } else {
        terminal_write("Unknown command: ");
        terminal_write(command);
        terminal_write("\n");
    }

    cmd_len = 0;
}

void scrollback_show(int lines_back) {
    if (!scrollback_screen_saved) {
        for (int y = 0; y < 25; y++) {
            for (int x = 0; x < 80; x++) {
                scrollback_saved_screen[y][x] = terminal_buffer[y * 80 + x];
            }
        }
        scrollback_saved_row = terminal_row;
        scrollback_saved_column = terminal_column;
        scrollback_screen_saved = 1;
    }
    
    for (int y = 0; y < 25; y++) {
        for (int x = 0; x < 80; x++) {
            terminal_buffer[y * 80 + x] = vga_entry(' ', VGA_COLOR_LIGHT_GREY);
        }
    }
    
    int start = scrollback_count - lines_back;
    if (start < 0) start = 0;
    
    for (int y = 0; y < 25 && start < scrollback_count; y++, start++) {
        for (int x = 0; x < 80; x++) {
            terminal_buffer[y * 80 + x] = 
                vga_entry(scrollback_buffer[start][x], VGA_COLOR_LIGHT_GREY);
        }
    }
    
    terminal_write("[Scrollback - Esc to return]");
}  

void scrollback_restore(void) {
    if (scrollback_screen_saved) {
        for (int y = 0; y < 25; y++) {
            for (int x = 0; x < 80; x++) {
                terminal_buffer[y * 80 + x] = scrollback_saved_screen[y][x];
            }
        }
        terminal_row = scrollback_saved_row;
        terminal_column = scrollback_saved_column;
        scrollback_screen_saved = 0;
        update_cursor(scrollback_saved_column, scrollback_saved_row);
    }
}

void kernel_main(void) {
    init_random_seed();
    terminal_initialize();
    print_boot_screen();

    acpi_init();

    print_prompt();

    while (1) {
        if (inb(0x64) & 1) {
            unsigned char scancode = inb(0x60);

            if (scancode < 0x80) {
                // Page Up (0x49) - скроллинг назад
                if (scancode == 0x49) {
                    if (scrollback_count > 0) {
                        scrollback_view += 25;
                        if (scrollback_view > scrollback_count) 
                            scrollback_view = scrollback_count;
                        scrollback_show(scrollback_view);
                    }
                }
                // Page Down (0x51) - скроллинг вперёд
                else if (scancode == 0x51) {
                    if (scrollback_view > 0) {
                        scrollback_view -= 25;
                        if (scrollback_view < 0) scrollback_view = 0;
                        if (scrollback_view == 0) {
                            scrollback_restore();
                        } else {
                            scrollback_show(scrollback_view);
                        }
                    }
                }
                // Escape или любая клавиша - выход из скроллинга
                else if (scrollback_view > 0) {
                    scrollback_view = 0;
                    scrollback_restore();
                }
                else {
                    char c = scancode_to_char[scancode];

                    if (c == '\n') {
                        terminal_putchar('\n');
                        execute_command();
                        print_prompt();
                    } else if (c == '\b') {
                        if (cmd_len > 0) {
                            cmd_len--;
                            terminal_putchar('\b');
                        }
                    } else if (c) {
                        if (cmd_len < 255) {
                            cmd_buffer[cmd_len++] = c;
                            terminal_putchar(c);
                        }
                    }
                }
            }  // ← закрываем if (scancode < 0x80)
        }  // ← закрываем if (inb(0x64) & 1)
    }  // ← закрываем while (1)
}  // ← закрываем kernel_main
