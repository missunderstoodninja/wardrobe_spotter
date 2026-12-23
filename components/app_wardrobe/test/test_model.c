// SPDX-License-Identifier: Apache-2.0
/* Host checks for the reply parser, session list and request framing.
 * `test_model request FILE.jpg.b64 MODEL` prints a request body;
 * `test_model reply STATUS` parses a reply from stdin. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wardrobe_model.h"

static char buffer[1 << 20];

static void read_all(FILE *f)
{
    buffer[fread(buffer, 1, sizeof(buffer) - 1, f)] = '\0';
}

int main(int argc, char **argv)
{
    static wardrobe_scan_t scan;
    static wardrobe_session_t session;
    if (argc == 4 && !strcmp(argv[1], "request")) {
        char part[2048];
        FILE *f = fopen(argv[2], "r");
        assert(f);
        read_all(f);
        assert(wardrobe_request_prefix(part, sizeof(part), argv[3]));
        printf("%s%s", part, buffer);
        assert(wardrobe_request_suffix(part, sizeof(part)));
        fputs(part, stdout);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "reply")) {
        read_all(stdin);
        wardrobe_parse_reply(atoi(argv[2]), buffer, &scan);
        printf("error=%d count=%zu\n", scan.error, scan.count);
        for (size_t i = 0; i < scan.count; ++i) {
            printf("%s: %s\n", wardrobe_category_name(scan.items[i].category), scan.items[i].colour);
        }
        return scan.error != WARDROBE_OK;
    }
    wardrobe_parse_reply(200, "{\"choices\":[{\"message\":{\"content\":\"```json\\n{\\\"items\\\":["
                         "{\\\"category\\\":\\\"hat\\\",\\\"colour\\\":\\\"red\\\"},"
                         "{\\\"category\\\":\\\"cape\\\",\\\"colour\\\":\\\"\\\"}]}\\n```\"}}]}", &scan);
    assert(scan.error == WARDROBE_OK && scan.count == 2);
    assert(scan.items[0].category == WARDROBE_HAT && !strcmp(scan.items[0].colour, "red"));
    assert(scan.items[1].category == WARDROBE_OTHER && !strcmp(scan.items[1].colour, "unknown"));
    assert(wardrobe_session_add(&session, &scan) == 2);
    size_t counts[WARDROBE_CATEGORY_COUNT];
    wardrobe_session_counts(&session, counts);
    assert(counts[WARDROBE_HAT] == 1 && counts[WARDROBE_OTHER] == 1);
    while (session.count < WARDROBE_SESSION_MAX - 1) {
        session.items[session.count++] = scan.items[0];
    }
    assert(wardrobe_session_add(&session, &scan) == 1);
    wardrobe_session_clear(&session);
    assert(session.count == 0);
    const struct {
        int status;
        const char *body;
        wardrobe_error_t error;
    } cases[] = {
        {401, "", WARDROBE_ERR_AUTH}, {402, "", WARDROBE_ERR_CREDIT},
        {429, "", WARDROBE_ERR_RATE}, {500, "", WARDROBE_ERR_API},
        {200, "{\"error\":{}}", WARDROBE_ERR_API}, {200, "not json", WARDROBE_ERR_REPLY},
        {200, "{\"choices\":[]}", WARDROBE_ERR_REPLY},
        {200, "{\"choices\":[{\"message\":{\"content\":\"{\\\"items\\\":3}\"}}]}", WARDROBE_ERR_REPLY},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        wardrobe_parse_reply(cases[i].status, cases[i].body, &scan);
        assert(scan.error == cases[i].error && scan.count == 0);
    }
    char small[8];
    assert(!wardrobe_request_prefix(small, sizeof(small), "m"));
    assert(!wardrobe_request_prefix(buffer, sizeof(buffer), "a\"b"));
    puts("model tests: OK");
    return 0;
}
