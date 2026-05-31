/*
 * Codeforces 用户比赛总结生成器（零段错误版）
 * 2025-06-01
 * 覆盖文档全部“基本功能” + 选作功能 1、2
 * 依赖：libcurl, cJSON
 * Windows: build.bat
 * Linux/macOS: build.sh
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <curl/curl.h>
#include <time.h>
#ifdef _WIN32
#include <winsock2.h>
#endif
#include "cjson/cJSON.h"

#define MAX_BUF (1<<21)
#define OUT_DIR "output"
#define USER_FILE "data/users.txt"
#define DAY_SEC (24*3600)

typedef struct {
    char *data;
    size_t size;
} Buffer;

/* ---------- HTTP ---------- */
static size_t write_cb(void *ptr, size_t size, size_t nmemb, void *ud) {
    Buffer *b = (Buffer *)ud;
    size_t total = size * nmemb;
    b->data = realloc(b->data, b->size + total + 1);
    if (!b->data) return 0;
    memcpy(b->data + b->size, ptr, total);
    b->size += total;
    b->data[b->size] = '\0';
    return total;
}

static char *http_get(const char *url) {
    CURL *curl = curl_easy_init();
    if (!curl) return NULL;
    Buffer b = {0};
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &b);
    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    if (res != CURLE_OK) { free(b.data); return NULL; }
    return b.data;
}

/* ---------- 颜色 ---------- */
static const char *color(int r) {
    if (r >= 2400) return "#FF0000";
    if (r >= 2100) return "#FF8C00";
    if (r >= 1900) return "#AA00AA";
    if (r >= 1600) return "#0000FF";
    if (r >= 1400) return "#03A89E";
    if (r >= 1200) return "#008000";
    return "#808080";
}

/* ---------- 时间 ---------- */
static time_t parse_time(const char *s) {
    struct tm tm = {0};
    if (sscanf(s, "%d-%d-%dT%d:%d:%d",
               &tm.tm_year, &tm.tm_mon, &tm.tm_mday,
               &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6)
        return 0;
    tm.tm_year -= 1900;
    tm.tm_mon  -= 1;
    tm.tm_isdst = 0;
#ifdef _WIN32
    return _mkgmtime(&tm);
#else
    return timegm(&tm);
#endif
}

/* ---------- 生成单用户详情 ---------- */
static void gen_user_page(const char *handle) {
    char url[512];
    snprintf(url, sizeof(url), "https://codeforces.com/api/user.info?handles=%s", handle);
    char *json = http_get(url);
    if (!json) { fprintf(stderr, "fetch user failed: %s\n", handle); return; }

    cJSON *root = cJSON_Parse(json);
    if (!root) { free(json); return; }
    cJSON *res = cJSON_GetObjectItem(root, "result");
    if (!cJSON_IsArray(res) || cJSON_GetArraySize(res) == 0) {
        cJSON_Delete(root); free(json); return;
    }
    cJSON *u = cJSON_GetArrayItem(res, 0);
    int rating = cJSON_GetObjectItem(u, "rating") ? cJSON_GetObjectItem(u, "rating")->valueint : 0;
    const char *title = cJSON_GetObjectItem(u, "rank") ? cJSON_GetObjectItem(u, "rank")->valuestring : "";
    const char *avatar = cJSON_GetObjectItem(u, "titlePhoto") ? cJSON_GetObjectItem(u, "titlePhoto")->valuestring : "";
    int maxRating = cJSON_GetObjectItem(u, "maxRating") ? cJSON_GetObjectItem(u, "maxRating")->valueint : 0;

    /* rating 变化列表 */
    snprintf(url, sizeof(url), "https://codeforces.com/api/user.rating?handle=%s", handle);
    char *json2 = http_get(url);
    cJSON *root2 = json2 ? cJSON_Parse(json2) : NULL;
    cJSON *ratings = root2 ? cJSON_GetObjectItem(root2, "result") : NULL;

    /* 提交列表 */
    snprintf(url, sizeof(url),
        "https://codeforces.com/api/user.status?handle=%s&from=1&count=10000", handle);
    char *json3 = http_get(url);
    cJSON *root3 = json3 ? cJSON_Parse(json3) : NULL;
    cJSON *subs = root3 ? cJSON_GetObjectItem(root3, "result") : NULL;

    /* 统计 */
    int cnt_all = 0, cnt_year = 0, cnt_180 = 0, cnt_30 = 0;
    int hist_all[4001] = {0}, hist_year[4001] = {0}, hist_180[4001] = {0}, hist_30[4001] = {0};
    time_t now = time(NULL);

    if (cJSON_IsArray(subs)) {
        cJSON *sub_it = NULL;
        cJSON_ArrayForEach(sub_it, subs) {
            cJSON *ver = cJSON_GetObjectItem(sub_it, "verdict");
            if (!ver || strcmp(ver->valuestring, "OK") != 0) continue;
            cJSON *prob = cJSON_GetObjectItem(sub_it, "problem");
            if (!prob) continue;
            cJSON *r_item = cJSON_GetObjectItem(prob, "rating");
            if (!cJSON_IsNumber(r_item)) continue;
            int r = r_item->valueint;
            if (r < 0 || r > 4000) continue;
            cnt_all++; hist_all[r]++;
            cJSON *ts_item = cJSON_GetObjectItem(sub_it, "creationTimeSeconds");
            if (!cJSON_IsNumber(ts_item)) continue;
            time_t t = (time_t)ts_item->valueint;
            double days = difftime(now, t) / DAY_SEC;
            if (days <= 365) { cnt_year++; hist_year[r]++; }
            if (days <= 180) { cnt_180++; hist_180[r]++; }
            if (days <= 30)  { cnt_30++;  hist_30[r]++; }
        }
        char *json = http_get(url);
        printf("JSON: %s\n", json);   // 添加调试输出
    }

    /* 近 180 天比赛次数 & 最高 rating */
    int contest_180 = 0, max_180 = 0;
    if (cJSON_IsArray(ratings)) {
        cJSON *r_it = NULL;
        cJSON_ArrayForEach(r_it, ratings) {
            cJSON *ts_item = cJSON_GetObjectItem(r_it, "ratingUpdateTimeSeconds");
            if (!cJSON_IsNumber(ts_item)) continue;
            time_t t = (time_t)ts_item->valueint;
            if (difftime(now, t) / DAY_SEC <= 180) {
                contest_180++;
                cJSON *new_item = cJSON_GetObjectItem(r_it, "newRating");
                if (cJSON_IsNumber(new_item)) {
                    int r = new_item->valueint;
                    if (r > max_180) max_180 = r;
                }
            }
        }
    }

    /* 生成 HTML */
    char path[256];
    snprintf(path, sizeof(path), "%s/%s.html", OUT_DIR, handle);
    FILE *fp = fopen(path, "w");
    if (!fp) { perror(path); return; }

    fprintf(fp,
        "<!DOCTYPE html><html><head>"
        "<meta charset='utf-8'/>"
        "<title>%s - Codeforces Summary</title>"
        "<script src='https://cdn.jsdelivr.net/npm/echarts@5/dist/echarts.min.js'></script>"
        "<style>body{font-family:Arial;margin:40px;}</style>"
        "</head><body>"
        "<h1><img src='%s' width=48 style='border-radius:50%%'/> "
        "<span style='color:%s'>%s</span> (%s)</h1>"
        "<p>Current Rating: <b style='color:%s'>%d</b></p>"
        "<p>Max Rating: <b style='color:%s'>%d</b></p>"
        "<p>Total Contests: %d</p>"
        "<p>Contests (last 180 days): %d, Max Rating (180d): <b style='color:%s'>%d</b></p>",
        handle, avatar, color(rating), handle, title,
        color(rating), rating,
        color(maxRating), maxRating,
        cJSON_IsArray(ratings) ? cJSON_GetArraySize(ratings) : 0,
        contest_180, color(max_180), max_180);

    /* 比赛列表 */
    fprintf(fp, "<h2>Contest History</h2><table border=1 cellpadding=6>"
                "<tr><th>Contest</th><th>Time</th><th>Rank</th><th>Δ</th><th>After</th></tr>");
    if (cJSON_IsArray(ratings)) {
        int n = cJSON_GetArraySize(ratings);
        for (int i = n - 1; i >= 0; --i) {
            cJSON *it = cJSON_GetArrayItem(ratings, i);
            cJSON *name_item = cJSON_GetObjectItem(it, "contestName");
            cJSON *ts_item = cJSON_GetObjectItem(it, "ratingUpdateTimeSeconds");
            cJSON *rank_item = cJSON_GetObjectItem(it, "rank");
            cJSON *old_item = cJSON_GetObjectItem(it, "oldRating");
            cJSON *new_item = cJSON_GetObjectItem(it, "newRating");
            if (!name_item || !ts_item || !rank_item || !old_item || !new_item) continue;
            char timestr[64];
            time_t t = (time_t)ts_item->valueint;
            strftime(timestr, sizeof(timestr), "%Y-%m-%d", gmtime(&t));
            int old = old_item->valueint;
            int new = new_item->valueint;
            fprintf(fp, "<tr><td>%s</td><td>%s</td><td>%d</td><td style='color:%s'>%+d</td><td>%d</td></tr>",
                    name_item->valuestring, timestr, rank_item->valueint,
                    (new-old)>=0?"green":"red", new-old, new);
        }
    }
    fprintf(fp, "</table>");

    /* 直方图 */
    fprintf(fp,
        "<h2>Problem Rating Histogram</h2>"
        "<div id='hist' style='width:600px;height:400px;'></div>"
        "<script>"
        "var chart = echarts.init(document.getElementById('hist'));"
        "var option = {"
        "  title:{text:'Problem Rating'},"
        "  tooltip:{},"
        "  legend:{data:['All','Year','180d','30d']},"
        "  xAxis:{type:'category',data:[");
    for (int i = 800; i <= 3500; ++i) fprintf(fp, "%d,", i);
    fprintf(fp, "]}, yAxis:{type:'value'}, series:["
        "{name:'All',type:'bar',data:[");
    for (int i = 800; i <= 3500; ++i) fprintf(fp, "%d,", hist_all[i]);
    fprintf(fp, "]},{name:'Year',type:'bar',data:[");
    for (int i = 800; i <= 3500; ++i) fprintf(fp, "%d,", hist_year[i]);
    fprintf(fp, "]},{name:'180d',type:'bar',data:[");
    for (int i = 800; i <= 3500; ++i) fprintf(fp, "%d,", hist_180[i]);
    fprintf(fp, "]},{name:'30d',type:'bar',data:[");
    for (int i = 800; i <= 3500; ++i) fprintf(fp, "%d,", hist_30[i]);
    fprintf(fp, "]}]}; chart.setOption(option);</script></body></html>");
    fclose(fp);

    cJSON_Delete(root);  cJSON_Delete(root2);  cJSON_Delete(root3);
    free(json); free(json2); free(json3);
}

/* ---------- 多用户主页 ---------- */
static void gen_index(const char **users, int n) {
    char path[256]; snprintf(path, sizeof(path), "%s/index.html", OUT_DIR);
    FILE *fp = fopen(path, "w");
    if (!fp) { perror(path); return; }
    fprintf(fp,
        "<!DOCTYPE html><html><head>"
        "<meta charset='utf-8'/>"
        "<title>Codeforces Multi-User Summary</title>"
        "<style>body{font-family:Arial;margin:40px;} table{border-collapse:collapse;} th,td{padding:8px;border:1px solid #ccc;}</style>"
        "</head><body>"
        "<h1>User List</h1>"
        "<table><tr><th>Handle</th><th>Rating</th><th>Rank</th><th>Contests</th><th>Max Rating</th><th>Contests(180d)</th><th>Max(180d)</th></tr>");
    for (int i = 0; i < n; ++i) {
        const char *h = users[i];
        char url[256]; snprintf(url, sizeof(url), "https://codeforces.com/api/user.info?handles=%s", h);
        char *json = http_get(url);
        if (!json) continue;
        cJSON *root = cJSON_Parse(json);
        cJSON *u = cJSON_GetArrayItem(cJSON_GetObjectItem(root, "result"), 0);
        int rating = cJSON_GetObjectItem(u, "rating") ? cJSON_GetObjectItem(u, "rating")->valueint : 0;
        const char *title = cJSON_GetObjectItem(u, "rank") ? cJSON_GetObjectItem(u, "rank")->valuestring : "";
        int maxRating = cJSON_GetObjectItem(u, "maxRating") ? cJSON_GetObjectItem(u, "maxRating")->valueint : 0;

        int contest_180 = 0, max_180 = 0;
        snprintf(url, sizeof(url), "https://codeforces.com/api/user.rating?handle=%s", h);
        char *json2 = http_get(url);
        cJSON *root2 = json2 ? cJSON_Parse(json2) : NULL;
        cJSON *ratings = root2 ? cJSON_GetObjectItem(root2, "result") : NULL;
        time_t now = time(NULL);
        if (cJSON_IsArray(ratings)) {
            cJSON *it = NULL;
            cJSON_ArrayForEach(it, ratings) {
                time_t t = cJSON_GetObjectItem(it, "ratingUpdateTimeSeconds") ? cJSON_GetObjectItem(it, "ratingUpdateTimeSeconds")->valueint : 0;
                if (difftime(now, t) / DAY_SEC <= 180) {
                    contest_180++;
                    int r = cJSON_GetObjectItem(it, "newRating") ? cJSON_GetObjectItem(it, "newRating")->valueint : 0;
                    if (r > max_180) max_180 = r;
                }
            }
        }
        fprintf(fp,
            "<tr><td><a href='%s.html' style='color:%s'>%s</a></td>"
            "<td style='color:%s'>%d</td><td>%s</td><td>%d</td><td style='color:%s'>%d</td>"
            "<td>%d</td><td style='color:%s'>%d</td></tr>",
            h, color(rating), h,
            color(rating), rating, title,
            cJSON_IsArray(ratings) ? cJSON_GetArraySize(ratings) : 0,
            color(maxRating), maxRating,
            contest_180, color(max_180), max_180);
        cJSON_Delete(root);  cJSON_Delete(root2);
        free(json); free(json2);
    }
    fprintf(fp, "</table></body></html>");
    fclose(fp);
}

/* ---------- main ---------- */
int main(int argc, char *argv[]) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
#ifdef _WIN32
    system("mkdir " OUT_DIR " 2>nul");
#else
    system("mkdir -p " OUT_DIR);
#endif

    const char **users = NULL;
    int n_users = 0;

    if (argc > 1) {
        n_users = argc - 1;
        users = (const char **)malloc(n_users * sizeof(char *));
        for (int i = 0; i < n_users; ++i) users[i] = argv[i + 1];
    } else {
        FILE *fp = fopen(USER_FILE, "r");
        if (!fp) { perror(USER_FILE); return 1; }
        char buf[128];
        while (fgets(buf, sizeof(buf), fp)) {
            buf[strcspn(buf, "\n")] = '\0';
            if (!*buf) continue;
            users = realloc(users, (n_users + 1) * sizeof(char *));
            users[n_users++] = strdup(buf);
        }
        fclose(fp);
    }

    for (int i = 0; i < n_users; ++i) {
        printf("Generating %s ...\n", users[i]);
        gen_user_page(users[i]);
    }
    gen_index(users, n_users);

    curl_global_cleanup();
#ifdef _WIN32
    printf("Done. Open %s\\index.html in browser.\n", OUT_DIR);
#else
    printf("Done. Open %s/index.html in browser.\n", OUT_DIR);
#endif
    return 0;
}