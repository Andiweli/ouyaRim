/* engine/platform/file_list.c: what is in one folder. */
#include "platform/file_list.h"

#include <stdio.h>

static int fails;
#define CHECK(x) ((x) ? (void)0 : (void)(fails++, printf("file_list_test.c:%d: %s\n", __LINE__, #x)))

int main(void) {
    u32 i = 99;
    CHECK(osk_file_list_find("ux0:data/opensk/a.txt", &i) == OSK_FILE_LIST_ASK); /* no list */
    CHECK(!osk_file_list_new("ux0:data/opensk"));
    CHECK(!osk_file_list_new(""));
    CHECK(osk_file_list_new("ux0:data/opensk/"));
    CHECK(osk_file_list_add("meshes.osk") && osk_file_list_add("Log.TXT") && osk_file_list_add("saves"));

    CHECK(osk_file_list_find("ux0:data/opensk/meshes.osk", &i) == OSK_FILE_LIST_THERE && i == 0);
    CHECK(osk_file_list_find("ux0:data/opensk/log.txt", &i) == OSK_FILE_LIST_THERE && i == 1);
    CHECK(osk_file_list_find("ux0:/data//opensk/LOG.txt", &i) == OSK_FILE_LIST_THERE && i == 1); /* the same path to the system */
    CHECK(osk_file_list_find("UX0:data/OpenSK//saves", &i) == OSK_FILE_LIST_THERE && i == 2);
    CHECK(osk_file_list_find("ux0:data/opensk/mesh", &i) == OSK_FILE_LIST_ABSENT);
    CHECK(osk_file_list_find("ux0:data/opensk/meshes.osk2", &i) == OSK_FILE_LIST_ABSENT);
    CHECK(osk_file_list_find("ux0:data/opensk/jobs.txt", NULL) == OSK_FILE_LIST_ABSENT);

    /* not this folder */
    static const char *const other[] = {"ux0:data/opensk/", "ux0:data/opensk", "ux0:data/opensk/saves/a.oss", "ux0:data/opensk2/a.txt", "ux0:data/a.txt",
                                        "ur0:data/opensk/a.txt", "app0:data/opensk/a.txt", "a.txt", "", "ux0:data/opensk/..", "ux0:data/opensk/.",
                                        "ux0:data/opensk/../opensk/a.txt", "ux0:data/opensk/saves/"};
    for (u32 k = 0; k < OSK_ARRAY_COUNT(other); k++)
        if (osk_file_list_find(other[k], &i) != OSK_FILE_LIST_ASK) fails++, printf("not in the folder: '%s'\n", other[k]);
    CHECK(osk_file_list_find(NULL, &i) == OSK_FILE_LIST_ASK);

    /* what the game writes, makes and removes is the system's to answer */
    osk_file_list_changed("ux0:data/opensk/log.txt");
    osk_file_list_changed("ux0:data/opensk/run_done.txt");
    osk_file_list_changed("ux0:data/opensk/Run_Done.txt");
    osk_file_list_changed("ux0:data/other.txt");
    CHECK(osk_file_list_find("ux0:data/opensk/log.txt", &i) == OSK_FILE_LIST_ASK);
    CHECK(osk_file_list_find("ux0:data/opensk/run_done.txt", &i) == OSK_FILE_LIST_ASK);
    CHECK(osk_file_list_find("ux0:data/opensk/meshes.osk", &i) == OSK_FILE_LIST_THERE && i == 0);
    CHECK(osk_file_list_find("ux0:data/opensk/other.txt", &i) == OSK_FILE_LIST_ABSENT);
    osk_file_list_changed("ux0:data/opensk/saves/");
    osk_file_list_changed("ux0:data/opensk/shots/a.bmp");
    CHECK(osk_file_list_find("ux0:data/opensk/saves", &i) == OSK_FILE_LIST_ASK);
    CHECK(osk_file_list_find("ux0:data/opensk/shots", &i) == OSK_FILE_LIST_ASK);
    for (int k = 0; k < 64; k++) { /* more than it keeps: it knows nothing any more */
        char p[64];
        snprintf(p, sizeof p, "ux0:data/opensk/new%d.txt", k);
        osk_file_list_changed(p);
        CHECK(osk_file_list_find(p, &i) == OSK_FILE_LIST_ASK);
    }
    CHECK(osk_file_list_find("ux0:data/opensk/jobs.txt", &i) == OSK_FILE_LIST_ASK);

    CHECK(osk_file_list_new("ux0:data/opensk/"));
    osk_file_list_changed("ux0:data/opensk/../opensk/a.txt"); /* a path it does not follow */
    CHECK(osk_file_list_find("ux0:data/opensk/jobs.txt", &i) == OSK_FILE_LIST_ASK);

    /* a big folder, and a second list after the first */
    CHECK(osk_file_list_new("ux0:data/opensk/"));
    for (int k = 0; k < 3000; k++) {
        char n[32];
        snprintf(n, sizeof n, "file_%d.osk", k);
        CHECK(osk_file_list_add(n));
    }
    CHECK(osk_file_list_find("ux0:data/opensk/file_2999.osk", &i) == OSK_FILE_LIST_THERE && i == 2999);
    CHECK(osk_file_list_find("ux0:data/opensk/file_3000.osk", &i) == OSK_FILE_LIST_ABSENT);
    CHECK(osk_file_list_find("ux0:data/opensk/run_done.txt", &i) == OSK_FILE_LIST_ABSENT);
    osk_file_list_free();
    CHECK(osk_file_list_find("ux0:data/opensk/file_1.osk", &i) == OSK_FILE_LIST_ASK);
    printf(fails ? "%d failed\n" : "ok\n", fails);
    return fails != 0;
}
