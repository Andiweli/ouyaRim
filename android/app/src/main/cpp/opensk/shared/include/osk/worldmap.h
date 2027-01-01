/* worldmap.osk (osk-worldmap, optional): what the map screen draws besides the distant land (engine/world/world_map.c).
 * Meshes and textures under the path keys below. CONTRACT FILE. */
#ifndef OSK_WORLDMAP_H
#define OSK_WORLDMAP_H

/* The one level of terrain and of mountains the original locks its map to ([MapMenu] uLockedTerrainLOD, ~ObjectMapLOD) */
#define OSK_MAP_TERRAIN_LEVEL 32
#define OSK_MAP_OBJECT_LEVEL 16

#define OSK_MAP_LAND "worldmap/land.%d.%d" /* printf: cell x, y of a terrain block's south-west corner */
#define OSK_MAP_CLOUDS "worldmap/clouds"
#define OSK_MAP_HEIGHT "worldmap/height.dds"
/* A map that is not Tamriel's (Solstheim): the same names under its worldspace's form id */
#define OSK_MAP_OTHER_LAND "worldmap/%08x/land.%d.%d"
#define OSK_MAP_OTHER_CLOUDS "worldmap/%08x/clouds"

#define OSK_MAP_HEIGHT_SIZE 256u
#define OSK_MAP_HEIGHT_SPAN 524288.f
#define OSK_MAP_HEIGHT_MIN (-16000.f)
#define OSK_MAP_HEIGHT_RANGE 58000.f

#endif
