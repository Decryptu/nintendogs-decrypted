#include "breed_catalog.h"

static const BreedCatalogEntry kBreedCatalog[NINTENDOGS_TOTAL_BREEDS] = {
    /* 0..5: Dachshund & Friends (ADGE) starter breeds */
    { 0, "Miniature Dachshund",         "/DogArc/Mdf_a.narc"},
    { 1, "Golden Retriever",            "/DogArc/Gld_a.narc"},
    { 2, "Beagle",                      "/DogArc/Bgl_a.narc"},
    { 3, "Pug",                         "/DogArc/Pug_a.narc"},
    { 4, "Siberian Husky",              "/DogArc/Hsk_a.narc"},
    { 5, "Shih Tzu",                    "/DogArc/Siz_a.narc"},
    /* 6..19: Unlockable breeds (TP milestones / Archipelago Breed Unlock items) */
    { 6, "Chihuahua",                   "/DogArc/Chi_a.narc"},
    { 7, "German Shepherd",             "/DogArc/Gsp_a.narc"},
    { 8, "Boxer",                       "/DogArc/Box_a.narc"},
    { 9, "Cavalier King Charles",       "/DogArc/Kcs_a.narc"},
    {10, "Yorkshire Terrier",           "/DogArc/Yok_a.narc"},
    {11, "Shetland Sheepdog",           "/DogArc/Sty_a.narc"},
    {12, "Labrador Retriever",          "/DogArc/Lab_a.narc"},
    {13, "Miniature Schnauzer",         "/DogArc/Mns_a.narc"},
    {14, "Toy Poodle",                  "/DogArc/Pdl_a.narc"},
    {15, "Pembroke Welsh Corgi",        "/DogArc/Wcp_a.narc"},
    {16, "Miniature Pinscher",          "/DogArc/Mnp_a.narc"},
    {17, "Shiba Inu",                   "/DogArc/Sib_a.narc"},
    {18, "Dalmatian",                   "/DogArc/Dal_a.narc"},
    {19, "Jack Russell Terrier",        "/DogArc/Jrt_a.narc"},
};

const BreedCatalogEntry *breed_catalog_get(uint8_t breed_id) {
    if (breed_id >= NINTENDOGS_TOTAL_BREEDS) return &kBreedCatalog[0];
    return &kBreedCatalog[breed_id];
}

const char *breed_catalog_name(uint8_t breed_id) {
    return breed_catalog_get(breed_id)->name;
}

const char *breed_catalog_arc_path(uint8_t breed_id) {
    return breed_catalog_get(breed_id)->dog_arc_path;
}
