/*
 * serve_here_httpd — Serve Here.app 內建的極簡靜態檔案伺服器
 * 用法: serve_here_httpd <port> <目錄>
 * 特性: 零依賴（只用 macOS 系統函式庫）、支援中文檔名、目錄列表、index.html、
 *       防路徑跳脫、Cache-Control: no-cache（開發時不被瀏覽器快取困擾）
 */
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

static char g_root[PATH_MAX]; /* 服務根目錄（realpath 後） */

/* 副檔名 → Content-Type 對照 */
static const char *mime_type(const char *path) {
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    static const struct { const char *ext, *type; } table[] = {
        {".html", "text/html; charset=utf-8"}, {".htm", "text/html; charset=utf-8"},
        {".css", "text/css; charset=utf-8"},   {".js", "text/javascript; charset=utf-8"},
        {".mjs", "text/javascript; charset=utf-8"}, {".json", "application/json; charset=utf-8"},
        {".svg", "image/svg+xml"}, {".png", "image/png"}, {".jpg", "image/jpeg"},
        {".jpeg", "image/jpeg"}, {".gif", "image/gif"}, {".webp", "image/webp"},
        {".ico", "image/x-icon"}, {".mp3", "audio/mpeg"}, {".wav", "audio/wav"},
        {".ogg", "audio/ogg"}, {".m4a", "audio/mp4"}, {".mp4", "video/mp4"},
        {".webm", "video/webm"}, {".mov", "video/quicktime"}, {".woff", "font/woff"},
        {".woff2", "font/woff2"}, {".ttf", "font/ttf"}, {".otf", "font/otf"},
        {".wasm", "application/wasm"}, {".pdf", "application/pdf"},
        {".txt", "text/plain; charset=utf-8"}, {".xml", "text/xml; charset=utf-8"},
        {".zip", "application/zip"},
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++)
        if (strcasecmp(dot, table[i].ext) == 0) return table[i].type;
    return "application/octet-stream";
}

/* URL 百分比解碼（%E4%B8%AD → 中） */
static void url_decode(const char *src, char *dst, size_t dstsize) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < dstsize; i++) {
        if (src[i] == '%' && src[i + 1] && src[i + 2]) {
            char hex[3] = {src[i + 1], src[i + 2], 0};
            dst[j++] = (char)strtol(hex, NULL, 16);
            i += 2;
        } else {
            dst[j++] = src[i];
        }
    }
    dst[j] = 0;
}

/* 檔名 percent-encode 給 href 用 */
static void url_encode(const char *src, char *dst, size_t dstsize) {
    static const char *keep = "-._~/";
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 4 < dstsize; i++) {
        unsigned char c = (unsigned char)src[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || strchr(keep, c))
            dst[j++] = c;
        else
            j += snprintf(dst + j, dstsize - j, "%%%02X", c);
    }
    dst[j] = 0;
}

/* HTML escape 給列表顯示用 */
static void html_escape(const char *src, char *dst, size_t dstsize) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 7 < dstsize; i++) {
        switch (src[i]) {
        case '<': j += snprintf(dst + j, dstsize - j, "&lt;"); break;
        case '>': j += snprintf(dst + j, dstsize - j, "&gt;"); break;
        case '&': j += snprintf(dst + j, dstsize - j, "&amp;"); break;
        case '"': j += snprintf(dst + j, dstsize - j, "&quot;"); break;
        default: dst[j++] = src[i];
        }
    }
    dst[j] = 0;
}

static void send_all(int fd, const char *buf, size_t len) {
    while (len > 0) {
        ssize_t n = send(fd, buf, len, 0);
        if (n <= 0) return;
        buf += n;
        len -= (size_t)n;
    }
}

static void send_status(int fd, int code, const char *msg) {
    char buf[512], body[256];
    snprintf(body, sizeof(body), "<h1>%d %s</h1>", code, msg);
    snprintf(buf, sizeof(buf),
             "HTTP/1.1 %d %s\r\nContent-Type: text/html; charset=utf-8\r\n"
             "Content-Length: %zu\r\nConnection: close\r\n\r\n%s",
             code, msg, strlen(body), body);
    send_all(fd, buf, strlen(buf));
}

/* 比較函式：目錄列表按名稱排序 */
static int cmp_names(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/* 送出目錄列表 HTML；rawpath 是未解碼的請求路徑（結尾必為 /） */
static void send_dir_listing(int fd, const char *fspath, const char *rawpath, int head_only) {
    DIR *dp = opendir(fspath);
    if (!dp) { send_status(fd, 403, "Forbidden"); return; }

    char *names[4096];
    int count = 0;
    struct dirent *de;
    while ((de = readdir(dp)) && count < 4096) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        names[count++] = strdup(de->d_name);
    }
    closedir(dp);
    qsort(names, (size_t)count, sizeof(char *), cmp_names);

    size_t cap = 65536, len = 0;
    char *body = malloc(cap);
    len += (size_t)snprintf(body + len, cap - len,
        "<!doctype html><meta charset=\"utf-8\">"
        "<title>Serve Here</title>"
        "<style>body{font-family:-apple-system,sans-serif;margin:2em auto;max-width:720px}"
        "a{text-decoration:none;display:block;padding:.35em .6em;border-radius:6px;color:#0866cc}"
        "a:hover{background:#eef4fb}h1{font-size:1.1em;color:#555}</style>"
        "<h1>📂 %s</h1><hr>", rawpath);
    if (strcmp(rawpath, "/") != 0)
        len += (size_t)snprintf(body + len, cap - len, "<a href=\"..\">⬆️ ../</a>");

    for (int i = 0; i < count; i++) {
        char full[PATH_MAX], enc[1024], esc[1024];
        snprintf(full, sizeof(full), "%s/%s", fspath, names[i]);
        struct stat st;
        int isdir = (stat(full, &st) == 0 && S_ISDIR(st.st_mode));
        url_encode(names[i], enc, sizeof(enc));
        html_escape(names[i], esc, sizeof(esc));
        if (len + 3072 > cap) { cap *= 2; body = realloc(body, cap); }
        len += (size_t)snprintf(body + len, cap - len,
                                "<a href=\"%s%s\">%s %s%s</a>",
                                enc, isdir ? "/" : "", isdir ? "📁" : "📄", esc,
                                isdir ? "/" : "");
        free(names[i]);
    }

    char hdr[512];
    snprintf(hdr, sizeof(hdr),
             "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
             "Content-Length: %zu\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n",
             len);
    send_all(fd, hdr, strlen(hdr));
    if (!head_only) send_all(fd, body, len);
    free(body);
}

static void send_file(int fd, const char *fspath, int head_only) {
    int f = open(fspath, O_RDONLY);
    if (f < 0) { send_status(fd, 404, "Not Found"); return; }
    struct stat st;
    fstat(f, &st);
    char hdr[512];
    snprintf(hdr, sizeof(hdr),
             "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lld\r\n"
             "Cache-Control: no-cache\r\nConnection: close\r\n\r\n",
             mime_type(fspath), (long long)st.st_size);
    send_all(fd, hdr, strlen(hdr));
    if (!head_only) {
        char buf[65536];
        ssize_t n;
        while ((n = read(f, buf, sizeof(buf))) > 0) send_all(fd, buf, (size_t)n);
    }
    close(f);
}

static void *handle_client(void *arg) {
    int fd = (int)(intptr_t)arg;
    struct timeval tv = {5, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    struct timeval tv2 = {30, 0};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv2, sizeof(tv2));

    /* 讀 request 直到標頭結束 */
    char req[8192];
    size_t got = 0;
    while (got < sizeof(req) - 1) {
        ssize_t n = recv(fd, req + got, sizeof(req) - 1 - got, 0);
        if (n <= 0) break;
        got += (size_t)n;
        req[got] = 0;
        if (strstr(req, "\r\n\r\n")) break;
    }
    if (got == 0) { close(fd); return NULL; }

    /* 解析 "GET /path HTTP/1.1" */
    char method[8] = "", rawpath[4096] = "";
    if (sscanf(req, "%7s %4095s", method, rawpath) != 2) {
        send_status(fd, 400, "Bad Request"); close(fd); return NULL;
    }
    int head_only = (strcmp(method, "HEAD") == 0);
    if (strcmp(method, "GET") != 0 && !head_only) {
        send_status(fd, 405, "Method Not Allowed"); close(fd); return NULL;
    }
    char *q = strchr(rawpath, '?');
    if (q) *q = 0; /* 去掉 query string */

    char decoded[4096];
    url_decode(rawpath, decoded, sizeof(decoded));
    printf("%s %s\n", method, decoded);
    fflush(stdout);

    /* 組出實體路徑並用 realpath 驗證沒有跳脫根目錄 */
    char joined[PATH_MAX], fspath[PATH_MAX];
    if ((size_t)snprintf(joined, sizeof(joined), "%s%s", g_root, decoded) >= sizeof(joined) ||
        !realpath(joined, fspath)) {
        send_status(fd, 404, "Not Found"); close(fd); return NULL;
    }
    size_t rootlen = strlen(g_root);
    if (strncmp(fspath, g_root, rootlen) != 0 ||
        (fspath[rootlen] != '/' && fspath[rootlen] != 0)) {
        send_status(fd, 403, "Forbidden"); close(fd); return NULL;
    }

    struct stat st;
    if (stat(fspath, &st) != 0) {
        send_status(fd, 404, "Not Found");
    } else if (S_ISDIR(st.st_mode)) {
        size_t rl = strlen(rawpath);
        if (rl == 0 || rawpath[rl - 1] != '/') {
            /* 目錄網址補斜線轉址，讓頁面內相對路徑正確 */
            char hdr[4608];
            snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 301 Moved Permanently\r\nLocation: %s/\r\n"
                     "Content-Length: 0\r\nConnection: close\r\n\r\n", rawpath);
            send_all(fd, hdr, strlen(hdr));
        } else {
            char indexpath[PATH_MAX];
            snprintf(indexpath, sizeof(indexpath), "%s/index.html", fspath);
            if (access(indexpath, R_OK) == 0)
                send_file(fd, indexpath, head_only);
            else
                send_dir_listing(fd, fspath, rawpath, head_only);
        }
    } else {
        send_file(fd, fspath, head_only);
    }
    close(fd);
    return NULL;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "用法: %s <port> <目錄>\n", argv[0]);
        return 1;
    }
    int port = atoi(argv[1]);
    if (!realpath(argv[2], g_root)) {
        fprintf(stderr, "目錄不存在: %s\n", argv[2]);
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);

    /* IPv6 socket + 關閉 v6only = 同時吃 IPv4/IPv6（localhost 兩種都通） */
    int s = socket(AF_INET6, SOCK_STREAM, 0);
    int yes = 1, no = 0;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, &no, sizeof(no));
    struct sockaddr_in6 addr = {0};
    addr.sin6_family = AF_INET6;
    addr.sin6_addr = in6addr_any;
    addr.sin6_port = htons((uint16_t)port);
    if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        fprintf(stderr, "bind 失敗 port %d: %s\n", port, strerror(errno));
        return 1;
    }
    listen(s, 64);
    printf("Serving %s at http://localhost:%d\n", g_root, port);
    fflush(stdout);

    for (;;) {
        int c = accept(s, NULL, NULL);
        if (c < 0) continue;
        pthread_t t;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        pthread_create(&t, &attr, handle_client, (void *)(intptr_t)c);
        pthread_attr_destroy(&attr);
    }
}
