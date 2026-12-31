#ifndef ASSET_LOAD_H
#define ASSET_LOAD_H

/* Byte offsets from the directory itself; offsets[count] is the archive size. */
typedef struct ArchiveDirectory {
    int count;
    int offsets[0];
} ArchiveDirectory;

int ReadCdFileSync(int fileId, void *dest);
void LoadCharacterFile(int resourceId, void *dest);
#ifdef TARGET_PC
/* Set around a load on the character select screen: a fighter outside its cache is read without stopping the music. */
extern int gCharacterFilesAtOnce;
#endif
void LoadWeaponFile(int weaponIndex, void *dest);
void LoadStageFile(int stageIndex, void *dest);
void LoadCommonEffectFile(void *dest);
void PreloadSlashEnemyGroup(int *dest);

/* Rows of gResourceGroupIds that LoadResourceGroup is given. */
#define RESOURCE_GROUP_SLASH_ENEMIES     2 /* characters 19..22 */
#define RESOURCE_GROUP_SELECT_VS_MAIN    3 /* characters 0, 1, 2, 4, 5 */
#define RESOURCE_GROUP_SELECT_VS_AUX     4 /* character 3 */
#define RESOURCE_GROUP_SELECT_STORY_MAIN 5 /* characters 6, 7, 8, 10, 11 */
#define RESOURCE_GROUP_SELECT_STORY_AUX  6 /* character 9 */

void ClearCachedResources(void);
int *LoadResourceGroup(int group, int *dest);
int FindCachedResourceIndex(int resourceId);
const void *GetCachedResourceBase(int resourceId);
unsigned int GetCachedResourceSize(int resourceId);

#endif
