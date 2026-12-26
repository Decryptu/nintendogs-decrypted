#ifndef NINTENDOGS_GAME_BREED_CATALOG_H
#define NINTENDOGS_GAME_BREED_CATALOG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NINTENDOGS_TOTAL_BREEDS 20

typedef struct BreedCatalogEntry {
    uint8_t breed_id;
    const char *name;
    const char *dog_arc_path; /* Retail NitroFS path inside /DogArc/ */
} BreedCatalogEntry;

const BreedCatalogEntry *breed_catalog_get(uint8_t breed_id);
const char *breed_catalog_name(uint8_t breed_id);
const char *breed_catalog_arc_path(uint8_t breed_id);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_BREED_CATALOG_H */
