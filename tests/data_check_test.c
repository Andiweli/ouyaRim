/* engine/app/data_check.c: files of another version, or not all of them, are told apart from a good set. */
#include "app/data_check.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(x) ((x) ? (void)0 : (void)(fails++, printf("data_check_test.c:%d: %s\n", __LINE__, #x)))

static void put(const char *name, const char *text) {
    FILE *f = fopen(name, "wb");
    if (f) fputs(text, f), fclose(f);
}
/* a manifest at the formats of this version, but `stage` moved by `by`; one file of `size` bytes */
static void manifest(const char *stage, int by, int size, int complete) {
    FILE *f = fopen("data_check_dir_opensk_manifest.txt", "wb");
    if (!f) return;
    fprintf(f, "# test\ncomplete %s\n", complete ? "yes" : "no");
    for (const OskDataFormat *d = osk_data_formats; d->stage; d++)
        if (strcmp(d->stage, stage) || by != -99) fprintf(f, "format %s %d\n", d->stage, d->format + (strcmp(d->stage, stage) ? 0 : by));
    fprintf(f, "file data_check_a.osk %d\n", size);
    fprintf(f, "extra not_there.mp4 7\n"); /* what the game runs without is not asked for */
    fclose(f);
}
int main(void) {
    char msg[320];
    const char *root = "data_check_dir_"; /* a prefix, as "ux0:data/opensk/" is */
    remove("data_check_dir_opensk_manifest.txt");
    put("data_check_dir_data_check_a.osk", "12345");
    CHECK(!osk_data_check(root, msg, sizeof msg) && strstr(msg, "older version"));
    manifest("", 0, 5, 1);
    CHECK(osk_data_check(root, msg, sizeof msg) && !msg[0]);
    manifest("meshes", -2, 5, 1); /* (a part without older files that still do) */
    CHECK(!osk_data_check(root, msg, sizeof msg) && strstr(msg, "older version"));
    manifest("ui", -99, 5, 1); /* 1.0's list has no formats */
    CHECK(!osk_data_check(root, msg, sizeof msg) && strstr(msg, "older version"));
    manifest("ui", 1, 5, 1);
    CHECK(!osk_data_check(root, msg, sizeof msg) && strstr(msg, "newer version"));
    for (const OskDataFormat *d = osk_data_formats; d->stage; d++) { /* the older files a part says still do pass, the ones before them do not */
        if (!d->since) continue;
        manifest(d->stage, d->since - d->format, 5, 1);
        CHECK(osk_data_check(root, msg, sizeof msg) && !msg[0]);
        manifest(d->stage, d->since - d->format - 1, 5, 1);
        CHECK(!osk_data_check(root, msg, sizeof msg) && strstr(msg, "older version"));
    }
    manifest("", 0, 6, 1);
    CHECK(!osk_data_check(root, msg, sizeof msg) && strstr(msg, "data_check_a.osk"));
    manifest("", 0, 5, 0);
    CHECK(!osk_data_check(root, msg, sizeof msg) && strstr(msg, "not finished"));
    remove("data_check_dir_opensk_manifest.txt"), remove("data_check_dir_data_check_a.osk");
    printf("data_check: %d failures\n", fails);
    return fails != 0;
}
