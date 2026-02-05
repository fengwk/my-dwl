#include "json.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 解析上下文 */
typedef struct {
    const char *text;
    const char *pos;
    int line;
    int column;
    int depth;          /* 当前嵌套深度 */
    JsonError *error;
} ParseContext;

/* 最大嵌套深度 */
#define JSON_MAX_DEPTH 512

/* 前向声明 */
static JsonValue *parse_value(ParseContext *ctx);
static void json_free_internal(JsonValue *v);

/* 内存分配 */
static void *json_alloc(size_t size)
{
    return calloc(1, size);
}

static char *json_strdup(const char *s)
{
    size_t len;
    char *dup;
    
    if (!s) return NULL;
    len = strlen(s);
    dup = malloc(len + 1);
    if (dup) {
        memcpy(dup, s, len + 1);
    }
    return dup;
}

/* 错误设置 */
static void set_error(ParseContext *ctx, const char *msg)
{
    if (ctx->error) {
        ctx->error->line = ctx->line;
        ctx->error->column = ctx->column;
        snprintf(ctx->error->message, sizeof(ctx->error->message), "%s", msg);
    }
}

/* 跳过空白和注释 */
static void skip_whitespace(ParseContext *ctx)
{
    while (*ctx->pos) {
        if (*ctx->pos == '\n') {
            ctx->pos++;
            ctx->line++;
            ctx->column = 1;
        } else if (isspace((unsigned char)*ctx->pos)) {
            ctx->pos++;
            ctx->column++;
        } else if (ctx->pos[0] == '/' && ctx->pos[1] == '/') {
            /* 单行注释 */
            ctx->pos += 2;
            while (*ctx->pos && *ctx->pos != '\n') {
                ctx->pos++;
            }
        } else if (ctx->pos[0] == '/' && ctx->pos[1] == '*') {
            /* 多行注释 */
            ctx->pos += 2;
            ctx->column += 2;
            while (*ctx->pos && !(ctx->pos[0] == '*' && ctx->pos[1] == '/')) {
                if (*ctx->pos == '\n') {
                    ctx->line++;
                    ctx->column = 1;
                } else {
                    ctx->column++;
                }
                ctx->pos++;
            }
            if (!*ctx->pos) {
                /* 未终止的块注释，静默处理（文件结束） */
                break;
            }
            ctx->pos += 2;
            ctx->column += 2;
        } else {
            break;
        }
    }
}

/* 解析 null */
static JsonValue *parse_null(ParseContext *ctx)
{
    JsonValue *v;
    
    if (strncmp(ctx->pos, "null", 4) == 0 && !isalnum((unsigned char)ctx->pos[4])) {
        ctx->pos += 4;
        ctx->column += 4;
        v = json_alloc(sizeof(JsonValue));
        if (!v) {
            set_error(ctx, "Out of memory");
            return NULL;
        }
        v->type = JSON_NULL;
        return v;
    }
    return NULL;
}

/* 解析 true/false */
static JsonValue *parse_bool(ParseContext *ctx)
{
    JsonValue *v;
    
    if (strncmp(ctx->pos, "true", 4) == 0 && !isalnum((unsigned char)ctx->pos[4])) {
        ctx->pos += 4;
        ctx->column += 4;
        v = json_alloc(sizeof(JsonValue));
        if (!v) {
            set_error(ctx, "Out of memory");
            return NULL;
        }
        v->type = JSON_BOOL;
        v->boolean = 1;
        return v;
    }
    if (strncmp(ctx->pos, "false", 5) == 0 && !isalnum((unsigned char)ctx->pos[5])) {
        ctx->pos += 5;
        ctx->column += 5;
        v = json_alloc(sizeof(JsonValue));
        if (!v) {
            set_error(ctx, "Out of memory");
            return NULL;
        }
        v->type = JSON_BOOL;
        v->boolean = 0;
        return v;
    }
    return NULL;
}

/* 解析数字 */
static JsonValue *parse_number(ParseContext *ctx)
{
    const char *start = ctx->pos;
    size_t len;
    char *numstr;
    JsonValue *v;
    
    /* 负号 */
    if (*ctx->pos == '-') {
        ctx->pos++;
    }
    
    /* 整数部分 */
    if (*ctx->pos == '0') {
        ctx->pos++;
        /* JSON 禁止前导零 (如 01, 007)，0 后面只能是 . 或 e 或结束 */
        if (isdigit((unsigned char)*ctx->pos)) {
            set_error(ctx, "Leading zeros not allowed");
            ctx->pos = start;
            return NULL;
        }
    } else if (isdigit((unsigned char)*ctx->pos)) {
        while (isdigit((unsigned char)*ctx->pos)) {
            ctx->pos++;
        }
    } else {
        ctx->pos = start;
        return NULL;
    }
    
    /* 小数部分 */
    if (*ctx->pos == '.') {
        ctx->pos++;
        if (!isdigit((unsigned char)*ctx->pos)) {
            set_error(ctx, "Expected digit after decimal point");
            ctx->pos = start;
            return NULL;
        }
        while (isdigit((unsigned char)*ctx->pos)) {
            ctx->pos++;
        }
    }
    
    /* 指数部分 */
    if (*ctx->pos == 'e' || *ctx->pos == 'E') {
        ctx->pos++;
        if (*ctx->pos == '+' || *ctx->pos == '-') {
            ctx->pos++;
        }
        if (!isdigit((unsigned char)*ctx->pos)) {
            set_error(ctx, "Expected digit in exponent");
            ctx->pos = start;
            return NULL;
        }
        while (isdigit((unsigned char)*ctx->pos)) {
            ctx->pos++;
        }
    }
    
    len = ctx->pos - start;
    ctx->column += len;
    
    numstr = malloc(len + 1);
    if (!numstr) {
        set_error(ctx, "Out of memory");
        return NULL;
    }
    memcpy(numstr, start, len);
    numstr[len] = '\0';
    
    v = json_alloc(sizeof(JsonValue));
    if (!v) {
        free(numstr);
        set_error(ctx, "Out of memory");
        return NULL;
    }
    v->type = JSON_NUMBER;
    v->number = strtod(numstr, NULL);
    free(numstr);
    
    return v;
}

/* 解析 4 位十六进制数 */
static int parse_hex4(ParseContext *ctx, unsigned int *out)
{
    unsigned int val = 0;
    int i;
    char c;
    
    for (i = 0; i < 4; i++) {
        if (!*ctx->pos) {
            set_error(ctx, "Unexpected end in unicode escape");
            return 0;
        }
        c = *ctx->pos++;
        ctx->column++;
        val <<= 4;
        if (c >= '0' && c <= '9') {
            val |= c - '0';
        } else if (c >= 'a' && c <= 'f') {
            val |= c - 'a' + 10;
        } else if (c >= 'A' && c <= 'F') {
            val |= c - 'A' + 10;
        } else {
            set_error(ctx, "Invalid unicode escape");
            return 0;
        }
    }
    *out = val;
    return 1;
}

/* 解析 unicode 转义 \uXXXX (支持 UTF-16 代理对) */
static int parse_unicode_escape(ParseContext *ctx, char **out)
{
    unsigned int codepoint;
    unsigned int high, low;
    
    if (!parse_hex4(ctx, &high)) {
        return 0;
    }
    
    /* 检测 UTF-16 高代理 (U+D800 - U+DBFF) */
    if (high >= 0xD800 && high <= 0xDBFF) {
        /* 期望后续 \uXXXX 低代理 */
        if (ctx->pos[0] != '\\' || ctx->pos[1] != 'u') {
            set_error(ctx, "Expected low surrogate after high surrogate");
            return 0;
        }
        ctx->pos += 2;
        ctx->column += 2;
        
        if (!parse_hex4(ctx, &low)) {
            return 0;
        }
        
        /* 验证低代理 (U+DC00 - U+DFFF) */
        if (low < 0xDC00 || low > 0xDFFF) {
            set_error(ctx, "Invalid low surrogate");
            return 0;
        }
        
        /* 组合为完整码点 */
        codepoint = 0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00);
    } else if (high >= 0xDC00 && high <= 0xDFFF) {
        /* 孤立的低代理 */
        set_error(ctx, "Unexpected low surrogate");
        return 0;
    } else {
        codepoint = high;
    }
    
    /* UTF-8 编码 */
    if (codepoint < 0x80) {
        *(*out)++ = (char)codepoint;
    } else if (codepoint < 0x800) {
        *(*out)++ = (char)(0xC0 | (codepoint >> 6));
        *(*out)++ = (char)(0x80 | (codepoint & 0x3F));
    } else if (codepoint < 0x10000) {
        *(*out)++ = (char)(0xE0 | (codepoint >> 12));
        *(*out)++ = (char)(0x80 | ((codepoint >> 6) & 0x3F));
        *(*out)++ = (char)(0x80 | (codepoint & 0x3F));
    } else {
        *(*out)++ = (char)(0xF0 | (codepoint >> 18));
        *(*out)++ = (char)(0x80 | ((codepoint >> 12) & 0x3F));
        *(*out)++ = (char)(0x80 | ((codepoint >> 6) & 0x3F));
        *(*out)++ = (char)(0x80 | (codepoint & 0x3F));
    }
    return 1;
}

/* 解析字符串 */
static JsonValue *parse_string(ParseContext *ctx)
{
    size_t capacity;
    char *buf;
    char *out;
    char *newbuf;
    size_t used;
    JsonValue *v;
    
    if (*ctx->pos != '"') {
        return NULL;
    }
    ctx->pos++;
    ctx->column++;
    
    /* 预分配缓冲区 */
    capacity = 64;
    buf = malloc(capacity);
    if (!buf) {
        set_error(ctx, "Out of memory");
        return NULL;
    }
    out = buf;
    
    while (*ctx->pos && *ctx->pos != '"') {
        /* 确保有足够空间 */
        if ((size_t)(out - buf) >= capacity - 8) {
            used = out - buf;
            capacity *= 2;
            newbuf = realloc(buf, capacity);
            if (!newbuf) {
                free(buf);
                set_error(ctx, "Out of memory");
                return NULL;
            }
            buf = newbuf;
            out = buf + used;
        }
        
        if (*ctx->pos == '\\') {
            ctx->pos++;
            ctx->column++;
            switch (*ctx->pos) {
                case '"':  *out++ = '"'; break;
                case '\\': *out++ = '\\'; break;
                case '/':  *out++ = '/'; break;
                case 'b':  *out++ = '\b'; break;
                case 'f':  *out++ = '\f'; break;
                case 'n':  *out++ = '\n'; break;
                case 'r':  *out++ = '\r'; break;
                case 't':  *out++ = '\t'; break;
                case 'u':
                    ctx->pos++;
                    ctx->column++;
                    if (!parse_unicode_escape(ctx, &out)) {
                        free(buf);
                        return NULL;
                    }
                    continue;
                default:
                    set_error(ctx, "Invalid escape sequence");
                    free(buf);
                    return NULL;
            }
            ctx->pos++;
            ctx->column++;
        } else if ((unsigned char)*ctx->pos < 0x20) {
            /* JSON 禁止未转义的控制字符 */
            set_error(ctx, "Unescaped control character in string");
            free(buf);
            return NULL;
        } else {
            *out++ = *ctx->pos++;
            ctx->column++;
        }
    }
    
    if (*ctx->pos != '"') {
        set_error(ctx, "Unterminated string");
        free(buf);
        return NULL;
    }
    ctx->pos++;
    ctx->column++;
    
    *out = '\0';
    
    v = json_alloc(sizeof(JsonValue));
    if (!v) {
        free(buf);
        set_error(ctx, "Out of memory");
        return NULL;
    }
    v->type = JSON_STRING;
    v->string = buf;
    return v;
}

/* 解析数组 */
static JsonValue *parse_array(ParseContext *ctx)
{
    JsonValue *v;
    JsonValue *item;
    JsonValue *newitems;
    
    if (*ctx->pos != '[') {
        return NULL;
    }
    
    /* 检查嵌套深度 */
    if (ctx->depth >= JSON_MAX_DEPTH) {
        set_error(ctx, "Maximum nesting depth exceeded");
        return NULL;
    }
    ctx->depth++;
    
    ctx->pos++;
    ctx->column++;
    
    v = json_alloc(sizeof(JsonValue));
    if (!v) {
        ctx->depth--;
        set_error(ctx, "Out of memory");
        return NULL;
    }
    v->type = JSON_ARRAY;
    v->array.items = NULL;
    v->array.count = 0;
    v->array.capacity = 0;
    
    skip_whitespace(ctx);
    
    /* 空数组 */
    if (*ctx->pos == ']') {
        ctx->pos++;
        ctx->column++;
        ctx->depth--;
        return v;
    }
    
    while (1) {
        item = parse_value(ctx);
        if (!item) {
            json_free_internal(v);
            free(v);
            ctx->depth--;
            return NULL;
        }
        
        /* 扩容 */
        if (v->array.count >= v->array.capacity) {
            v->array.capacity = v->array.capacity ? v->array.capacity * 2 : 8;
            newitems = realloc(v->array.items, v->array.capacity * sizeof(JsonValue));
            if (!newitems) {
                json_free_internal(item);
                free(item);
                json_free_internal(v);
                free(v);
                ctx->depth--;
                set_error(ctx, "Out of memory");
                return NULL;
            }
            v->array.items = newitems;
        }
        v->array.items[v->array.count++] = *item;
        free(item); /* 只释放外壳，内容已复制 */
        
        skip_whitespace(ctx);
        
        if (*ctx->pos == ']') {
            ctx->pos++;
            ctx->column++;
            ctx->depth--;
            return v;
        }
        
        if (*ctx->pos != ',') {
            set_error(ctx, "Expected ',' or ']' in array");
            json_free_internal(v);
            free(v);
            ctx->depth--;
            return NULL;
        }
        ctx->pos++;
        ctx->column++;
    }
}

/* 解析对象 */
static JsonValue *parse_object(ParseContext *ctx)
{
    JsonValue *v;
    JsonValue *key;
    JsonValue *val;
    char **newkeys;
    JsonValue *newvalues;
    
    if (*ctx->pos != '{') {
        return NULL;
    }
    
    /* 检查嵌套深度 */
    if (ctx->depth >= JSON_MAX_DEPTH) {
        set_error(ctx, "Maximum nesting depth exceeded");
        return NULL;
    }
    ctx->depth++;
    
    ctx->pos++;
    ctx->column++;
    
    v = json_alloc(sizeof(JsonValue));
    if (!v) {
        ctx->depth--;
        set_error(ctx, "Out of memory");
        return NULL;
    }
    v->type = JSON_OBJECT;
    v->object.keys = NULL;
    v->object.values = NULL;
    v->object.count = 0;
    v->object.capacity = 0;
    
    skip_whitespace(ctx);
    
    /* 空对象 */
    if (*ctx->pos == '}') {
        ctx->pos++;
        ctx->column++;
        ctx->depth--;
        return v;
    }
    
    while (1) {
        skip_whitespace(ctx);
        
        /* 解析键 */
        key = parse_string(ctx);
        if (!key) {
            set_error(ctx, "Expected string key in object");
            json_free_internal(v);
            free(v);
            ctx->depth--;
            return NULL;
        }
        
        skip_whitespace(ctx);
        
        if (*ctx->pos != ':') {
            set_error(ctx, "Expected ':' after key");
            json_free_internal(key);
            free(key);
            json_free_internal(v);
            free(v);
            ctx->depth--;
            return NULL;
        }
        ctx->pos++;
        ctx->column++;
        
        /* 解析值 */
        val = parse_value(ctx);
        if (!val) {
            json_free_internal(key);
            free(key);
            json_free_internal(v);
            free(v);
            ctx->depth--;
            return NULL;
        }
        
        /* 扩容 */
        if (v->object.count >= v->object.capacity) {
            v->object.capacity = v->object.capacity ? v->object.capacity * 2 : 8;
            newkeys = realloc(v->object.keys, v->object.capacity * sizeof(char *));
            if (!newkeys) {
                json_free_internal(key);
                free(key);
                json_free_internal(val);
                free(val);
                json_free_internal(v);
                free(v);
                ctx->depth--;
                set_error(ctx, "Out of memory");
                return NULL;
            }
            v->object.keys = newkeys;
            newvalues = realloc(v->object.values, v->object.capacity * sizeof(JsonValue));
            if (!newvalues) {
                json_free_internal(key);
                free(key);
                json_free_internal(val);
                free(val);
                json_free_internal(v);
                free(v);
                ctx->depth--;
                set_error(ctx, "Out of memory");
                return NULL;
            }
            v->object.values = newvalues;
        }
        v->object.keys[v->object.count] = key->string;
        v->object.values[v->object.count] = *val;
        v->object.count++;
        key->string = NULL; /* 转移所有权 */
        free(key); /* 只释放外壳 */
        free(val); /* 只释放外壳，内容已复制 */
        
        skip_whitespace(ctx);
        
        if (*ctx->pos == '}') {
            ctx->pos++;
            ctx->column++;
            ctx->depth--;
            return v;
        }
        
        if (*ctx->pos != ',') {
            set_error(ctx, "Expected ',' or '}' in object");
            json_free_internal(v);
            free(v);
            ctx->depth--;
            return NULL;
        }
        ctx->pos++;
        ctx->column++;
    }
}

/* 检查是否已设置错误 */
static int has_error(ParseContext *ctx)
{
    return ctx->error && ctx->error->message[0] != '\0';
}

/* 解析任意值 */
static JsonValue *parse_value(ParseContext *ctx)
{
    JsonValue *v;
    
    skip_whitespace(ctx);
    
    if (!*ctx->pos) {
        set_error(ctx, "Unexpected end of input");
        return NULL;
    }
    
    if ((v = parse_null(ctx))) return v;
    if ((v = parse_bool(ctx))) return v;
    if ((v = parse_number(ctx))) return v;
    if ((v = parse_string(ctx))) return v;
    if ((v = parse_array(ctx))) return v;
    if (has_error(ctx)) return NULL;
    if ((v = parse_object(ctx))) return v;
    if (has_error(ctx)) return NULL;
    
    set_error(ctx, "Unexpected character");
    return NULL;
}

/* 公开 API: 解析字符串 */
JsonValue *json_parse(const char *text, JsonError *error)
{
    ParseContext ctx;
    JsonValue *v;
    
    if (!text) {
        if (error) {
            error->line = 0;
            error->column = 0;
            snprintf(error->message, sizeof(error->message), "NULL input");
        }
        return NULL;
    }
    
    ctx.text = text;
    ctx.pos = text;
    ctx.line = 1;
    ctx.column = 1;
    ctx.depth = 0;
    ctx.error = error;
    
    if (error) {
        error->message[0] = '\0';
    }
    
    v = parse_value(&ctx);
    
    if (v) {
        skip_whitespace(&ctx);
        if (*ctx.pos) {
            set_error(&ctx, "Unexpected content after JSON");
            json_free(v);
            return NULL;
        }
    }
    
    return v;
}

/* 公开 API: 解析文件 */
JsonValue *json_parse_file(const char *path, JsonError *error)
{
    FILE *f;
    long size;
    char *text;
    size_t nread;
    JsonValue *v;
    
    if (!path) {
        if (error) {
            error->line = 0;
            error->column = 0;
            snprintf(error->message, sizeof(error->message), "NULL path");
        }
        return NULL;
    }
    
    f = fopen(path, "r");
    if (!f) {
        if (error) {
            error->line = 0;
            error->column = 0;
            snprintf(error->message, sizeof(error->message), "Cannot open file: %s", path);
        }
        return NULL;
    }
    
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    if (size < 0) {
        fclose(f);
        if (error) {
            error->line = 0;
            error->column = 0;
            snprintf(error->message, sizeof(error->message), "Cannot read file size: %s", path);
        }
        return NULL;
    }
    fseek(f, 0, SEEK_SET);
    
    text = malloc(size + 1);
    if (!text) {
        fclose(f);
        if (error) {
            error->line = 0;
            error->column = 0;
            snprintf(error->message, sizeof(error->message), "Out of memory");
        }
        return NULL;
    }
    
    nread = fread(text, 1, size, f);
    text[nread] = '\0';
    fclose(f);
    
    v = json_parse(text, error);
    free(text);
    return v;
}

/* 类型检查 */
int json_is_null(const JsonValue *v)   { return v && v->type == JSON_NULL; }
int json_is_bool(const JsonValue *v)   { return v && v->type == JSON_BOOL; }
int json_is_number(const JsonValue *v) { return v && v->type == JSON_NUMBER; }
int json_is_string(const JsonValue *v) { return v && v->type == JSON_STRING; }
int json_is_array(const JsonValue *v)  { return v && v->type == JSON_ARRAY; }
int json_is_object(const JsonValue *v) { return v && v->type == JSON_OBJECT; }

/* 值访问 */
int json_bool_value(const JsonValue *v)
{
    return (v && v->type == JSON_BOOL) ? v->boolean : 0;
}

double json_number_value(const JsonValue *v)
{
    return (v && v->type == JSON_NUMBER) ? v->number : 0.0;
}

const char *json_string_value(const JsonValue *v)
{
    return (v && v->type == JSON_STRING) ? v->string : NULL;
}

/* 数组访问 */
size_t json_array_length(const JsonValue *v)
{
    return (v && v->type == JSON_ARRAY) ? v->array.count : 0;
}

JsonValue *json_array_get(const JsonValue *v, size_t index)
{
    if (!v || v->type != JSON_ARRAY || index >= v->array.count) {
        return NULL;
    }
    return &v->array.items[index];
}

/* 对象访问 */
size_t json_object_length(const JsonValue *v)
{
    return (v && v->type == JSON_OBJECT) ? v->object.count : 0;
}

JsonValue *json_object_get(const JsonValue *v, const char *key)
{
    size_t i;
    
    if (!v || v->type != JSON_OBJECT || !key) {
        return NULL;
    }
    /* 从后向前查找，返回最后一个匹配（后者覆盖前者） */
    for (i = v->object.count; i > 0; i--) {
        if (strcmp(v->object.keys[i - 1], key) == 0) {
            return &v->object.values[i - 1];
        }
    }
    return NULL;
}

const char *json_object_key(const JsonValue *v, size_t index)
{
    if (!v || v->type != JSON_OBJECT || index >= v->object.count) {
        return NULL;
    }
    return v->object.keys[index];
}

JsonValue *json_object_value(const JsonValue *v, size_t index)
{
    if (!v || v->type != JSON_OBJECT || index >= v->object.count) {
        return NULL;
    }
    return &v->object.values[index];
}

/* 路径访问: "key.0.subkey" */
JsonValue *json_get(const JsonValue *v, const char *path)
{
    JsonValue *current;
    char *pathcopy;
    char *token;
    char *next;
    char *endptr;
    long index;
    
    if (!v || !path) {
        return NULL;
    }
    
    /* 空路径返回根节点 */
    if (*path == '\0') {
        return (JsonValue *)v;
    }
    
    current = (JsonValue *)v;
    pathcopy = json_strdup(path);
    if (!pathcopy) {
        return NULL;
    }
    token = pathcopy;
    
    while (token && current) {
        /* 空 token 表示路径无效 (如 ".a" 或 "a.") */
        if (*token == '\0') {
            current = NULL;
            break;
        }
        
        /* 查找分隔符 */
        next = strchr(token, '.');
        if (next) {
            *next++ = '\0';
        }
        
        if (current->type == JSON_OBJECT) {
            current = json_object_get(current, token);
        } else if (current->type == JSON_ARRAY) {
            index = strtol(token, &endptr, 10);
            if (*endptr != '\0' || index < 0) {
                current = NULL;
            } else {
                current = json_array_get(current, (size_t)index);
            }
        } else {
            current = NULL;
        }
        
        token = next;
    }
    
    free(pathcopy);
    return current;
}

/* 便捷访问 */
int json_get_bool(const JsonValue *v, const char *path, int default_val)
{
    JsonValue *val = json_get(v, path);
    return json_is_bool(val) ? json_bool_value(val) : default_val;
}

double json_get_number(const JsonValue *v, const char *path, double default_val)
{
    JsonValue *val = json_get(v, path);
    return json_is_number(val) ? json_number_value(val) : default_val;
}

const char *json_get_string(const JsonValue *v, const char *path, const char *default_val)
{
    JsonValue *val = json_get(v, path);
    return json_is_string(val) ? json_string_value(val) : default_val;
}

/* 递归释放内部结构（不释放根节点本身） */
static void json_free_internal(JsonValue *v)
{
    size_t i;
    
    if (!v) return;
    
    switch (v->type) {
        case JSON_STRING:
            free(v->string);
            v->string = NULL;
            break;
        case JSON_ARRAY:
            for (i = 0; i < v->array.count; i++) {
                json_free_internal(&v->array.items[i]);
            }
            free(v->array.items);
            v->array.items = NULL;
            v->array.count = 0;
            break;
        case JSON_OBJECT:
            for (i = 0; i < v->object.count; i++) {
                free(v->object.keys[i]);
                json_free_internal(&v->object.values[i]);
            }
            free(v->object.keys);
            free(v->object.values);
            v->object.keys = NULL;
            v->object.values = NULL;
            v->object.count = 0;
            break;
        default:
            break;
    }
}

/* 释放 JSON 值及其所有子元素 */
void json_free(JsonValue *v)
{
    if (!v) return;
    json_free_internal(v);
    free(v);
}
