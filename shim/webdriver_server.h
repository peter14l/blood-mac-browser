#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#ifdef _WIN32
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET wd_sock_t;
  #define WD_INVALID_SOCK INVALID_SOCKET
  #define wd_close closesocket
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  #include <fcntl.h>
  typedef int wd_sock_t;
  #define WD_INVALID_SOCK (-1)
  #define wd_close close
#endif

static wd_sock_t g_wd_listen = WD_INVALID_SOCK;
static wd_sock_t g_wd_client = WD_INVALID_SOCK;

static void wd_set_nonblock(wd_sock_t s) {
#ifdef _WIN32
    u_long mode = 1;
    ioctlsocket(s, FIONBIO, &mode);
#else
    int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, flags | O_NONBLOCK);
#endif
}

static int32_t wd_server_start(uint16_t port) {
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return -1;
#endif
    g_wd_listen = socket(AF_INET, SOCK_STREAM, 0);
    if (g_wd_listen == WD_INVALID_SOCK) return -1;
    int opt = 1;
    setsockopt(g_wd_listen, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);
    if (bind(g_wd_listen, (struct sockaddr*)&addr, sizeof(addr)) != 0) {
        wd_close(g_wd_listen);
        g_wd_listen = WD_INVALID_SOCK;
        return -1;
    }
    if (listen(g_wd_listen, 16) != 0) {
        wd_close(g_wd_listen);
        g_wd_listen = WD_INVALID_SOCK;
        return -1;
    }
    wd_set_nonblock(g_wd_listen);
    return 0;
}

static void wd_send_http(wd_sock_t sock, int status, const char* json_body, size_t len) {
    char hdr[512];
    const char* msg = (status == 200) ? "OK" : (status == 404 ? "Not Found" : "Bad Request");
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
        status, msg, len);
    if (hlen > 0) send(sock, hdr, (int)hlen, 0);
    if (json_body && len > 0) send(sock, json_body, (int)len, 0);
    wd_close(sock);
}

// Extract JSON string field value (handles basic \" escapes)
static size_t wd_extract_json_str(const char* body, const char* key, char* out, size_t cap) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char* p = strstr(body, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == ':' || *p == '\t') p++;
    if (*p != '"') return 0;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < cap) {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') out[i++] = '\n';
            else if (*p == 'r') out[i++] = '\r';
            else if (*p == 't') out[i++] = '\t';
            else out[i++] = *p;
            p++;
        } else {
            out[i++] = *p++;
        }
    }
    out[i] = '\0';
    return i;
}

// Commands: 0=None, 1=Navigate(url), 2=ExecSync(script), 3=GetTitle, 4=GetUrl, 5=GetSource, 6=QuitSession
static int32_t wd_server_poll(uint8_t* out_buf, size_t cap, size_t* out_len) {
    if (out_len) *out_len = 0;
    if (g_wd_listen == WD_INVALID_SOCK) return 0;
    wd_sock_t cl = accept(g_wd_listen, NULL, NULL);
    if (cl == WD_INVALID_SOCK) return 0;

    char req[65536];
    int total = 0;
    for (int tries = 0; tries < 50 && total < (int)sizeof(req) - 1; tries++) {
        int r = recv(cl, req + total, (int)sizeof(req) - 1 - total, 0);
        if (r > 0) {
            total += r;
            req[total] = '\0';
            char* sep = strstr(req, "\r\n\r\n");
            if (sep) {
                int clen = 0;
                const char* clp = strstr(req, "Content-Length:");
                if (!clp) clp = strstr(req, "content-length:");
                if (clp) clen = atoi(clp + 15);
                int body_got = total - (int)((sep + 4) - req);
                if (body_got >= clen) break;
            }
        } else {
#ifdef _WIN32
            Sleep(2);
#else
            usleep(2000);
#endif
        }
    }
    req[total] = '\0';
    if (total == 0) { wd_close(cl); return 0; }

    char method[16] = {0}, path[512] = {0};
    sscanf(req, "%15s %511s", method, path);
    const char* body = strstr(req, "\r\n\r\n");
    body = body ? (body + 4) : "";

    if (strcmp(method, "GET") == 0 && strcmp(path, "/status") == 0) {
        const char* ok = "{\"value\":{\"ready\":true,\"message\":\"BloodBrowser WebDriver ready\"}}";
        wd_send_http(cl, 200, ok, strlen(ok));
        return 0;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/session") == 0) {
        const char* sess = "{\"value\":{\"sessionId\":\"blood-1\",\"capabilities\":{\"browserName\":\"bloodbrowser\",\"browserVersion\":\"0.5.0\"}}}";
        wd_send_http(cl, 200, sess, strlen(sess));
        return 0;
    }
    if (strcmp(method, "DELETE") == 0 && strncmp(path, "/session/", 9) == 0) {
        const char* ok = "{\"value\":null}";
        wd_send_http(cl, 200, ok, strlen(ok));
        return 6;
    }
    if (strcmp(method, "POST") == 0 && strstr(path, "/url")) {
        g_wd_client = cl;
        if (out_buf && out_len) {
            *out_len = wd_extract_json_str(body, "url", (char*)out_buf, cap);
        }
        return 1;
    }
    if (strcmp(method, "POST") == 0 && (strstr(path, "/execute/sync") || strstr(path, "/execute/async"))) {
        g_wd_client = cl;
        if (out_buf && out_len) {
            *out_len = wd_extract_json_str(body, "script", (char*)out_buf, cap);
        }
        return 2;
    }
    if (strcmp(method, "GET") == 0 && strstr(path, "/title")) {
        g_wd_client = cl;
        return 3;
    }
    if (strcmp(method, "GET") == 0 && strstr(path, "/url")) {
        g_wd_client = cl;
        return 4;
    }
    if (strcmp(method, "GET") == 0 && strstr(path, "/source")) {
        g_wd_client = cl;
        return 5;
    }
    const char* nf = "{\"value\":{\"error\":\"unknown command\",\"message\":\"Unsupported WebDriver route\"}}";
    wd_send_http(cl, 404, nf, strlen(nf));
    return 0;
}

static void wd_server_reply(int32_t status, const uint8_t* json_utf8, size_t len) {
    if (g_wd_client != WD_INVALID_SOCK) {
        wd_send_http(g_wd_client, status, (const char*)json_utf8, len);
        g_wd_client = WD_INVALID_SOCK;
    }
}
