#ifndef JSON_H
#define JSON_H

#include <stddef.h>

/* JSON 值类型 */
typedef enum {
    JSON_NULL,
    JSON_BOOL,
    JSON_NUMBER,
    JSON_STRING,
    JSON_ARRAY,
    JSON_OBJECT
} JsonType;

/* JSON 值结构 */
typedef struct JsonValue JsonValue;
struct JsonValue {
    JsonType type;
    union {
        int boolean;           /* JSON_BOOL */
        double number;         /* JSON_NUMBER */
        char *string;          /* JSON_STRING */
        struct {               /* JSON_ARRAY */
            JsonValue *items;
            size_t count;
            size_t capacity;
        } array;
        struct {               /* JSON_OBJECT */
            char **keys;
            JsonValue *values;
            size_t count;
            size_t capacity;
        } object;
    };
};

/* 解析错误信息 */
typedef struct {
    int line;
    int column;
    char message[256];
} JsonError;

/* 解析 */
JsonValue *json_parse(const char *text, JsonError *error);
JsonValue *json_parse_file(const char *path, JsonError *error);

/* 类型检查 */
int json_is_null(const JsonValue *v);
int json_is_bool(const JsonValue *v);
int json_is_number(const JsonValue *v);
int json_is_string(const JsonValue *v);
int json_is_array(const JsonValue *v);
int json_is_object(const JsonValue *v);

/* 值访问 */
int json_bool_value(const JsonValue *v);
double json_number_value(const JsonValue *v);
const char *json_string_value(const JsonValue *v);

/* 数组访问 */
size_t json_array_length(const JsonValue *v);
JsonValue *json_array_get(const JsonValue *v, size_t index);

/* 对象访问 */
size_t json_object_length(const JsonValue *v);
JsonValue *json_object_get(const JsonValue *v, const char *key);
const char *json_object_key(const JsonValue *v, size_t index);
JsonValue *json_object_value(const JsonValue *v, size_t index);

/* 便捷访问（支持路径，如 "monitors.0.scale"） */
JsonValue *json_get(const JsonValue *v, const char *path);
int json_get_bool(const JsonValue *v, const char *path, int default_val);
double json_get_number(const JsonValue *v, const char *path, double default_val);
const char *json_get_string(const JsonValue *v, const char *path, const char *default_val);

/* 释放 */
void json_free(JsonValue *v);

#endif /* JSON_H */
