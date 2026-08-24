#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <signal.h>
#include <directfb/directfb.h>
#include <lgnc.h>

//lg default font path
#define FONT_PATH "/mnt/lg/res/lgfont/lg_display_dvb.ttf"

//setting
#define MAX_APPS 50
#define MAX_LINE_LEN 256
#define MAX_LOG_LINES 30
#define FONT_SIZE 22
#define APP_PATH "/mnt/usb1/Drive1/homebrew"
#define ICON_SIZE 64
#define MEMORY_DUMP_SIZE 256 // 256MB

// Key codes for M1A platform
#define KEY_UP     0x40
#define KEY_DOWN   0x41
#define KEY_LEFT   0x07
#define KEY_RIGHT  0x06
#define KEY_OK     0x44
#define KEY_BACK   0x28
#define KEY_NUM0   0x10 
#define KEY_NUM9   0x19 
#define KEY_VOLUP  0x02
#define KEY_VOLDN  0x03
#define KEY_MUTE   0x09

// WebOS-style colors
#define COLOR_BG 15, 15, 20, 255
#define COLOR_CARD 40, 40, 50, 230
#define COLOR_CARD_HOVER 60, 60, 80, 230
#define COLOR_TEXT 220, 220, 230, 255
#define COLOR_TEXT_DIM 150, 150, 170, 255
#define COLOR_ACCENT 0, 180, 255, 255
#define COLOR_ACCENT_DIM 0, 120, 200, 150
#define COLOR_HEADER 30, 30, 40, 255
#define COLOR_LOG 30, 40, 30, 220
#define COLOR_LOG_TEXT 150, 255, 150, 200

typedef struct {
    char app_id[32];
    char app_ver[16];
    char file_name[128];
    char exec_arg[64];
    char icon[128];
    char alias[128];
    char title[128];
    char description[256];
    char platform[32];
    char is_system_app;
    int demomode;
    char file_path[512];
    IDirectFBSurface *icon_surface;
    int has_icon;
    int icon_width;
    int icon_height;
} AppInfo;

// -- global app state --
static volatile int g_running = 1;
static int g_selectedIndex = 0;
static int g_appCount = 0;
static AppInfo g_apps[MAX_APPS];
static int g_helpToggle = 0;
static pid_t g_app_pid = -1;
static int g_app_running = 0;

// Log system
static char g_logLines[MAX_LOG_LINES][MAX_LINE_LEN];
static int g_logCount = 0;
static pthread_mutex_t g_logLock = PTHREAD_MUTEX_INITIALIZER;

static IDirectFB *g_pDfb = NULL;
static IDirectFBSurface *g_pPrimary = NULL;
static IDirectFBFont *g_pFont = NULL;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

// Function prototypes
static void DrawLauncher(void);
static void AddLog(const char *format, ...);

static long long GetTimeMs(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000LL + tv.tv_usec / 1000;
}

// Log function
static void AddLog(const char *format, ...) {
    pthread_mutex_lock(&g_logLock);
    
    char buffer[MAX_LINE_LEN];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    
    if (g_logCount >= MAX_LOG_LINES) {
        for (int i = 1; i < MAX_LOG_LINES; i++) {
            strncpy(g_logLines[i - 1], g_logLines[i], MAX_LINE_LEN);
        }
        g_logCount = MAX_LOG_LINES - 1;
    }
    
    strncpy(g_logLines[g_logCount], buffer, MAX_LINE_LEN - 1);
    g_logLines[g_logCount][MAX_LINE_LEN - 1] = '\0';
    g_logCount++;
    
    pthread_mutex_unlock(&g_logLock);
    printf("[LOG] %s\n", buffer);
}

// Dump memory to USB (256MB) with detailed logs
static void dump_memory(void) {
    AddLog("========================================");
    AddLog("MEMORY DUMP STARTED");
    AddLog("========================================");
    AddLog("Dumping 256MB of /dev/mem to USB drive");
    AddLog("Source: /dev/mem");
    AddLog("Destination: /mnt/usb1/Drive1/memorydump.bin");
    AddLog("Size: 256MB (bs=1M count=256)");
    AddLog("----------------------------------------");
    
    // Check if USB is mounted
    AddLog("Checking USB drive...");
    if (access("/mnt/usb1/Drive1", F_OK) != 0) {
        AddLog("ERROR: USB drive not found at /mnt/usb1/Drive1");
        AddLog("Please make sure USB is mounted");
        AddLog("========================================");
        return;
    }
    AddLog("USB drive found at /mnt/usb1/Drive1");
    
    // Check available space
    AddLog("Checking available space...");
    char space_cmd[256];
    snprintf(space_cmd, sizeof(space_cmd), "df -h /mnt/usb1/Drive1 | grep -v Filesystem");
    FILE *space_fp = popen(space_cmd, "r");
    if (space_fp) {
        char space_buffer[256];
        while (fgets(space_buffer, sizeof(space_buffer), space_fp) != NULL) {
            size_t len = strlen(space_buffer);
            if (len > 0 && space_buffer[len-1] == '\n') space_buffer[len-1] = '\0';
            AddLog("USB space: %s", space_buffer);
        }
        pclose(space_fp);
    }
    
    AddLog("----------------------------------------");
    AddLog("Starting dd command...");
    AddLog("This will take about 10-15 seconds...");
    
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "dd if=/dev/mem of=/mnt/usb1/Drive1/memorydump.bin bs=1M count=%d 2>&1", MEMORY_DUMP_SIZE);
    
    AddLog("Command: %s", cmd);
    AddLog("----------------------------------------");
    
    FILE *fp = popen(cmd, "r");
    if (!fp) {
        AddLog("ERROR: Failed to run memory dump command");
        AddLog("========================================");
        return;
    }
    
    char buffer[256];
    int line_count = 0;
    while (fgets(buffer, sizeof(buffer), fp) != NULL) {
        size_t len = strlen(buffer);
        if (len > 0 && buffer[len-1] == '\n') buffer[len-1] = '\0';
        
        if (strlen(buffer) > 0) {
            AddLog("%s", buffer);
            line_count++;
        }
    }
    
    int status = pclose(fp);
    
    AddLog("----------------------------------------");
    if (status == 0) {
        AddLog("========================================");
        AddLog("MEMORY DUMP COMPLETED SUCCESSFULLY!");
        AddLog("========================================");
        AddLog("File saved to: /mnt/usb1/Drive1/memorydump.bin");
        AddLog("File size: 256MB");
        
        if (access("/mnt/usb1/Drive1/memorydump.bin", F_OK) == 0) {
            AddLog("File verified on USB drive");
            char size_cmd[256];
            snprintf(size_cmd, sizeof(size_cmd), "ls -lh /mnt/usb1/Drive1/memorydump.bin | awk '{print $5}'");
            FILE *size_fp = popen(size_cmd, "r");
            if (size_fp) {
                char size_buffer[64];
                if (fgets(size_buffer, sizeof(size_buffer), size_fp) != NULL) {
                    size_t len = strlen(size_buffer);
                    if (len > 0 && size_buffer[len-1] == '\n') size_buffer[len-1] = '\0';
                    AddLog("Actual file size: %s", size_buffer);
                }
                pclose(size_fp);
            }
        } else {
            AddLog("WARNING: File not found after dump!");
        }
        AddLog("========================================");
    } else {
        AddLog("========================================");
        AddLog("MEMORY DUMP FAILED!");
        AddLog("Error code: %d", status);
        AddLog("Please check if you have root permissions");
        AddLog("========================================");
    }
}

// Load PNG icon from file
static IDirectFBSurface* load_png_icon(const char *icon_path, int *out_width, int *out_height) {
    IDirectFBImageProvider *provider = NULL;
    IDirectFBSurface *surface = NULL;
    DFBResult ret;
    
    AddLog("Loading icon: %s", icon_path);
    
    if (access(icon_path, F_OK) != 0) {
        AddLog("Icon file not found: %s", icon_path);
        return NULL;
    }
    
    ret = g_pDfb->CreateImageProvider(g_pDfb, icon_path, &provider);
    if (ret != DFB_OK) {
        AddLog("Failed to create image provider: %s", DirectFBErrorString(ret));
        return NULL;
    }
    
    DFBSurfaceDescription sdesc;
    ret = provider->GetSurfaceDescription(provider, &sdesc);
    if (ret != DFB_OK) {
        AddLog("Failed to get surface description: %s", DirectFBErrorString(ret));
        provider->Release(provider);
        return NULL;
    }
    
    int img_width = sdesc.width;
    int img_height = sdesc.height;
    *out_width = img_width;
    *out_height = img_height;
    
    AddLog("Icon dimensions: %dx%d", img_width, img_height);
    
    DFBSurfaceDescription sdesc2;
    memset(&sdesc2, 0, sizeof(sdesc2));
    sdesc2.flags = DSDESC_WIDTH | DSDESC_HEIGHT | DSDESC_CAPS;
    sdesc2.width = ICON_SIZE;
    sdesc2.height = ICON_SIZE;
    sdesc2.caps = DSCAPS_PREMULTIPLIED;
    
    ret = g_pDfb->CreateSurface(g_pDfb, &sdesc2, &surface);
    if (ret != DFB_OK) {
        AddLog("Failed to create icon surface: %s", DirectFBErrorString(ret));
        provider->Release(provider);
        return NULL;
    }
    
    ret = provider->RenderTo(provider, surface, NULL);
    if (ret != DFB_OK) {
        AddLog("Failed to render icon: %s", DirectFBErrorString(ret));
        surface->Release(surface);
        provider->Release(provider);
        return NULL;
    }
    
    provider->Release(provider);
    AddLog("Icon loaded successfully!");
    return surface;
}

// Simple XML parser
static char* extract_xml_value(const char *xml, const char *tag, char *buffer, int bufsize) {
    char search[64];
    snprintf(search, sizeof(search), "<%s>", tag);
    char *start = strstr(xml, search);
    if (!start) return NULL;
    
    start += strlen(search);
    char endtag[64];
    snprintf(endtag, sizeof(endtag), "</%s>", tag);
    char *end = strstr(start, endtag);
    if (!end) return NULL;
    
    int len = end - start;
    if (len >= bufsize) len = bufsize - 1;
    strncpy(buffer, start, len);
    buffer[len] = '\0';
    return buffer;
}

// Parse app manifest.xml
static int parse_app_manifest(const char *xml_path, AppInfo *app) {
    FILE *fp = fopen(xml_path, "r");
    if (!fp) {
        AddLog("Failed to open manifest: %s", xml_path);
        return 0;
    }
    
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    char *xml = malloc(size + 1);
    if (!xml) {
        fclose(fp);
        return 0;
    }
    
    fread(xml, 1, size, fp);
    xml[size] = '\0';
    fclose(fp);
    
    char temp[256];
    
    if (extract_xml_value(xml, "app_id", temp, sizeof(temp)))
        strncpy(app->app_id, temp, sizeof(app->app_id) - 1);
    
    if (extract_xml_value(xml, "app_ver", temp, sizeof(temp)))
        strncpy(app->app_ver, temp, sizeof(app->app_ver) - 1);
    
    if (extract_xml_value(xml, "file_name", temp, sizeof(temp))) {
        strncpy(app->file_name, temp, sizeof(app->file_name) - 1);
        AddLog("Found file_name: %s", app->file_name);
    }
    
    if (extract_xml_value(xml, "exec_arg", temp, sizeof(temp)))
        strncpy(app->exec_arg, temp, sizeof(app->exec_arg) - 1);
    
    if (extract_xml_value(xml, "icon", temp, sizeof(temp))) {
        strncpy(app->icon, temp, sizeof(app->icon) - 1);
        AddLog("Found icon: %s", app->icon);
    }
    
    if (extract_xml_value(xml, "alias", temp, sizeof(temp)))
        strncpy(app->alias, temp, sizeof(app->alias) - 1);
    
    if (extract_xml_value(xml, "title", temp, sizeof(temp)))
        strncpy(app->title, temp, sizeof(app->title) - 1);
    
    if (extract_xml_value(xml, "description", temp, sizeof(temp)))
        strncpy(app->description, temp, sizeof(app->description) - 1);
    
    if (extract_xml_value(xml, "platform", temp, sizeof(temp)))
        strncpy(app->platform, temp, sizeof(app->platform) - 1);
    
    if (extract_xml_value(xml, "is_system_app", temp, sizeof(temp)))
        app->is_system_app = (temp[0] == 'Y' || temp[0] == 'y');
    
    if (extract_xml_value(xml, "demomode", temp, sizeof(temp)))
        app->demomode = (temp[0] == 'Y' || temp[0] == 'y');
    
    free(xml);
    
    if (strlen(app->title) == 0) {
        if (strlen(app->alias) > 0)
            strncpy(app->title, app->alias, sizeof(app->title) - 1);
        else if (strlen(app->file_name) > 0)
            strncpy(app->title, app->file_name, sizeof(app->file_name) - 1);
        else
            strncpy(app->title, "Unknown App", sizeof(app->title) - 1);
    }
    
    app->has_icon = 0;
    app->icon_surface = NULL;
    
    AddLog("Loaded app: %s (v%s)", app->title, app->app_ver);
    return 1;
}

// Scan homebrew directory
static void scan_apps(const char *path) {
    DIR *dir;
    struct dirent *entry;
    struct stat st;
    
    g_appCount = 0;
    memset(g_apps, 0, sizeof(g_apps));
    
    AddLog("Scanning directory: %s", path);
    
    dir = opendir(path);
    if (!dir) {
        AddLog("ERROR - Failed to open directory: %s", path);
        dir = opendir("/mnt/usb1/Drive1/homebrew");
        if (!dir) {
            AddLog("ERROR - Cannot find homebrew directory!");
            return;
        }
    }
    
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.') continue;
        
        char fullpath[512];
        snprintf(fullpath, sizeof(fullpath), "%s/%s", path, entry->d_name);
        
        if (stat(fullpath, &st) == 0 && S_ISDIR(st.st_mode)) {
            char manifestpath[512];
            snprintf(manifestpath, sizeof(manifestpath), "%s/manifest.xml", fullpath);
            
            if (access(manifestpath, F_OK) == 0) {
                if (g_appCount < MAX_APPS) {
                    AppInfo *app = &g_apps[g_appCount];
                    memset(app, 0, sizeof(AppInfo));
                    strncpy(app->file_path, fullpath, sizeof(app->file_path) - 1);
                    
                    if (parse_app_manifest(manifestpath, app)) {
                        if (strlen(app->icon) > 0) {
                            char icon_path[512];
                            snprintf(icon_path, sizeof(icon_path), "%s/%s", fullpath, app->icon);
                            int w, h;
                            app->icon_surface = load_png_icon(icon_path, &w, &h);
                            if (app->icon_surface) {
                                app->has_icon = 1;
                                app->icon_width = w;
                                app->icon_height = h;
                                AddLog("Icon loaded for %s", app->title);
                            }
                        }
                        
                        char exec_path[512];
                        snprintf(exec_path, sizeof(exec_path), "%s/%s", fullpath, app->file_name);
                        
                        if (access(exec_path, F_OK) == 0) {
                            AddLog("Executable found: %s", exec_path);
                            g_appCount++;
                        } else {
                            AddLog("WARNING - Executable not found: %s", exec_path);
                            g_appCount++;
                        }
                    }
                }
            }
        }
    }
    
    closedir(dir);
    
    if (g_appCount == 0) {
        AddLog("No apps found! Please check: %s", path);
        AppInfo *app = &g_apps[0];
        memset(app, 0, sizeof(AppInfo));
        strncpy(app->title, "No Apps Found", sizeof(app->title) - 1);
        strncpy(app->app_ver, "0.0", sizeof(app->app_ver) - 1);
        strncpy(app->description, "Check /mnt/usb1/Drive1/homebrew", sizeof(app->description) - 1);
        strncpy(app->file_path, "/mnt/usb1/Drive1/homebrew", sizeof(app->file_path) - 1);
        strncpy(app->file_name, "dummy", sizeof(app->file_name) - 1);
        app->has_icon = 0;
        app->icon_surface = NULL;
        g_appCount = 1;
    }
    
    AddLog("Scan complete. Found %d apps", g_appCount);
}

// Launch selected app
static void launch_app(int index) {
    if (index < 0 || index >= g_appCount) return;
    
    AppInfo *app = &g_apps[index];
    
    if (strcmp(app->title, "No Apps Found") == 0) {
        AddLog("No app to launch!");
        return;
    }
    
    AddLog("========================================");
    AddLog("Launching app: %s", app->title);
    AddLog("App ID: %s", app->app_id);
    AddLog("Version: %s", app->app_ver);
    AddLog("Path: %s", app->file_path);
    AddLog("Executable: %s", app->file_name);
    AddLog("Arguments: %s", app->exec_arg);
    
    char exec_path[512];
    snprintf(exec_path, sizeof(exec_path), "%s/%s", app->file_path, app->file_name);
    
    if (access(exec_path, F_OK) != 0) {
        AddLog("ERROR - Executable not found: %s", exec_path);
        return;
    }
    
    AddLog("Setting executable permissions: chmod +x %s", exec_path);
    if (chmod(exec_path, 0755) != 0) {
        AddLog("WARNING: chmod failed: %s", strerror(errno));
    }
    
    pid_t pid = fork();
    
    if (pid < 0) {
        AddLog("Fork failed: %s", strerror(errno));
        return;
    }
    
    if (pid == 0) {
        AddLog("Child process starting...");
        
        if (chdir(app->file_path) != 0) {
            AddLog("chdir failed: %s", strerror(errno));
            exit(1);
        }
        
        char *args[10];
        int arg_count = 0;
        args[arg_count++] = app->file_name;
        
        if (strlen(app->exec_arg) > 0) {
            char arg_copy[128];
            strncpy(arg_copy, app->exec_arg, sizeof(arg_copy) - 1);
            char *token = strtok(arg_copy, " ");
            while (token != NULL && arg_count < 9) {
                args[arg_count++] = token;
                token = strtok(NULL, " ");
            }
        }
        args[arg_count] = NULL;
        
        AddLog("Executing: %s with %d args", app->file_name, arg_count);
        execv(exec_path, args);
        
        AddLog("execv failed: %s", strerror(errno));
        exit(1);
    } else {
        g_app_pid = pid;
        g_app_running = 1;
        AddLog("App launched with PID: %d", pid);
        AddLog("========================================");
        AddLog("App is running - you can now use the app!");
        AddLog("Press BACK to return to launcher");
        AddLog("========================================");
    }
}

// Check if app is still running
static void check_app_status(void) {
    if (g_app_running && g_app_pid > 0) {
        int status;
        pid_t result = waitpid(g_app_pid, &status, WNOHANG);
        if (result == g_app_pid) {
            AddLog("App has exited (PID: %d)", g_app_pid);
            g_app_running = 0;
            g_app_pid = -1;
            DrawLauncher();
        }
    }
}

// Draw app card with icon
static void draw_app_card(int x, int y, int width, int height, int isSelected, AppInfo *app) {
    if (isSelected) {
        g_pPrimary->SetColor(g_pPrimary, COLOR_CARD_HOVER);
    } else {
        g_pPrimary->SetColor(g_pPrimary, COLOR_CARD);
    }
    g_pPrimary->FillRectangle(g_pPrimary, x, y, width, height);
    
    if (isSelected) {
        g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT);
        g_pPrimary->DrawRectangle(g_pPrimary, x, y, width, height);
        g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT_DIM);
        g_pPrimary->DrawRectangle(g_pPrimary, x+2, y+2, width-4, height-4);
    } else {
        g_pPrimary->SetColor(g_pPrimary, 60, 60, 70, 100);
        g_pPrimary->DrawRectangle(g_pPrimary, x, y, width, height);
    }
    
    int icon_x = x + 8;
    int icon_y = y + 3;
    int icon_size = 58;
    
    if (app->has_icon && app->icon_surface) {
        DFBRectangle src_rect;
        src_rect.x = 0;
        src_rect.y = 0;
        src_rect.w = ICON_SIZE;
        src_rect.h = ICON_SIZE;
        
        g_pPrimary->Blit(g_pPrimary, app->icon_surface, &src_rect, icon_x, icon_y);
        
        if (isSelected) {
            g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT);
        } else {
            g_pPrimary->SetColor(g_pPrimary, 100, 100, 120, 150);
        }
        g_pPrimary->DrawRectangle(g_pPrimary, icon_x, icon_y, icon_size, icon_size);
    } else {
        int color = (isSelected ? 0 : (rand() % 200));
        g_pPrimary->SetColor(g_pPrimary, color, 100 + (rand() % 100), 200 - color/2, 200);
        g_pPrimary->FillRectangle(g_pPrimary, icon_x, icon_y, icon_size, icon_size);
        
        if (isSelected) {
            g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT);
        } else {
            g_pPrimary->SetColor(g_pPrimary, 100, 100, 120, 150);
        }
        g_pPrimary->DrawRectangle(g_pPrimary, icon_x, icon_y, icon_size, icon_size);
        
        char first_letter[2] = {app->title[0], '\0'};
        if (isSelected) {
            g_pPrimary->SetColor(g_pPrimary, 255, 255, 255, 255);
        } else {
            g_pPrimary->SetColor(g_pPrimary, 200, 200, 200, 200);
        }
        g_pPrimary->DrawString(g_pPrimary, first_letter, -1, icon_x + 20, icon_y + 15, DSTF_LEFT);
    }
    
    if (isSelected) {
        g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT);
    } else {
        g_pPrimary->SetColor(g_pPrimary, COLOR_TEXT);
    }
    g_pPrimary->DrawString(g_pPrimary, app->title, -1, x + 75, y + 15, DSTF_LEFT);
    
    g_pPrimary->SetColor(g_pPrimary, COLOR_TEXT_DIM);
    char ver_text[32];
    snprintf(ver_text, sizeof(ver_text), "v%s", app->app_ver);
    g_pPrimary->DrawString(g_pPrimary, ver_text, -1, x + 75, y + 35, DSTF_LEFT);
    
    if (isSelected && strlen(app->description) > 0) {
        g_pPrimary->SetColor(g_pPrimary, COLOR_TEXT_DIM);
        char desc_display[128];
        strncpy(desc_display, app->description, sizeof(desc_display) - 1);
        desc_display[sizeof(desc_display) - 1] = '\0';
        if (strlen(desc_display) > 35) {
            desc_display[32] = '.';
            desc_display[33] = '.';
            desc_display[34] = '.';
            desc_display[35] = '\0';
        }
        g_pPrimary->DrawString(g_pPrimary, desc_display, -1, x + 320, y + 25, DSTF_LEFT);
    }
}

// Draw the launcher
static void DrawLauncher(void) {
    if (!g_pPrimary) return;
    
    pthread_mutex_lock(&g_lock);
    
    g_pPrimary->SetColor(g_pPrimary, COLOR_BG);
    g_pPrimary->FillRectangle(g_pPrimary, 0, 0, 1280, 720);
    
    if (g_pFont) {
        g_pPrimary->SetFont(g_pPrimary, g_pFont);
        
        // Header
        g_pPrimary->SetColor(g_pPrimary, COLOR_HEADER);
        g_pPrimary->FillRectangle(g_pPrimary, 0, 0, 1280, 70);
        g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT);
        g_pPrimary->FillRectangle(g_pPrimary, 0, 68, 1280, 2);
        
        g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT);
        g_pPrimary->DrawString(g_pPrimary, "SLOPBREW", -1, 30, 25, DSTF_LEFT);
        
        g_pPrimary->SetColor(g_pPrimary, COLOR_TEXT_DIM);
        g_pPrimary->DrawString(g_pPrimary, "Homebrew Launcher", -1, 160, 28, DSTF_LEFT);
        
        if (g_app_running) {
            g_pPrimary->SetColor(g_pPrimary, 0, 255, 100, 255);
            g_pPrimary->DrawString(g_pPrimary, "[APP RUNNING]", -1, 1000, 28, DSTF_LEFT);
        }
        
        char count_text[64];
        snprintf(count_text, sizeof(count_text), "%d apps", g_appCount);
        g_pPrimary->SetColor(g_pPrimary, COLOR_TEXT_DIM);
        g_pPrimary->DrawString(g_pPrimary, count_text, -1, 1180, 28, DSTF_LEFT);
        
        // LOG AREA
        int log_x = 30;
        int log_y = 90;
        int log_width = 380;
        int log_height = 580;
        
        g_pPrimary->SetColor(g_pPrimary, COLOR_LOG);
        g_pPrimary->FillRectangle(g_pPrimary, log_x, log_y, log_width, log_height);
        g_pPrimary->SetColor(g_pPrimary, 50, 60, 50, 150);
        g_pPrimary->DrawRectangle(g_pPrimary, log_x, log_y, log_width, log_height);
        
        g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT_DIM);
        g_pPrimary->DrawString(g_pPrimary, "=== LAUNCH LOG ===", -1, log_x + 10, log_y + 10, DSTF_LEFT);
        
        pthread_mutex_lock(&g_logLock);
        int log_y_offset = log_y + 40;
        int start_line = g_logCount > 22 ? g_logCount - 22 : 0;
        
        for (int i = start_line; i < g_logCount; i++) {
            if (strstr(g_logLines[i], "ERROR")) {
                g_pPrimary->SetColor(g_pPrimary, 255, 100, 100, 200);
            } else if (strstr(g_logLines[i], "Launching") || strstr(g_logLines[i], "Executing")) {
                g_pPrimary->SetColor(g_pPrimary, 0, 255, 200, 200);
            } else if (strstr(g_logLines[i], "WARNING")) {
                g_pPrimary->SetColor(g_pPrimary, 255, 200, 50, 200);
            } else if (strstr(g_logLines[i], "MEMORY DUMP")) {
                g_pPrimary->SetColor(g_pPrimary, 255, 150, 0, 255);
            } else if (strstr(g_logLines[i], "COMPLETED SUCCESSFULLY")) {
                g_pPrimary->SetColor(g_pPrimary, 0, 255, 100, 255);
            } else if (strstr(g_logLines[i], "FAILED")) {
                g_pPrimary->SetColor(g_pPrimary, 255, 0, 0, 255);
            } else if (strstr(g_logLines[i], "USB drive")) {
                g_pPrimary->SetColor(g_pPrimary, 100, 200, 255, 200);
            } else if (strstr(g_logLines[i], "File saved")) {
                g_pPrimary->SetColor(g_pPrimary, 0, 255, 200, 200);
            } else {
                g_pPrimary->SetColor(g_pPrimary, COLOR_LOG_TEXT);
            }
            
            char log_display[MAX_LINE_LEN];
            strncpy(log_display, g_logLines[i], MAX_LINE_LEN - 1);
            log_display[MAX_LINE_LEN - 1] = '\0';
            if (strlen(log_display) > 35) {
                log_display[32] = '.';
                log_display[33] = '.';
                log_display[34] = '.';
                log_display[35] = '\0';
            }
            g_pPrimary->DrawString(g_pPrimary, log_display, -1, log_x + 10, log_y_offset, DSTF_LEFT);
            log_y_offset += 26;
        }
        pthread_mutex_unlock(&g_logLock);
        
        // App cards
        int card_x = 430;
        int card_width = 410;
        int card_height = 70;
        int spacing = 8;
        int start_x = card_x;
        int start_y = 90;
        int cards_per_row = 2;
        
        int displayed = 0;
        int card_index = 0;
        
        for (int i = 0; i < g_appCount && displayed < 20; i++) {
            AppInfo *app = &g_apps[i];
            
            int row = card_index / cards_per_row;
            int col = card_index % cards_per_row;
            
            int x = start_x + (col * (card_width + spacing));
            int y = start_y + (row * (card_height + spacing));
            
            int isSelected = (i == g_selectedIndex);
            draw_app_card(x, y, card_width, card_height, isSelected, app);
            
            card_index++;
            displayed++;
        }
        
        // Bottom bar
        g_pPrimary->SetColor(g_pPrimary, COLOR_HEADER);
        g_pPrimary->FillRectangle(g_pPrimary, 0, 690, 1280, 30);
        g_pPrimary->SetColor(g_pPrimary, 50, 50, 60, 150);
        g_pPrimary->DrawLine(g_pPrimary, 0, 690, 1280, 690);
        
        g_pPrimary->SetColor(g_pPrimary, COLOR_TEXT_DIM);
        
        if (g_app_running) {
            g_pPrimary->DrawString(g_pPrimary, "[APP RUNNING] Press BACK to return to launcher", -1, 30, 697, DSTF_LEFT);
        } else {
            g_pPrimary->DrawString(g_pPrimary, "[UP/DOWN] Navigate", -1, 30, 697, DSTF_LEFT);
            g_pPrimary->DrawString(g_pPrimary, "[OK] Launch", -1, 280, 697, DSTF_LEFT);
            g_pPrimary->DrawString(g_pPrimary, "[LEFT] Dump 256MB RAM to USB", -1, 480, 697, DSTF_LEFT);
            g_pPrimary->DrawString(g_pPrimary, "[BACK] Exit", -1, 780, 697, DSTF_LEFT);
            g_pPrimary->DrawString(g_pPrimary, "[MUTE] Help", -1, 950, 697, DSTF_LEFT);
        }
        
        // Help overlay
        if (g_helpToggle) {
            g_pPrimary->SetColor(g_pPrimary, 0, 0, 0, 200);
            g_pPrimary->FillRectangle(g_pPrimary, 0, 0, 1280, 720);
            
            g_pPrimary->SetColor(g_pPrimary, 40, 40, 50, 240);
            g_pPrimary->FillRectangle(g_pPrimary, 200, 120, 880, 480);
            g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT);
            g_pPrimary->DrawRectangle(g_pPrimary, 200, 120, 880, 480);
            
            g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT);
            g_pPrimary->DrawString(g_pPrimary, "SLOPBREW LAUNCHER HELP", -1, 430, 150, DSTF_LEFT);
            
            g_pPrimary->SetColor(g_pPrimary, COLOR_TEXT);
            const char *help_lines[] = {
                "CONTROLS:",
                "  UP / DOWN    - Navigate through apps",
                "  OK           - Launch selected app",
                "  LEFT         - Dump 256MB RAM to USB",
                "  BACK         - Exit launcher / Return from app",
                "  MUTE         - Toggle this help",
                "",
                "MEMORY DUMP:",
                "  Dumps 256MB of /dev/mem",
                "  Location: /mnt/usb1/Drive1/memorydump.bin",
                "  Uses dd with bs=1M count=256",
                "  Shows detailed progress in log",
                "",
                "APPS: /mnt/usb1/Drive1/homebrew/",
                "MANIFEST: manifest.xml",
                "ICON: 64x64 PNG",
                "",
                "SLOPBREW v2.0"
            };
            
            int help_y = 200;
            for (int i = 0; i < 16; i++) {
                if (i == 0 || i == 7 || i == 14) {
                    g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT);
                } else {
                    g_pPrimary->SetColor(g_pPrimary, COLOR_TEXT);
                }
                g_pPrimary->DrawString(g_pPrimary, help_lines[i], -1, 250, help_y, DSTF_LEFT);
                help_y += 32;
            }
            
            g_pPrimary->SetColor(g_pPrimary, COLOR_ACCENT_DIM);
            g_pPrimary->DrawString(g_pPrimary, "[Press MUTE or BACK to close]", -1, 450, 540, DSTF_LEFT);
        }
    }
    
    pthread_mutex_unlock(&g_lock);
    g_pPrimary->Flip(g_pPrimary, NULL, DSFLIP_NONE);
}

// LGNC key event handler
static BOOLEAN MyKeyHandler(UINT32 keyCode, LGNC_KEY_COND_T cond, LGNC_ADDITIONAL_INPUT_INFO_T *extra) {
    if (cond != 0) {
        return 1;
    }
    
    // If app is running, ONLY intercept BACK key
    if (g_app_running) {
        if (keyCode == KEY_BACK) {
            AddLog("Returning to launcher from app (BACK pressed)");
            g_app_running = 0;
            DrawLauncher();
            return 1;
        }
        // Pass all other keys to the app
        return 0;
    }
    
    // Normal launcher mode - process keys
    AddLog("Key pressed: 0x%x", keyCode);
    
    // LEFT key - Dump 256MB RAM to USB
    if (keyCode == KEY_LEFT) {
        AddLog("========================================");
        AddLog("MEMORY DUMP TRIGGERED (LEFT key pressed)");
        AddLog("========================================");
        dump_memory();
        DrawLauncher();
        return 1;
    }
    
    // Navigation - UP/DOWN
    if (keyCode == KEY_DOWN) {
        pthread_mutex_lock(&g_lock);
        if (g_appCount > 0) {
            g_selectedIndex = (g_selectedIndex + 1) % g_appCount;
        }
        pthread_mutex_unlock(&g_lock);
        DrawLauncher();
        return 1;
    }
    
    if (keyCode == KEY_UP) {
        pthread_mutex_lock(&g_lock);
        if (g_appCount > 0) {
            g_selectedIndex = (g_selectedIndex - 1 + g_appCount) % g_appCount;
        }
        pthread_mutex_unlock(&g_lock);
        DrawLauncher();
        return 1;
    }
    
    // OK - Launch app
    if (keyCode == KEY_OK) {
        AddLog("Launch triggered! (Key: OK)");
        
        if (g_appCount > 0 && g_selectedIndex < g_appCount) {
            launch_app(g_selectedIndex);
            DrawLauncher();
        }
        return 1;
    }
    
    if (keyCode == KEY_BACK) {
        if (g_helpToggle) {
            g_helpToggle = 0;
            DrawLauncher();
            return 1;
        }
        g_running = 0;
        return 1;
    }
    
    if (keyCode == KEY_MUTE) {
        g_helpToggle = !g_helpToggle;
        DrawLauncher();
        return 1;
    }
    
    return 1;
}

static LGNC_STATUS_T MyMsgHandler(int msgType, UINT32 a, UINT8 *b, UINT16 c) {
    if (msgType == LGNC_MSG_TERMINATE) {
        g_running = 0;
    }
    return LGNC_HANDLED;
}

int main(int argc, char **argv) {
    printf("\n");
    printf("========================================\n");
    printf("  SLOPBREW LAUNCHER v2.0\n");
    printf("  WebOS Style Homebrew Launcher\n");
    printf("  With Memory Dump Feature\n");
    printf("========================================\n");
    printf("\n");
    
    memset(g_apps, 0, sizeof(g_apps));
    memset(g_logLines, 0, sizeof(g_logLines));
    
    AddLog("SLOPBREW Launcher v2.0 starting...");
    AddLog("Scanning for apps in: %s", APP_PATH);
    
    // Initialize DirectFB first
    int dfargc = 2;
    char *dfargv[] = { (char*)"slopbrew", (char*)"--dfb:no-sighandler", NULL };
    char **pDfArgv = dfargv;
    DirectFBInit(&dfargc, &pDfArgv);
    DirectFBCreate(&g_pDfb);
    g_pDfb->SetCooperativeLevel(g_pDfb, DFSCL_FULLSCREEN);
    
    DFBSurfaceDescription desc;
    memset(&desc, 0, sizeof(desc));
    desc.flags = DSDESC_CAPS;
    desc.caps = DSCAPS_PRIMARY | DSCAPS_FLIPPING;
    g_pDfb->CreateSurface(g_pDfb, &desc, &g_pPrimary);
    
    DFBFontDescription fdesc;
    memset(&fdesc, 0, sizeof(fdesc));
    fdesc.flags = DFDESC_HEIGHT;
    fdesc.height = FONT_SIZE;
    g_pDfb->CreateFont(g_pDfb, FONT_PATH, &fdesc, &g_pFont);
    
    scan_apps(APP_PATH);
    
    // Sort apps
    for (int i = 0; i < g_appCount - 1; i++) {
        for (int j = i + 1; j < g_appCount; j++) {
            if (strcasecmp(g_apps[i].title, g_apps[j].title) > 0) {
                AppInfo temp = g_apps[i];
                g_apps[i] = g_apps[j];
                g_apps[j] = temp;
            }
        }
    }
    
    if (g_appCount > 0) {
        AddLog("Apps loaded:");
        for (int i = 0; i < g_appCount; i++) {
            AddLog("  %d. %s (v%s)", i+1, g_apps[i].title, g_apps[i].app_ver);
            if (g_apps[i].has_icon) {
                AddLog("     Icon: %s (loaded)", g_apps[i].icon);
            }
        }
    }
    
    LGNC_SYSTEM_CALLBACKS_T cb;
    memset(&cb, 0, sizeof(cb));
    cb.pfnMsgHandler = MyMsgHandler;
    cb.pfnKeyEventCallback = MyKeyHandler;
    LGNC_STATUS_T lstat = LGNC_SYSTEM_Initialize(argc, argv, &cb);
    AddLog("LGNC_SYSTEM_Initialize returned %d", lstat);
    
    DrawLauncher();
    
    AddLog("Launcher running... Press BACK to exit");
    AddLog("Controls: UP/DOWN Navigate, OK Launch, LEFT Dump RAM, MUTE Help");
    AddLog("Memory dump will save to: /mnt/usb1/Drive1/memorydump.bin");
    
    while (g_running) {
        sleep(1);
        check_app_status();
    }
    
    AddLog("Exiting...");
    
    // Cleanup
    for (int i = 0; i < g_appCount; i++) {
        if (g_apps[i].icon_surface) {
            g_apps[i].icon_surface->Release(g_apps[i].icon_surface);
        }
    }
    
    if (g_pFont) g_pFont->Release(g_pFont);
    if (g_pPrimary) g_pPrimary->Release(g_pPrimary);
    if (g_pDfb) g_pDfb->Release(g_pDfb);
    LGNC_SYSTEM_Finalize();
    
    printf("\n");
    printf("========================================\n");
    printf("  Thank you for using SLOPBREW!\n");
    printf("========================================\n");
    
    return 0;
}
