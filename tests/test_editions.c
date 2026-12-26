#include "editions.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL: %s (line %d)\n", #cond, __LINE__);            \
            exit(1);                                                             \
        }                                                                        \
    } while (0)

int main(void) {
    NintendogsEditionInfo info;

    CHECK(nds_detect_edition_by_code("ADGE", &info));
    CHECK(info.id == EDITION_DACHSHUND && info.region == REGION_USA);
    CHECK(strcmp(info.starter_breeds[0], "Miniature Dachshund") == 0);

    CHECK(nds_detect_edition_by_code("AD3E", &info));
    CHECK(info.id == EDITION_CHIHUAHUA);

    CHECK(nds_detect_edition_by_code("AD2P", &info));
    CHECK(info.id == EDITION_LABRADOR && info.region == REGION_EUR);

    CHECK(nds_detect_edition_by_code("ADGJ", &info));
    CHECK(info.id == EDITION_SHIBA && info.region == REGION_JPN);

    CHECK(nds_detect_edition_by_code("AD5E", &info));
    CHECK(info.id == EDITION_DALMATIAN);

    CHECK(nds_detect_edition_by_code("AD6E", &info));
    CHECK(info.id == EDITION_BEST_FRIENDS);

    CHECK(!nds_detect_edition_by_code("XXXX", &info));

    printf("test_editions: all checks passed\n");
    return 0;
}
