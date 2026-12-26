#include "editions.h"

#include <string.h>

static const NintendogsEditionInfo kEditions[] = {
    {
        EDITION_DACHSHUND, REGION_USA, "ADGE",
        "Nintendogs: Dachshund & Friends (USA)",
        {"Miniature Dachshund", "Golden Retriever", "Beagle", "Pug", "Siberian Husky", "Shih Tzu"}
    },
    {
        EDITION_DACHSHUND, REGION_EUR, "ADGP",
        "Nintendogs: Dachshund & Friends (EUR)",
        {"Miniature Dachshund", "Golden Retriever", "Beagle", "Pug", "Siberian Husky", "Shih Tzu"}
    },
    {
        EDITION_SHIBA, REGION_JPN, "ADGJ",
        "Nintendogs: Shiba & Friends (JPN)",
        {"Shiba Inu", "Shetland Sheepdog", "Toy Poodle", "Welsh Corgi", "Miniature Pinscher", "Miniature Dachshund"}
    },
    {
        EDITION_CHIHUAHUA, REGION_USA, "AD3E",
        "Nintendogs: Chihuahua & Friends (USA)",
        {"Chihuahua", "German Shepherd", "Boxer", "Cavalier King Charles Spaniel", "Yorkshire Terrier", "Shetland Sheepdog"}
    },
    {
        EDITION_CHIHUAHUA, REGION_EUR, "AD3P",
        "Nintendogs: Chihuahua & Friends (EUR)",
        {"Chihuahua", "German Shepherd", "Boxer", "Cavalier King Charles Spaniel", "Yorkshire Terrier", "Shetland Sheepdog"}
    },
    {
        EDITION_CHIHUAHUA, REGION_JPN, "AD3J",
        "Nintendogs: Chihuahua & Friends (JPN)",
        {"Chihuahua", "German Shepherd", "Boxer", "Cavalier King Charles Spaniel", "Yorkshire Terrier", "Beagle"}
    },
    {
        EDITION_LABRADOR, REGION_USA, "AD2E",
        "Nintendogs: Lab & Friends (USA)",
        {"Labrador Retriever", "Miniature Schnauzer", "Toy Poodle", "Welsh Corgi", "Miniature Pinscher", "Shiba Inu"}
    },
    {
        EDITION_LABRADOR, REGION_EUR, "AD2P",
        "Nintendogs: Labrador & Friends (EUR)",
        {"Labrador Retriever", "Miniature Schnauzer", "Toy Poodle", "Welsh Corgi", "Miniature Pinscher", "Shiba Inu"}
    },
    {
        EDITION_LABRADOR, REGION_JPN, "AD2J",
        "Nintendogs: Dachshund & Friends (JPN)",
        {"Miniature Dachshund", "Labrador Retriever", "Miniature Schnauzer", "Pug", "Siberian Husky", "Shih Tzu"}
    },
    {
        EDITION_DALMATIAN, REGION_USA, "AD5E",
        "Nintendogs: Dalmatian & Friends (USA)",
        {"Dalmatian", "Beagle", "Yorkshire Terrier", "German Shepherd", "Boxer", "Golden Retriever"}
    },
    {
        EDITION_DALMATIAN, REGION_EUR, "AD5P",
        "Nintendogs: Dalmatian & Friends (EUR)",
        {"Dalmatian", "Beagle", "Yorkshire Terrier", "German Shepherd", "Boxer", "Golden Retriever"}
    },
    {
        EDITION_BEST_FRIENDS, REGION_USA, "AD6E",
        "Nintendogs: Best Friends (USA)",
        {"Labrador Retriever", "Golden Retriever", "German Shepherd", "Beagle", "Yorkshire Terrier", "Miniature Dachshund"}
    },
};

bool nds_detect_edition_by_code(const char game_code[4], NintendogsEditionInfo *out) {
    if (!game_code || !out) return false;
    size_t count = sizeof(kEditions) / sizeof(kEditions[0]);
    for (size_t i = 0; i < count; ++i) {
        if (memcmp(game_code, kEditions[i].game_code, 4) == 0) {
            *out = kEditions[i];
            return true;
        }
    }
    return false;
}

bool nds_detect_edition(const NdsRomHeader *hdr, NintendogsEditionInfo *out) {
    if (!hdr || !out) return false;
    return nds_detect_edition_by_code(hdr->game_code, out);
}
