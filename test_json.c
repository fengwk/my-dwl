#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "json.h"

static int tests_run = 0;
static int tests_passed = 0;

#define TEST(name) do { \
    printf("  %-50s", name); \
    tests_run++; \
} while(0)

#define PASS() do { \
    printf("[PASS]\n"); \
    tests_passed++; \
} while(0)

#define FAIL(msg) do { \
    printf("[FAIL] %s\n", msg); \
} while(0)

/* 测试基本类型 */
static void test_null(void)
{
    JsonValue *v;
    JsonError err;
    
    TEST("parse null");
    v = json_parse("null", &err);
    if (v && json_is_null(v)) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
}

static void test_bool(void)
{
    JsonValue *v;
    JsonError err;
    
    TEST("parse true");
    v = json_parse("true", &err);
    if (v && json_is_bool(v) && json_bool_value(v) == 1) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse false");
    v = json_parse("false", &err);
    if (v && json_is_bool(v) && json_bool_value(v) == 0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
}

static void test_number(void)
{
    JsonValue *v;
    JsonError err;
    
    TEST("parse integer");
    v = json_parse("42", &err);
    if (v && json_is_number(v) && json_number_value(v) == 42.0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse negative");
    v = json_parse("-123", &err);
    if (v && json_is_number(v) && json_number_value(v) == -123.0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse float");
    v = json_parse("3.14159", &err);
    if (v && json_is_number(v) && json_number_value(v) > 3.14 && json_number_value(v) < 3.15) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse scientific");
    v = json_parse("1.5e10", &err);
    if (v && json_is_number(v) && json_number_value(v) == 1.5e10) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
}

static void test_string(void)
{
    JsonValue *v;
    JsonError err;
    
    TEST("parse simple string");
    v = json_parse("\"hello\"", &err);
    if (v && json_is_string(v) && strcmp(json_string_value(v), "hello") == 0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse escape sequences");
    v = json_parse("\"a\\tb\\nc\"", &err);
    if (v && json_is_string(v) && strcmp(json_string_value(v), "a\tb\nc") == 0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse unicode escape");
    v = json_parse("\"\\u0041\\u0042\"", &err);
    if (v && json_is_string(v) && strcmp(json_string_value(v), "AB") == 0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse unicode surrogate pair");
    v = json_parse("\"\\uD83D\\uDE00\"", &err);  /* 😀 emoji */
    if (v && json_is_string(v)) {
        const char *s = json_string_value(v);
        /* UTF-8: F0 9F 98 80 */
        if ((unsigned char)s[0] == 0xF0 &&
            (unsigned char)s[1] == 0x9F &&
            (unsigned char)s[2] == 0x98 &&
            (unsigned char)s[3] == 0x80 &&
            s[4] == '\0') {
            PASS();
        } else {
            FAIL("wrong UTF-8 encoding");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
}

static void test_array(void)
{
    JsonValue *v;
    JsonError err;
    
    TEST("parse empty array");
    v = json_parse("[]", &err);
    if (v && json_is_array(v) && json_array_length(v) == 0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse simple array");
    v = json_parse("[1, 2, 3]", &err);
    if (v && json_is_array(v) && json_array_length(v) == 3) {
        if (json_number_value(json_array_get(v, 0)) == 1.0 &&
            json_number_value(json_array_get(v, 1)) == 2.0 &&
            json_number_value(json_array_get(v, 2)) == 3.0) {
            PASS();
        } else {
            FAIL("wrong values");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse nested array");
    v = json_parse("[[1, 2], [3, 4]]", &err);
    if (v && json_is_array(v) && json_array_length(v) == 2) {
        JsonValue *inner = json_array_get(v, 0);
        if (inner && json_array_length(inner) == 2) {
            PASS();
        } else {
            FAIL("wrong inner array");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
}

static void test_object(void)
{
    JsonValue *v;
    JsonError err;
    
    TEST("parse empty object");
    v = json_parse("{}", &err);
    if (v && json_is_object(v) && json_object_length(v) == 0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse simple object");
    v = json_parse("{\"a\": 1, \"b\": 2}", &err);
    if (v && json_is_object(v) && json_object_length(v) == 2) {
        JsonValue *a = json_object_get(v, "a");
        JsonValue *b = json_object_get(v, "b");
        if (a && json_number_value(a) == 1.0 &&
            b && json_number_value(b) == 2.0) {
            PASS();
        } else {
            FAIL("wrong values");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse nested object");
    v = json_parse("{\"outer\": {\"inner\": 42}}", &err);
    if (v && json_is_object(v)) {
        JsonValue *outer = json_object_get(v, "outer");
        if (outer && json_is_object(outer)) {
            JsonValue *inner = json_object_get(outer, "inner");
            if (inner && json_number_value(inner) == 42.0) {
                PASS();
            } else {
                FAIL("wrong inner value");
            }
        } else {
            FAIL("wrong outer");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("duplicate keys last wins");
    v = json_parse("{\"a\": 1, \"a\": 2}", &err);
    if (v && json_is_object(v)) {
        JsonValue *a = json_object_get(v, "a");
        if (a && json_number_value(a) == 2.0) {
            PASS();
        } else {
            FAIL("should return last value");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
}

static void test_path_access(void)
{
    JsonValue *v;
    JsonError err;
    const char *json = "{\"a\": {\"b\": [1, 2, {\"c\": \"hello\"}]}}";
    
    TEST("path access nested object");
    v = json_parse(json, &err);
    if (v) {
        double num = json_get_number(v, "a.b.0", -1);
        if (num == 1.0) {
            PASS();
        } else {
            FAIL("wrong value");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("path access array index");
    v = json_parse(json, &err);
    if (v) {
        double num = json_get_number(v, "a.b.1", -1);
        if (num == 2.0) {
            PASS();
        } else {
            FAIL("wrong value");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("path access deep string");
    v = json_parse(json, &err);
    if (v) {
        const char *str = json_get_string(v, "a.b.2.c", NULL);
        if (str && strcmp(str, "hello") == 0) {
            PASS();
        } else {
            FAIL("wrong value");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("path access default value");
    v = json_parse(json, &err);
    if (v) {
        double num = json_get_number(v, "nonexistent.path", 999.0);
        if (num == 999.0) {
            PASS();
        } else {
            FAIL("wrong default");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
}

static void test_comments(void)
{
    JsonValue *v;
    JsonError err;
    
    TEST("parse with line comment");
    v = json_parse("// comment\n{\"a\": 1}", &err);
    if (v && json_is_object(v)) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("parse with block comment");
    v = json_parse("/* comment */ {\"a\": 1}", &err);
    if (v && json_is_object(v)) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
}

static void test_errors(void)
{
    JsonValue *v;
    JsonError err;
    
    TEST("error: invalid json");
    v = json_parse("invalid", &err);
    if (!v && strlen(err.message) > 0) {
        PASS();
    } else {
        FAIL("should fail");
        json_free(v);
    }
    
    TEST("error: unterminated string");
    v = json_parse("\"hello", &err);
    if (!v && strlen(err.message) > 0) {
        PASS();
    } else {
        FAIL("should fail");
        json_free(v);
    }
    
    TEST("error: trailing content");
    v = json_parse("{} extra", &err);
    if (!v && strlen(err.message) > 0) {
        PASS();
    } else {
        FAIL("should fail");
        json_free(v);
    }
    
    TEST("error: leading zeros");
    v = json_parse("01", &err);
    if (!v && strlen(err.message) > 0) {
        PASS();
    } else {
        FAIL("should fail");
        json_free(v);
    }
    
    TEST("error: control character");
    v = json_parse("\"hello\tworld\"", &err);  /* unescaped tab */
    if (!v && strlen(err.message) > 0) {
        PASS();
    } else {
        FAIL("should fail");
        json_free(v);
    }
    
    TEST("error: max depth exceeded");
    {
        /* 构造 600 层嵌套数组 */
        char deep[1300];
        int i;
        for (i = 0; i < 600; i++) deep[i] = '[';
        for (i = 600; i < 1200; i++) deep[i] = ']';
        deep[1200] = '\0';
        v = json_parse(deep, &err);
        if (!v && strstr(err.message, "nesting") != NULL) {
            PASS();
        } else {
            FAIL(err.message);
            json_free(v);
        }
    }
}

static void test_complex(void)
{
    JsonValue *v;
    JsonError err;
    const char *json = 
        "{\n"
        "  \"name\": \"dwl\",\n"
        "  \"version\": 0.8,\n"
        "  \"enabled\": true,\n"
        "  \"monitors\": [\n"
        "    {\"name\": \"eDP-1\", \"scale\": 2},\n"
        "    {\"name\": \"HDMI-A-1\", \"scale\": 1}\n"
        "  ],\n"
        "  \"keys\": null\n"
        "}";
    
    TEST("parse complex config");
    v = json_parse(json, &err);
    if (v && json_is_object(v)) {
        const char *name = json_get_string(v, "name", NULL);
        double version = json_get_number(v, "version", 0);
        int enabled = json_get_bool(v, "enabled", 0);
        double scale = json_get_number(v, "monitors.0.scale", 0);
        const char *mon_name = json_get_string(v, "monitors.1.name", NULL);
        
        if (name && strcmp(name, "dwl") == 0 &&
            version > 0.7 && version < 0.9 &&
            enabled == 1 &&
            scale == 2.0 &&
            mon_name && strcmp(mon_name, "HDMI-A-1") == 0) {
            PASS();
        } else {
            FAIL("wrong values");
        }
    } else {
        FAIL(err.message);
    }
    json_free(v);
}

/* 边界情况测试 */
static void test_edge_cases(void)
{
    JsonValue *v;
    JsonError err;
    
    /* 数字边界 */
    TEST("edge: negative zero");
    v = json_parse("-0", &err);
    if (v && json_is_number(v)) { PASS(); } else { FAIL(err.message); }
    json_free(v);
    
    TEST("edge: decimal no fraction (1.)");
    v = json_parse("1.", &err);
    if (!v) { PASS(); } else { FAIL("should fail"); json_free(v); }
    
    TEST("edge: exponent no digits (1e)");
    v = json_parse("1e", &err);
    if (!v) { PASS(); } else { FAIL("should fail"); json_free(v); }
    
    /* 字符串边界 */
    TEST("edge: lone high surrogate");
    v = json_parse("\"\\uD800\"", &err);
    if (!v) { PASS(); } else { FAIL("should fail"); json_free(v); }
    
    TEST("edge: invalid low surrogate");
    v = json_parse("\"\\uD800\\u0041\"", &err);
    if (!v) { PASS(); } else { FAIL("should fail"); json_free(v); }
    
    TEST("edge: all standard escapes");
    v = json_parse("\"\\\"\\\\\\b\\f\\n\\r\\t\\/\"", &err);
    if (v && json_is_string(v) && strcmp(json_string_value(v), "\"\\\b\f\n\r\t/") == 0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    /* 数组边界 */
    TEST("edge: trailing comma in array");
    v = json_parse("[1,]", &err);
    if (!v) { PASS(); } else { FAIL("should fail"); json_free(v); }
    
    TEST("edge: double comma in array");
    v = json_parse("[1,,2]", &err);
    if (!v) { PASS(); } else { FAIL("should fail"); json_free(v); }
    
    /* 对象边界 */
    TEST("edge: empty key");
    v = json_parse("{\"\":1}", &err);
    if (v && json_object_get(v, "") && json_number_value(json_object_get(v, "")) == 1.0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    TEST("edge: trailing comma in object");
    v = json_parse("{\"a\":1,}", &err);
    if (!v) { PASS(); } else { FAIL("should fail"); json_free(v); }
    
    /* 注释边界 */
    TEST("edge: unterminated block comment");
    v = json_parse("/* unterminated", &err);
    if (!v) { PASS(); } else { FAIL("should fail"); json_free(v); }
    
    TEST("edge: comment in string preserved");
    v = json_parse("\"/* not comment */\"", &err);
    if (v && strcmp(json_string_value(v), "/* not comment */") == 0) {
        PASS();
    } else {
        FAIL(err.message);
    }
    json_free(v);
    
    /* 路径边界 */
    TEST("edge: path trailing dot");
    v = json_parse("{\"a\":{\"b\":1}}", &err);
    if (v && json_get(v, "a.b.") == NULL) {
        PASS();
    } else {
        FAIL("should return NULL");
    }
    json_free(v);
    
    TEST("edge: path leading dot");
    v = json_parse("{\"a\":1}", &err);
    if (v && json_get(v, ".a") == NULL) {
        PASS();
    } else {
        FAIL("should return NULL");
    }
    json_free(v);
    
    TEST("edge: empty path returns root");
    v = json_parse("{\"a\":1}", &err);
    if (v && json_get(v, "") == v) {
        PASS();
    } else {
        FAIL("should return root");
    }
    json_free(v);
    
    /* API 边界 */
    TEST("edge: json_free(NULL)");
    json_free(NULL);
    PASS();
    
    TEST("edge: json_get(NULL, path)");
    if (json_get(NULL, "a") == NULL) { PASS(); } else { FAIL("should be NULL"); }
    
    TEST("edge: array out of bounds");
    v = json_parse("[1,2]", &err);
    if (v && json_array_get(v, 100) == NULL) {
        PASS();
    } else {
        FAIL("should be NULL");
    }
    json_free(v);
}

int main(void)
{
    printf("\n=== JSON Parser Tests ===\n\n");
    
    test_null();
    test_bool();
    test_number();
    test_string();
    test_array();
    test_object();
    test_path_access();
    test_comments();
    test_errors();
    test_complex();
    test_edge_cases();
    
    printf("\n=== Results: %d/%d passed ===\n\n", tests_passed, tests_run);
    
    return tests_passed == tests_run ? 0 : 1;
}
