/* Character select: the character, weapon and stage phases, the three showcase figures driven by
 * pose scripts, the scripted camera and the weapon models. */
#include <sys/types.h>
#include <libgte.h>
#include <libetc.h>
#include <libgpu.h>
#include "scene_node.h"
#include "light.h"
#include "screen_fade.h"
#include "camera.h"
#include "menu_animation.h"
#include "pose_stream.h"
#include "scene.h"
#include "angle.h"
#include "fighter_skeleton.h"
#include "asset_load.h"
#include "fighter.h"
#include "model_arena.h"
#include "packet_build.h"
#include "fighter_cloth.h"
#include "billboard.h"
#include "fighter_pose.h"
#include "weapon_id.h"
#include "stage_callbacks.h"
#include "select_ui.h"
#include "select_scene.h"
#include "menu_ui.h"
#include "menu_state.h"
#include "main.h"
#include "model_table.h"
#include "tim.h"
#include "stage_id.h"
#include "globals.h"
#include "render.h"
#include "rot_matrix.h"
#include "fog.h"
#ifdef TARGET_PC
#include "combat_state.h"
#include "pc_art.h"
#include "pc_hill.h"
#include "pc_rules.h"
#include <string.h>
#endif

typedef enum SelectPhase {
    SELECT_PHASE_CHARACTER = 0,
    SELECT_PHASE_WEAPON = 1,
    SELECT_PHASE_CONFIRMED = 2,
    SELECT_PHASE_STAGE = 3
} SelectPhase;

typedef enum SelectSoundId {
    SELECT_SOUND_CURSOR = 0,
    SELECT_SOUND_WEAPON_CURSOR = 1,
    SELECT_SOUND_CONFIRM = 2,
    SELECT_SOUND_WEAPON_CONFIRM = 3
} SelectSoundId;

typedef enum MenuAnimBranchCond {
    MENU_ANIM_COND_P1_WEAPON_UNCONFIRMED = 0,
    MENU_ANIM_COND_P2_IS_KATZE = 1
} MenuAnimBranchCond;

#define CD_FILE_SELECT_TIMS        0x53
#define CD_FILE_SELECT_SCENE_DATA  0x54

/* The offset tables at the start of the two select archives (files 0x53 and 0x54). */
typedef struct SelectTimArchiveHeader {
    int sectionCount;
    int katzeTimOffset;
    int uiTimOffsets[3];
} SelectTimArchiveHeader;

typedef struct SelectSceneArchiveHeader {
    int sectionCount;
    int poseStreamOffset;
    int cameraTrackOffset;  /* one 12-byte key per frame */
    int weaponModelsOffset;
    int handModelsOffset;
    int endOffset;
} SelectSceneArchiveHeader;

typedef struct SelectCamSegment {
    short firstKey;
    short length; /* frames */
} SelectCamSegment;

#define SELECT_AUX_PART_COUNT      20
#define SELECT_MAIN_BUFFER_LIMIT   0xAF000
#define SELECT_AUX_BUFFER_LIMIT    0x32000

#define SELECT_WEAPON_MODEL_SLOT   0x10
#define SELECT_HAND_MODEL_SLOT     0x11
#define SELECT_HOST_MODEL_SLOT     0x12
#define SELECT_HOST_SHADOW_SLOT    0x13
#define SELECT_LIGHTING_SCENE      0x1A /* the lighting presets after the 26 stages' */
#define SELECT_SLOT_KATZE          6
#define SELECT_WEAPON_SLOT_COUNT   8
#define SELECT_WEAPON_SLOT_KATZE   8    /* the gun */
#define SELECT_STAGE_CONFIRM_FRAMES 30
#define SELECT_WEAPON_FROM_HOST    0x01
#define SELECT_WEAPON_IN_HAND      0x02
#define SELECT_WEAPON_ATTACHED     (SELECT_WEAPON_FROM_HOST | SELECT_WEAPON_IN_HAND)

/* Bytecode offsets in gSelectP1Script and gSelectP2Script tested by UpdateCharacterSelectMenu. */
typedef enum SelectPlayerStep {
    SELECT_PLAYER_STEP_WAIT_CHAR = 1,
    SELECT_P1_STEP_CHAR_CONFIRMED = 3,
    SELECT_PLAYER_STEP_WAIT_WEAPON = 4,
    SELECT_P1_STEP_AFTER_WEAPON = 6,
    SELECT_P2_STEP_WAIT_HOST = 7,
    SELECT_P1_STEP_WAIT_HOST = 10
} SelectPlayerStep;

/* Bytecode offsets in gSelectHostScript tested by UpdateCharacterSelectMenu. */
typedef enum SelectHostStep {
    SELECT_HOST_STEP_WAIT_P1_WEAPON = 9,
    SELECT_HOST_STEP_HALT_1P = 14,
    SELECT_HOST_STEP_WAIT_P2_WEAPON = 18,
    SELECT_HOST_STEP_HALT_2P = 21
} SelectHostStep;

/* Indices into gMenuAnimClips tested by UpdateCharacterSelectMenu for camera and weapon handoff cues. */
typedef enum SelectAnimClip {
    SELECT_CLIP_HOST_PRESENT_P1 = 2,
    SELECT_CLIP_HOST_HOLD_P1_WEAPON = 3,
    SELECT_CLIP_HOST_1P_OUTRO = 5,
    SELECT_CLIP_HOST_PRESENT_P2 = 7,
    SELECT_CLIP_HOST_HOLD_P2_WEAPON = 8,
    SELECT_CLIP_HOST_2P_OUTRO = 10,
    SELECT_CLIP_P2_TAKE_WEAPON = 37,
    SELECT_CLIP_P1_TAKE_WEAPON = 38
} SelectAnimClip;

static int gSelectGameMode;
static int gSelectPhase;
static unsigned long *gSelectPoseStream;
static unsigned char gSelectUnused[4]; /* 4 bytes; nothing reads or writes them */
static int gSelectUnreadFlag; /* written, never read */
static int gSelectCostumeBank;
static int gSelectTwoPlayer;
static int gSelectInitCount;
static int gSelectWeaponSlotP1;
static int gSelectWeaponSlotP2;
static int gSelectWeaponAttach[2];
static struct SceneNode *gSelectFighterParts[2];
static struct SceneNode *gSelectAuxParts;
static struct SceneNode *gSelectAuxShadows;
static MATRIX **gSelectAuxMatrixTable;
static int gSelectStageIndex;
static int gSelectStageSubState;
static int gSelectStageConfirmTimer;
static SelectCameraKey *gSelectCameraTrack;
static SelectCamSegment *gSelectCamSegment;
typedef enum SelectCamPhase {
    SELECT_CAM_CHAR_SELECT = 0,
    SELECT_CAM_P1_WEAPON,
    SELECT_CAM_TO_P2_WEAPON,
    SELECT_CAM_P2_WEAPON,
    SELECT_CAM_2P_OUTRO_WAIT,
    SELECT_CAM_2P_FADE_OUT,
    SELECT_CAM_1P_OUTRO_WAIT,
    SELECT_CAM_1P_FADE_OUT
} SelectCamPhase;

static short gSelectCamSegmentFrame[2]; /* only [0] is used */
static short gSelectCamPhase[2];        /* only [0] is used */
static unsigned short *gSelectKatzeTimGroup;
static int gSelectCharIndex[MENU_ANIM_SLOT_COUNT];
static struct SceneNode gSelectWeaponNodes[2];
static struct SceneNode gSelectWeaponShadows[2];
static int gDefaultSelection[2][2]; /* only [0] is used */
static struct MenuAnimState gSelectAnimations[MENU_ANIM_SLOT_COUNT];

#ifdef TARGET_PC
extern short gSelectSlotToCharacter[];

/* -- the opposite costumes (PC_COSTUMES) --------------------------------------------------------------- */

/* Each side's characters toggled to the costume the screen doesn't start with. */
static int sOtherCostume[2][PLAYABLE_CHARACTER_COUNT];
static int sLastToggler[PLAYABLE_CHARACTER_COUNT]; /* the side whose costume a shared portrait shows */

static int WearsOtherCostume(int side, int characterId)
{
    return PC_COSTUMES && (unsigned int)side < 2 && (unsigned int)characterId < PLAYABLE_CHARACTER_COUNT &&
           sOtherCostume[side][characterId];
}

int SelectFighterModelId(int side, int characterId, int costumeBank)
{
    if ((unsigned int)characterId >= PLAYABLE_CHARACTER_COUNT && PC_BOSSES) {
        return characterId;
    }
    return characterId + (costumeBank ^ WearsOtherCostume(side, characterId)) * PLAYABLE_CHARACTER_COUNT;
}

/* -- the bosses on VS's select screen (PC_BOSSES) ------------------------------------------------------- */

#define SELECT_ROW_SLOTS        6
#define SELECT_SLOT_BOSS_LAST   11 /* Katze and the five bosses are the second row */
#define FIRST_BOSS_ID           12
#define BOSS_COUNT              6
#define SELECT_HAS_BOSSES (PC_BOSSES && gSelectGameMode == SELECT_MODE_VS_KATZE)

typedef struct BossSelectInfo {
    short weaponMesh; /* its own model's: the weapon with the hand that holds it */
    short rightHand;  /* an open hand for it to show before it is chosen; SCENE_MESH_NONE, the archive's other one */
    short leftHand;
    short clipSet;    /* the playable character whose showcase poses it takes */
} BossSelectInfo;

static const BossSelectInfo sBosses[BOSS_COUNT] = {
    { 16, 10, 10, 5 },             /* 12 Kindachi */
    { 12, 11, 11, 4 },             /* 13 Hongou */
    { 15, 14, 14, 2 },             /* 14 Katze */
    { 4, 3, 3, 0 },                /* 15 Hanzaki */
    { 9, SCENE_MESH_NONE, 8, 4 },  /* 16 Sazanka */
    { 5, SCENE_MESH_NONE, 4, 0 },  /* 17 Tsubame */
};

/* A side's boss, or NULL when it is on a playable character. */
static const BossSelectInfo *SelectedBoss(int side)
{
    int slot = gSelectCharIndex[side];

    if (!SELECT_HAS_BOSSES || slot < SELECT_ROW_SLOTS || slot > SELECT_SLOT_BOSS_LAST) {
        return NULL;
    }
    return &sBosses[gSelectSlotToCharacter[slot] - FIRST_BOSS_ID];
}

static int BossMeshLoaded(int side, int mesh)
{
    int modelSlot = side + MODEL_SLOT_P1_FIGHTER;

    return gModelTables[modelSlot] != 0 && (unsigned int)mesh < (unsigned int)gModelTableCounts[modelSlot] &&
           gModelTables[modelSlot][mesh] != 0;
}

/* The boss's icons, which the disc doesn't have: a plain figure on the boss's colour, and a blank plate. 4-bit
 * pixels, four to a word; colour 0 is transparent. An art pack's (pc_art.h) are shown instead when there is one. */
static unsigned short sBossPortraits[BOSS_COUNT][21 * 28];
static unsigned short sBossBadges[BOSS_COUNT][10 * 32];
static unsigned short sBossPortraitsLarge[BOSS_COUNT][21 * 46]; /* CHAR_SELECT_LAYOUT_MODE2's */
static unsigned short sBossBadgesLarge[BOSS_COUNT][10 * 54];
static unsigned short sBossPortraitCluts[BOSS_COUNT][16];
static unsigned short sBossBadgeCluts[BOSS_COUNT][16];

/* What the icons and the bosses' own colours are drawn over in video memory, as the disc's pictures left it: the
 * weapon cards, the stage names' and the arena screen's border. */
static unsigned short sUnderBossIcons[128 * 146];
static unsigned short sUnderBossCluts[16 * 12];
static unsigned short sUnderBossColours[64 * 2];

static void MoveImage16(int x, int y, int w, int h, unsigned short *pixels, int store)
{
    RECT rect;

    rect.x = (short)x;
    rect.y = (short)y;
    rect.w = (short)w;
    rect.h = (short)h;
    if (store) {
        StoreImage(&rect, (u_long *)pixels);
    } else {
        LoadImage(&rect, (u_long *)pixels);
    }
}

static void DrawBossIcon(unsigned short *pixels, int words, int height, int plate)
{
    int width = words * 4;
    int x;
    int y;

    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            int shade = plate ? 7 : 5 + 4 * y / height;
            if (plate) {
                if (x < 2 || y < 2 || x >= width - 2 || y >= height - 2) {
                    shade = 13;
                }
            } else {
                /* a head and shoulders, in hundredths of the icon */
                int dx = (x * 2 + 1 - width) * 50 / width;
                int head = y * 100 / height - 38;
                int body = y * 100 / height - 105;
                if (dx * dx * 6 + head * head < 26 * 26 || dx * dx * 3 + body * body < 42 * 42) {
                    shade = 14;
                }
            }
            if ((x & 3) == 0) {
                pixels[y * words + x / 4] = 0;
            }
            pixels[y * words + x / 4] |= shade << ((x & 3) * 4);
        }
    }
}

static void PrepareBossIcons(void)
{
    static const unsigned char tints[BOSS_COUNT][3] = {
        { 30, 26, 10 }, { 30, 12, 14 }, { 16, 24, 31 }, { 20, 24, 16 }, { 10, 14, 31 }, { 31, 18, 6 },
    };
    int i;
    int shade;

    MoveImage16(704, 256, 128, 146, sUnderBossIcons, 1);
    MoveImage16(1008, 348, 16, 12, sUnderBossCluts, 1);
    MoveImage16(960, 200, 64, 2, sUnderBossColours, 1);
    for (i = 0; i < BOSS_COUNT; i++) {
        DrawBossIcon(sBossPortraits[i], 21, 28, 0);
        DrawBossIcon(sBossBadges[i], 10, 32, 1);
        DrawBossIcon(sBossPortraitsLarge[i], 21, 46, 0);
        DrawBossIcon(sBossBadgesLarge[i], 10, 54, 1);
        sBossPortraitCluts[i][0] = sBossBadgeCluts[i][0] = 0;
        for (shade = 1; shade < 16; shade++) {
            int light = 16 - shade;
            sBossPortraitCluts[i][shade] = sBossBadgeCluts[i][shade] =
                (tints[i][0] * light / 15) | (tints[i][1] * light / 15) << 5 | (tints[i][2] * light / 15) << 10 | 0x8000;
        }
    }
}

/* The art pack's picture when the player has it, else the one drawn here. */
static unsigned short *BossArt(const char *name, unsigned short *drawn, int words, int i)
{
    const unsigned short *art = PcArt(name, BOSS_COUNT * words * 2);

    return (unsigned short *)(art ? art : drawn) + i * words;
}

static void UploadBossIcons(void)
{
    int i;

    for (i = 0; i < BOSS_COUNT; i++) {
        int column = (i % 3) * 21;
        MoveImage16(704 + column, 256 + (i / 3) * 28, 21, 28, BossArt("boss_portraits", sBossPortraits[0], 21 * 28, i), 0);
        MoveImage16(704 + i * 10, 312, 10, 32, BossArt("boss_badges", sBossBadges[0], 10 * 32, i), 0);
        MoveImage16(768 + column, 256 + (i / 3) * 46, 21, 46,
                    BossArt("boss_portraits_large", sBossPortraitsLarge[0], 21 * 46, i), 0);
        MoveImage16(768 + i * 10, 348, 10, 54, BossArt("boss_badges_large", sBossBadgesLarge[0], 10 * 54, i), 0);
        MoveImage16(1008, 348 + i, 16, 1, BossArt("boss_portrait_cluts", sBossPortraitCluts[0], 16, i), 0);
        MoveImage16(1008, 354 + i, 16, 1, BossArt("boss_badge_cluts", sBossBadgeCluts[0], 16, i), 0);
    }
    DrawSync(0);
}

/* The characters are chosen: the weapon cards and the arena screen's border back where the icons were. */
static void TakeBossIconsAway(void)
{
    MoveImage16(704, 256, 128, 146, sUnderBossIcons, 0);
    MoveImage16(1008, 348, 16, 12, sUnderBossCluts, 0);
    DrawSync(0);
}

/* -- the custom portraits (g_customPortraits) ------------------------------------------------------------ */

/* An art pack's portraits and name plates over the disc's, whose places and colours they take. A portrait follows
 * the costume: the story costume's is the pack's, the VS costume's the disc's (kept here from its upload). Shown,
 * never part of the simulation: two players online may see different ones. */
static unsigned short sDiscPortraits[6][21 * 46];
static unsigned short sDiscPortraitCluts[6][16];
static unsigned short sDiscBadges[6][10 * 54];
static unsigned short sDiscBadgeCluts[6][16];
static int sPortraitsShown; /* what is up, as ShowPortraits' bits below; -1, not looked at since the disc's upload */

static void ShowPortraits(void)
{
    const unsigned short *portraits = PcArt("portraits", sizeof(sDiscPortraits));
    const unsigned short *portraitCluts = PcArt("portrait_cluts", sizeof(sDiscPortraitCluts));
    const unsigned short *badges = PcArt("badges", sizeof(sDiscBadges));
    const unsigned short *badgeCluts = PcArt("badge_cluts", sizeof(sDiscBadgeCluts));
    int store;
    int show = 0;
    int i;

    if (portraits == NULL || portraitCluts == NULL || badges == NULL || badgeCluts == NULL) {
        return;
    }
    if (g_customPortraits) {
        show = 0x40; /* the plates */
        for (i = 0; i < 6; i++) {
            int characterId = gSelectSlotToCharacter[i];
            show |= (gSelectCostumeBank ^ WearsOtherCostume(sLastToggler[characterId], characterId)) << i;
        }
    }
    if (show == sPortraitsShown) {
        return;
    }
    for (store = sPortraitsShown < 0; store >= 0; store--) {
        for (i = 0; i < 6; i++) {
            int custom = !store && (show >> i & 1);
            int plate = !store && show != 0;
            MoveImage16(896 + (i % 3) * 21, 256 + (i / 3) * 46, 21, 46,
                        custom ? (unsigned short *)portraits + i * (21 * 46) : sDiscPortraits[i], store);
            MoveImage16(1008, 128 + i, 16, 1, custom ? (unsigned short *)portraitCluts + i * 16 : sDiscPortraitCluts[i],
                        store);
            MoveImage16(896 + i * 10, 348, 10, 54, plate ? (unsigned short *)badges + i * (10 * 54) : sDiscBadges[i],
                        store);
            MoveImage16(1008, 134 + i, 16, 1, plate ? (unsigned short *)badgeCluts + i * 16 : sDiscBadgeCluts[i], store);
        }
    }
    DrawSync(0);
    sPortraitsShown = show;
}
#endif

char *InitCharacterSelectScene(int costumeLayout, int selectMode, char *mainCursor, struct SceneNode *workBuffer)
{
    char *mainBase;
    char *auxCursor;
    char *auxBase;
    int *weaponModels;
    int *handModels;
    int auxUsedBytes;
    int remainingBytes;
    int firstTimOffset;
    int twoPlayerMode;
    int defaultCharacterSlot;
    int defaultWeaponSlot;
    unsigned long *poseStream;

#ifdef TARGET_PC
    memset(sOtherCostume, 0, sizeof(sOtherCostume));
    memset(sLastToggler, 0, sizeof(sLastToggler));
#endif
    gSelectAuxParts = workBuffer;
    gSelectAuxShadows = workBuffer + SELECT_AUX_PART_COUNT;
    gSelectAuxMatrixTable = (MATRIX **)(workBuffer + SELECT_AUX_PART_COUNT * 2);
    ResetModelArena();
    mainBase = mainCursor;
    InitClothSystem();
    SetFighterClothSkeletonBase(0, 0);
    SetFighterClothSkeletonBase(1, 0);
    auxCursor = GetAuxResourceBuffer();
    gSelectCostumeBank = 1 - costumeLayout;
    ReadCdFileSync(CD_FILE_SELECT_TIMS, mainCursor);
    firstTimOffset = ((SelectTimArchiveHeader *)mainCursor)->uiTimOffsets[0];
    gSelectKatzeTimGroup = (unsigned short *)(mainCursor + ((SelectTimArchiveHeader *)mainCursor)->katzeTimOffset);
    LoadTimGroup((unsigned short *)(mainCursor + firstTimOffset), 0);
    LoadTimGroup((unsigned short *)(mainCursor + ((SelectTimArchiveHeader *)mainCursor)->uiTimOffsets[1]), 0);
    LoadTimGroup((unsigned short *)(mainCursor + ((SelectTimArchiveHeader *)mainCursor)->uiTimOffsets[2]), 0);
#ifdef TARGET_PC
    sPortraitsShown = -1;
    ShowPortraits();
    if (PC_BOSSES && selectMode == SELECT_MODE_VS_KATZE) {
        PrepareBossIcons();
    }
#endif
    mainCursor += ((SelectTimArchiveHeader *)mainCursor)->uiTimOffsets[0];
    DrawSync(0);
    mainCursor = (char *)LoadSelectAuxModel((unsigned int *)mainCursor);
    auxBase = auxCursor;
    /* These checks compare a distance in words with a limit in bytes. */
    if ((unsigned)((int *)mainCursor - (int *)mainBase) >= SELECT_MAIN_BUFFER_LIMIT) {
        TriggerDebugTrap();
    }
    ClearCachedResources();
    mainCursor = (char *)LoadResourceGroup(
        gSelectCostumeBank == 0 ? RESOURCE_GROUP_SELECT_VS_MAIN : RESOURCE_GROUP_SELECT_STORY_MAIN,
        (int *)mainCursor);
    if ((unsigned)((int *)mainCursor - (int *)mainBase) >= SELECT_MAIN_BUFFER_LIMIT) {
        TriggerDebugTrap();
    }
    ReadCdFileSync(CD_FILE_SELECT_SCENE_DATA, auxCursor);
    gSelectPoseStream = (unsigned long *)(auxCursor + ((SelectSceneArchiveHeader *)auxCursor)->poseStreamOffset);
    gSelectCameraTrack = (SelectCameraKey *)(auxCursor + ((SelectSceneArchiveHeader *)auxCursor)->cameraTrackOffset);
    weaponModels = (int *)(auxCursor + ((SelectSceneArchiveHeader *)auxCursor)->weaponModelsOffset);
    handModels = (int *)(auxCursor + ((SelectSceneArchiveHeader *)auxCursor)->handModelsOffset);
    auxCursor += ((SelectSceneArchiveHeader *)auxCursor)->endOffset;
    if ((unsigned)((int *)auxCursor - (int *)auxBase) >= SELECT_AUX_BUFFER_LIMIT) {
        TriggerDebugTrap();
    }
    /* the original makes the same test twice */
    if ((unsigned)((int *)auxCursor - (int *)auxBase) >= SELECT_AUX_BUFFER_LIMIT) {
        TriggerDebugTrap();
    }
    if ((unsigned)((int *)mainCursor - (int *)mainBase) >= SELECT_MAIN_BUFFER_LIMIT) {
        TriggerDebugTrap();
    }
    RegisterModelTable(weaponModels, SELECT_WEAPON_MODEL_SLOT);
    RegisterModelTable(handModels, SELECT_HAND_MODEL_SLOT);
    if (gSelectCostumeBank == 0) {
        auxCursor = (char *)LoadResourceGroup(RESOURCE_GROUP_SELECT_VS_AUX, (int *)auxCursor);
    } else {
        auxCursor = (char *)LoadResourceGroup(RESOURCE_GROUP_SELECT_STORY_AUX, (int *)auxCursor);
    }
    auxUsedBytes = auxCursor - auxBase;
    if ((unsigned)((int *)auxCursor - (int *)auxBase) >= SELECT_AUX_BUFFER_LIMIT) {
        TriggerDebugTrap();
    }
    remainingBytes = SELECT_MAIN_BUFFER_LIMIT - (mainCursor - mainBase);
    if (remainingBytes < 0) {
        TriggerDebugTrap();
    }
    remainingBytes = SELECT_AUX_BUFFER_LIMIT - auxUsedBytes;
    if (remainingBytes < 0) {
        TriggerDebugTrap();
    }
    gSelectGameMode = selectMode;
    switch (selectMode) {
    case SELECT_MODE_STORY:
    case SELECT_MODE_SLASH:
        gSelectInitCount = 0;
        twoPlayerMode = SELECT_PLAYERS_1P;
        ResetCharacterSelectState(twoPlayerMode);
        break;
    case SELECT_MODE_VS:
    case SELECT_MODE_POV_VS:
    case SELECT_MODE_PRACTICE:
    case SELECT_MODE_LINK_VS:
    case SELECT_MODE_VS_KATZE:
        gSelectInitCount = 0;
        twoPlayerMode = SELECT_PLAYERS_2P;
        ResetCharacterSelectState(twoPlayerMode);
        break;
    case SELECT_MODE_STORY_CHALLENGER:
        twoPlayerMode = SELECT_PLAYERS_CHALLENGER;
        defaultCharacterSlot = gDefaultSelection[0][0];
        defaultWeaponSlot = gDefaultSelection[0][1];
        gSelectAnimations[MENU_ANIM_SLOT_P1].flags = MENU_ANIM_FLAG_CHAR_CONFIRMED | MENU_ANIM_FLAG_WEAPON_CONFIRMED;
        gSelectInitCount = 1;
        gSelectCharIndex[0] = defaultCharacterSlot;
        gSelectWeaponSlotP1 = defaultWeaponSlot;
        ResetCharacterSelectState(twoPlayerMode);
        break;
    }
    poseStream = gSelectPoseStream;
    gSelectStageIndex = -1;
    gSelectStageSubState = SELECT_STAGE_NAVIGATE;
    gSelectStageConfirmTimer = 0;
    InitPoseStream(poseStream);
    InitSceneCameras();
    InitLightSlots();
    ApplyStageLighting(SELECT_LIGHTING_SCENE);
    BuildScreenFadePrim();
    SetStageClearAndFogColor(0);
    InitMenuGradientBackdrop(MENU_GRADIENT_PALETTE_RED_YELLOW);
    return mainCursor;
}

static int gSelectPeakPacketBytes = 0; /* read only by its own update */

#ifdef VERSION_JP
int UpdateCharacterSelectFrame(int p1Move, int p2Move, int p1Confirm, int p2Confirm)
#else
int UpdateCharacterSelectFrame(int p1Move, int p2Move, int p1Confirm, int p2Confirm, int p1Vertical, int p2Vertical)
#endif
{
    int frameParity;
#ifndef VERSION_JP
    int p1VerticalInput;
    int p2VerticalInput;
#endif
    int result;
    char *packetStart;
    char *packetEnd;
    int highWater;
    int packetBytes;

    frameParity = gFrameCounter;
#ifndef VERSION_JP
    p1VerticalInput = p1Vertical;
    p2VerticalInput = p2Vertical;
#endif
    gPacketCursor = GetAuxGpuPacketBuffer(frameParity & 1);
    gRenderQueueCursor = gRenderQueue;
#ifdef VERSION_JP
    result = UpdateCharacterSelectMenu(p1Move, p2Move, p1Confirm, p2Confirm);
#else
    result = UpdateCharacterSelectMenu(p1Move, p2Move, p1Confirm, p2Confirm, p1VerticalInput, p2VerticalInput);
#endif
    SubmitSceneDisplayList();
    SubmitMenuGradientBackdrop();
#ifdef TARGET_PC
    ShowPortraits();
#endif
    packetStart = GetAuxGpuPacketBuffer(gFrameCounter & 1);
    packetEnd = gPacketCursor;
    highWater = gSelectPeakPacketBytes;
    packetBytes = packetEnd - packetStart;
    if ((unsigned int)highWater < packetBytes) {
        gSelectPeakPacketBytes = packetBytes;
    }
    if (result == 0) {
        if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0) {
            result = 2;
        } else {
            result = 1;
        }
    } else {
        result = 0;
    }
    return result;
}

/* Nothing calls it. */
static void SelectSceneNoOp(void)
{
}

#ifdef TARGET_PC
/* Then the bosses (PC_BOSSES): Sazanka, Tsubame, Hanzaki, Hongou and Kindachi. */
short gSelectSlotToCharacter[SELECT_SLOT_BOSS_LAST + 1] = { 4, 3, 1, 2, 5, 0, 14, 16, 17, 15, 13, 12 };
#else
short gSelectSlotToCharacter[8] = { 4, 3, 1, 2, 5, 0, 14, 0 }; /* indexed 0 to 6: nothing reads the last entry */
#endif

short gSelectSlotToWeapon[10] = {
    WEAPON_ID_KATANA, WEAPON_ID_RAPIER, WEAPON_ID_NAGINATA, WEAPON_ID_SLEDGEHAMMER,
    WEAPON_ID_NODACHI, WEAPON_ID_LONG_SWORD, WEAPON_ID_SABER, WEAPON_ID_BROADSWORD,
    WEAPON_ID_GUN, 0
}; /* the tenth is not read */
/* Stage ids by SelectGameMode, -1 for none; 64 bytes, nothing reads them. */
signed char gStageSelectStagesByMode[8][8] = {
    { -1, -1, -1, -1, -1, -1, -1, -1 },
    {
        8, STAGE_ID_YAHIRO_ROAD, STAGE_ID_UNDERGROUND_GROTTO, STAGE_ID_BAMBOO_THICKET,
        STAGE_ID_CHERRY_BLOSSOM_GROVE, STAGE_ID_DOZAEMON_MOAT, STAGE_ID_EXECUTIONERS_COVE, STAGE_ID_MEIKYOKAN,
    },
    { -1, -1, -1, -1, -1, -1, -1, -1 },
    {
        8, STAGE_ID_YAHIRO_ROAD, STAGE_ID_UNDERGROUND_GROTTO, STAGE_ID_BAMBOO_THICKET,
        STAGE_ID_CHERRY_BLOSSOM_GROVE, 7, STAGE_ID_EXECUTIONERS_COVE, STAGE_ID_MEIKYOKAN,
    },
    {
        STAGE_ID_MEIKYOKAN, STAGE_ID_CHERRY_BLOSSOM_GROVE, STAGE_ID_EXECUTIONERS_COVE, -1,
        -1, -1, -1, -1,
    },
    {
        8, STAGE_ID_WARRIORS_DWELLING, STAGE_ID_BAMBOO_THICKET, STAGE_ID_CHERRY_BLOSSOM_GROVE,
        7, STAGE_ID_EXECUTIONERS_COVE, STAGE_ID_MEIKYOKAN, -1,
    },
    { -1, -1, -1, -1, -1, -1, -1, -1 },
    {
        8, STAGE_ID_YAHIRO_ROAD, STAGE_ID_UNDERGROUND_GROTTO, STAGE_ID_BAMBOO_THICKET,
        STAGE_ID_CHERRY_BLOSSOM_GROVE, STAGE_ID_DOZAEMON_MOAT, STAGE_ID_EXECUTIONERS_COVE, STAGE_ID_MEIKYOKAN,
    },
};
unsigned short gSelectHostScript[22] = {
    0, 1,
    MENU_ANIM_CMD(MENU_ANIM_OP_WAIT_FLAG_HOLD, 0), MENU_ANIM_CMD(MENU_ANIM_OP_BRANCH_MODE, 0x30),
    MENU_ANIM_CMD(MENU_ANIM_OP_BRANCH_COND, (MENU_ANIM_COND_P1_WEAPON_UNCONFIRMED << 4) | 2), 11,
    MENU_ANIM_CMD(MENU_ANIM_OP_JUMP, 9), SELECT_CLIP_HOST_PRESENT_P1,
    SELECT_CLIP_HOST_HOLD_P1_WEAPON, MENU_ANIM_CMD(MENU_ANIM_OP_WAIT_FLAG_HOLD, 1),
    4, MENU_ANIM_CMD(MENU_ANIM_OP_BRANCH_COND, (MENU_ANIM_COND_P2_IS_KATZE << 4) | 1),
    MENU_ANIM_CMD(MENU_ANIM_OP_BRANCH_MODE, 0x02), SELECT_CLIP_HOST_1P_OUTRO,
    MENU_ANIM_CMD(MENU_ANIM_OP_HALT, 0), 6,
    SELECT_CLIP_HOST_PRESENT_P2, SELECT_CLIP_HOST_HOLD_P2_WEAPON,
    MENU_ANIM_CMD(MENU_ANIM_OP_WAIT_FLAG_HOLD, 2), 9,
    SELECT_CLIP_HOST_2P_OUTRO, MENU_ANIM_CMD(MENU_ANIM_OP_HALT, 0),
};
unsigned short gSelectP1Script[14] = {
    MENU_ANIM_CMD(MENU_ANIM_OP_PLAY_CHAR_CLIP, 12),
    MENU_ANIM_CMD(MENU_ANIM_OP_WAIT_FLAG_LOOP, 0),
    MENU_ANIM_CMD(MENU_ANIM_OP_PLAY_CHAR_CLIP, 13),
    36,
    MENU_ANIM_CMD(MENU_ANIM_OP_WAIT_FLAG_HOLD, 1),
    SELECT_CLIP_P1_TAKE_WEAPON,
    39,
    MENU_ANIM_CMD(MENU_ANIM_OP_NOP, 0),
    MENU_ANIM_CMD(MENU_ANIM_OP_NOP, 0),
    MENU_ANIM_CMD(MENU_ANIM_OP_NOP, 0),
    MENU_ANIM_CMD(MENU_ANIM_OP_WAIT_FLAG_HOLD, 2),
    40,
    MENU_ANIM_CMD(MENU_ANIM_OP_HALT, 0),
    0,
};
unsigned short gSelectP2Script[10] = {
    MENU_ANIM_CMD(MENU_ANIM_OP_PLAY_CHAR_CLIP, 14),
    MENU_ANIM_CMD(MENU_ANIM_OP_WAIT_FLAG_LOOP, 0),
    MENU_ANIM_CMD(MENU_ANIM_OP_PLAY_CHAR_CLIP, 15),
    36,
    MENU_ANIM_CMD(MENU_ANIM_OP_WAIT_FLAG_HOLD, 3),
    SELECT_CLIP_P2_TAKE_WEAPON, 39,
    MENU_ANIM_CMD(MENU_ANIM_OP_WAIT_FLAG_HOLD, 2),
    41,
    MENU_ANIM_CMD(MENU_ANIM_OP_HALT, 0),
};
struct MenuAnimEntry gMenuAnimClips[42] = {
    { 0, 45 }, { 45, 2 }, { 47, 35 }, { 82, 2 }, { 84, 30 }, { 114, 2 }, { 116, 20 },
    { 136, 15 }, { 151, 2 }, { 153, 45 }, { 198, 2 }, { 200, 35 }, { 235, 40 }, { 275, 20 },
    { 295, 40 }, { 335, 20 }, { 355, 45 }, { 400, 20 }, { 420, 30 }, { 450, 20 }, { 470, 30 },
    { 500, 15 }, { 515, 30 }, { 545, 15 }, { 560, 36 }, { 596, 20 }, { 616, 40 }, { 656, 20 },
    { 676, 30 }, { 706, 20 }, { 726, 40 }, { 766, 20 }, { 786, 30 }, { 816, 15 }, { 831, 100 },
    { 931, 15 }, { 946, 2 }, { 948, 34 }, { 982, 34 }, { 1016, 2 }, { 1018, 60 }, { 1078, 60 },
};

int gSelectShownPhase = 0;
SelectCamSegment gSelectCamScript1P[4] = { { 0, 15 }, { 15, 10 }, { 25, 10 }, { 35, 60 } };
SelectCamSegment gSelectCamScript2P[7] = {
    { 95, 15 }, { 110, 10 }, { 120, 10 }, { 130, 10 }, { 140, 10 }, { 150, 60 }, { 0, 0 },
};

#ifdef TARGET_PC
static int sSelectKeepCursors;
#endif

void ResetCharacterSelectState(int twoPlayer)
{
    int entryCount;
    int gameMode;
    int slot;
    struct MenuAnimState *menuAnim;
    int savedFlags;
    int resumeStep;
    struct SceneNode *hostHand;
    struct SceneNode *node;
    struct SceneNode *p2Parts;
    int *weaponAttach;

    entryCount = gSelectInitCount;
    gSelectTwoPlayer = twoPlayer;
#ifdef TARGET_PC
    if (sSelectKeepCursors) {
        /* starting over after a cancel: the cursors stay where they were */
    } else
#endif
    if (entryCount == 0) {
        gSelectCharIndex[0] = 0;
        gSelectWeaponSlotP1 = 0;
        gSelectCharIndex[1] = 5;
    } else {
        gSelectGameMode = SELECT_MODE_STORY_CHALLENGER;
        if (gSelectCharIndex[0] == 5) {
            gSelectCharIndex[1] = 4;
        } else {
            gSelectCharIndex[1] = 5;
        }
    }
    gSelectWeaponSlotP2 = 0;
    FreeAllFighterCloth();
    ReloadSelectFighterModels(1, 1);
    gameMode = gSelectGameMode;
    switch (gameMode) {
    case SELECT_MODE_STORY: case SELECT_MODE_POV_VS: case SELECT_MODE_PRACTICE: case SELECT_MODE_SLASH:
        SetFighterClothDirty(1, 0);
        break;
    case SELECT_MODE_VS: case SELECT_MODE_STORY_CHALLENGER: case SELECT_MODE_LINK_VS: case SELECT_MODE_VS_KATZE:
        break;
    }
    slot = 0;
    gCameraNode.localMatrix.t[0] = 0;
    gCameraNode.localMatrix.t[1] = 0;
    gCameraNode.localMatrix.t[2] = 0;
    gCameraNode.rotation.vx = 0;
    gCameraNode.rotation.vy = 0;
    gCameraNode.rotation.vz = 0;
    gSelectPhase = SELECT_PHASE_CHARACTER;
#ifdef TARGET_PC
    if (SELECT_HAS_BOSSES) {
        UploadBossIcons();
    }
#endif
    do {
        menuAnim = &gSelectAnimations[slot];
        if (slot == MENU_ANIM_SLOT_P1 && gSelectInitCount > 0) {
            savedFlags = menuAnim->flags;
            resumeStep = -(savedFlags & MENU_ANIM_FLAG_CHAR_CONFIRMED) & SELECT_P1_STEP_CHAR_CONFIRMED;
            if ((savedFlags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0) {
                resumeStep = SELECT_P1_STEP_AFTER_WEAPON;
            }
            menuAnim->script = &gSelectP1Script[resumeStep];
            menuAnim->step = resumeStep;
            menuAnim->duration = MENU_ANIM_DURATION_HOLD;
            menuAnim->flags &= MENU_ANIM_FLAG_CHAR_CONFIRMED | MENU_ANIM_FLAG_WEAPON_CONFIRMED;
        } else {
            switch (slot) {
            case MENU_ANIM_SLOT_P1:
                gSelectAnimations[slot].script = gSelectP1Script;
                break;
            case MENU_ANIM_SLOT_P2:
                gSelectAnimations[slot].script = gSelectP2Script;
                break;
            case MENU_ANIM_SLOT_HOST:
                gSelectAnimations[slot].script = gSelectHostScript;
                break;
            }
            gSelectAnimations[slot].flags = 0;
            gSelectAnimations[slot].clipIndex = 0;
            gSelectAnimations[slot].startFrame = 0;
            gSelectAnimations[slot].timer = 0;
            gSelectAnimations[slot].duration = MENU_ANIM_DURATION_HOLD;
            gSelectAnimations[slot].step = 0;
        }
        ++slot;
    } while (slot < MENU_ANIM_SLOT_COUNT);
    slot = 0;
    weaponAttach = gSelectWeaponAttach;
    gSelectUnreadFlag = 0;
    hostHand = &gSelectAuxParts[FIGHTER_NODE_RIGHT_HAND];
    do {
        node = &gSelectWeaponNodes[slot];
        node->meshIndex = 0;
        node->modelSlot = SELECT_WEAPON_MODEL_SLOT;
        node->renderType = SCENE_NODE_STANDARD;
        node->parent = hostHand; /* set three times in this loop; the last, player two's hand, stands */
        node->parent = &gSelectFighterParts[0][FIGHTER_NODE_RIGHT_HAND];
        p2Parts = gSelectFighterParts[1];
        node->rotation.vx = -58;
        node->rotation.vy = -61;
        node->rotation.vz = 0x7c7;
        node->localMatrix.t[0] = 7;
        node->localMatrix.t[1] = 0x43;
        node->localMatrix.t[2] = 0x149;
        node->rotOrder = SCENE_ROT_ORDER_FAST;
        node->lightSlot = slot;
        node->matrixState = SCENE_MATRIX_DIRTY;
        node->parent = &p2Parts[FIGHTER_NODE_RIGHT_HAND];
        if (gSelectInitCount != 0 && slot == 0) {
            if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0) {
                gSelectWeaponAttach[0] = SELECT_WEAPON_ATTACHED;
            } else {
                gSelectWeaponAttach[0] = 0;
            }
        } else {
            weaponAttach[slot] = 0;
        }
        node = &gSelectWeaponShadows[slot];
        node->parent = &gSelectWeaponNodes[slot];
        node->lightSlot = slot;
        ++slot;
        node->modelSlot = SELECT_WEAPON_MODEL_SLOT;
        node->renderType = SCENE_NODE_SHADOW;
        node->rotOrder = SCENE_ROT_ORDER_FAST;
        node->rotation.vz = 0;
        node->rotation.vy = 0;
        node->rotation.vx = 0;
        node->localMatrix.t[2] = 0;
        node->localMatrix.t[1] = 0;
        node->localMatrix.t[0] = 0;
        node->matrixState = SCENE_MATRIX_DIRTY;
    } while (slot < 2);
    gSelectCamSegment = twoPlayer != 0 ? gSelectCamScript2P : gSelectCamScript1P;
    gSelectCamSegmentFrame[0] = 0;
    gSelectCamPhase[0] = SELECT_CAM_CHAR_SELECT;
    InitSelectScreenUiState();
    gSelectInitCount += 1;
}

#ifdef TARGET_PC
/* Set by the character select each frame (menu_state.c): the player pressed cancel. */
int gSelectCancel[2];

static void TakeBackCharacter(int slot)
{
    struct MenuAnimState *anim = &gSelectAnimations[slot];

    anim->flags &= ~MENU_ANIM_FLAG_CHAR_CONFIRMED;
    if (SELECT_HAS_BOSSES) {
        anim->flags &= ~(MENU_ANIM_FLAG_WEAPON_CONFIRMED | MENU_ANIM_FLAG_P2_WEAPON_CUE); /* a boss's come together */
    }
    anim->script = slot == MENU_ANIM_SLOT_P1 ? gSelectP1Script : gSelectP2Script;
    anim->duration = 0;
    anim->timer = 0;
    anim->step = 0;
    UpdateMenuAnimScript(slot, gSelectTwoPlayer);
    PlayCharacterSelectSound(SELECT_SOUND_CURSOR);
}

/* The console has no way back a choice. Cancel takes a confirmed character back for its player; while the
 * weapons are being chosen it starts the scene over, with the cursors where they were. Not once a weapon is
 * confirmed: the scene is on its way to the stage. (A boss's weapon is confirmed with it, and isn't yet.) */
static void ApplySelectCancel(void)
{
    struct MenuAnimState *p1 = &gSelectAnimations[MENU_ANIM_SLOT_P1];
    struct MenuAnimState *p2 = &gSelectAnimations[MENU_ANIM_SLOT_P2];
    int p1Cancel = gSelectCancel[0];
    int p2Cancel = gSelectTwoPlayer != 0 && gSelectCancel[1];

    if (!p1Cancel && !p2Cancel) {
        return;
    }
    if (((p1->flags | p2->flags) & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0 &&
        !(SELECT_HAS_BOSSES && gSelectPhase == SELECT_PHASE_CHARACTER)) {
        return;
    }
    if (gSelectPhase == SELECT_PHASE_WEAPON) {
        WaitGpuIdle();
        gSelectInitCount = 0;
        sSelectKeepCursors = 1;
        ResetCharacterSelectState(gSelectTwoPlayer);
        sSelectKeepCursors = 0;
        gSelectWeaponSlotP1 = 0;
        PlayCharacterSelectSound(SELECT_SOUND_CURSOR);
        return;
    }
    if (gSelectPhase != SELECT_PHASE_CHARACTER) {
        return;
    }
    if ((unsigned int)(gSelectGameMode - SELECT_MODE_POV_VS) < 2 && p1Cancel) {
        /* the first pad plays whichever fighter is being chosen */
        p2Cancel = (p2->flags & MENU_ANIM_FLAG_CHAR_CONFIRMED) != 0;
        p1Cancel = !p2Cancel;
    }
    if (p1Cancel && (p1->flags & MENU_ANIM_FLAG_CHAR_CONFIRMED) != 0) {
        TakeBackCharacter(MENU_ANIM_SLOT_P1);
    }
    if (p2Cancel && (p2->flags & MENU_ANIM_FLAG_CHAR_CONFIRMED) != 0) {
        TakeBackCharacter(MENU_ANIM_SLOT_P2);
    }
}
#endif
#ifdef TARGET_PC
/* King of the Hill (pc_hill.h). The king is player one, the challenger player two. */
static int sHillPlaced;     /* the king's kept fighter is on the screen */
static int sHillLastField;  /* VSync(-1) at the frame before, 0 before the first */
static int sHillWaited[2];  /* fields each side's pick has been waited on */
static int sHillAfk;        /* PC_HILL_AFK bits */

static void RestartSlotScript(int slot)
{
    gSelectAnimations[slot].script = slot == MENU_ANIM_SLOT_P1 ? gSelectP1Script : gSelectP2Script;
    gSelectAnimations[slot].duration = 0;
    gSelectAnimations[slot].timer = 0;
    gSelectAnimations[slot].step = 0;
    UpdateMenuAnimScript(slot, gSelectTwoPlayer);
}

/* The king's kept character and weapon, put under player one's cursors on the match's first frame (player two
 * moved off that character, which two players can't share). */
static void PlaceKeptFighter(void)
{
    int slot = PC_HILL_CHAR(g_pcHill.kept);
    int p2Moved = 0;

    if ((g_pcHill.kept & PC_HILL_OTHER_COSTUME) != 0 && slot < PLAYABLE_CHARACTER_COUNT) {
        sOtherCostume[0][gSelectSlotToCharacter[slot]] = 1;
    }
    if (gSelectCharIndex[1] == slot) {
        gSelectCharIndex[1] = slot == PLAYABLE_CHARACTER_COUNT - 1 ? slot - 1 : PLAYABLE_CHARACTER_COUNT - 1;
        p2Moved = 1;
    }
    gSelectCharIndex[0] = slot;
    gSelectWeaponSlotP1 = PC_HILL_WEAPON(g_pcHill.kept);
    ReloadSelectFighterModels(1, p2Moved);
    RestartSlotScript(MENU_ANIM_SLOT_P1);
    if (p2Moved) {
        RestartSlotScript(MENU_ANIM_SLOT_P2);
    }
}

/* Whether the select screen waits on a side's choice: its character, its weapon, and for the challenger the
 * arena. */
static int HillWaitsOn(int side)
{
    struct MenuAnimState *anim = &gSelectAnimations[side];
    int hostStep = gSelectAnimations[MENU_ANIM_SLOT_HOST].step;

    switch (gSelectPhase) {
    case SELECT_PHASE_CHARACTER:
        return (anim->flags & MENU_ANIM_FLAG_CHAR_CONFIRMED) == 0 && anim->step == SELECT_PLAYER_STEP_WAIT_CHAR;
    case SELECT_PHASE_WEAPON:
        return (anim->flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) == 0 && anim->step == SELECT_PLAYER_STEP_WAIT_WEAPON &&
               (side == 0 ? hostStep == SELECT_HOST_STEP_WAIT_P1_WEAPON : hostStep >= SELECT_HOST_STEP_WAIT_P1_WEAPON);
    case SELECT_PHASE_STAGE:
        return side == 1 && gSelectStageSubState == SELECT_STAGE_NAVIGATE;
    }
    return 0;
}

/* A hill match's select screen, each frame before the inputs are taken: the king's kept fighter chosen for them,
 * the arena left to the challenger, and the time each side has been waited on. */
static void UpdateHillSelect(int *p1Move, int *p1Confirm, int *p1Vertical)
{
    int now = VSync(-1);
    int side;

    if (g_pcHill.kept != 0) {
        if (!sHillPlaced) {
            sHillPlaced = 1;
            PlaceKeptFighter();
        }
        *p1Move = 0;
        *p1Confirm = 1; /* taken only where a pick waits for it */
    }
    if (gSelectPhase == SELECT_PHASE_STAGE) {
        *p1Move = 0;
        *p1Confirm = 0;
        *p1Vertical = 0;
    }
    for (side = 0; side < 2; side++) {
        if (!HillWaitsOn(side)) {
            sHillWaited[side] = 0;
        } else if (sHillLastField != 0 && (sHillWaited[side] += now - sHillLastField) >= PC_HILL_AFK_FIELDS) {
            sHillAfk |= PC_HILL_AFK(side);
        }
    }
    sHillLastField = now;
}

static unsigned int HillFighterWord(int side)
{
    Fighter *fighter = &gFighters[side];
    int torso = fighter->torsoWoundCount > 7 ? 7 : fighter->torsoWoundCount;
    int thigh = fighter->thighWoundCount > 7 ? 7 : fighter->thighWoundCount;
    int rightArm = fighter->rightArmWoundCount > 7 ? 7 : fighter->rightArmWoundCount;

    return PC_HILL_VALID | PC_HILL_CHAR_WORD(gSelectCharIndex[side]) |
           (WearsOtherCostume(side, gSelectSlotToCharacter[gSelectCharIndex[side]]) ? PC_HILL_OTHER_COSTUME : 0) |
           (unsigned int)(side == 0 ? gSelectWeaponSlotP1 : gSelectWeaponSlotP2) << 3 |
           (fighter->leftArmIntact ? 0 : PC_HILL_LEFT_ARM_LOST) | (fighter->legsIntact ? 0 : PC_HILL_LEGS_LOST) |
           (unsigned int)torso << 9 | (unsigned int)thigh << 12 | (unsigned int)rightArm << 15 |
           (unsigned int)(gFighterInjuredRegions[side] & INJURY_OVERLAY_ALL) << 18;
}

void PcHillReport(unsigned int out[3])
{
    out[0] = (unsigned int)sHillAfk;
    out[1] = HillFighterWord(0);
    out[2] = HillFighterWord(1);
}

void PcHillWoundKing(void)
{
    Fighter *king = &gFighters[0];
    unsigned int kept = (unsigned int)g_pcHill.kept;

    king->leftArmIntact = (kept & PC_HILL_LEFT_ARM_LOST) == 0;
    king->legsIntact = (kept & PC_HILL_LEGS_LOST) == 0;
    king->torsoWoundCount = PC_HILL_TORSO(kept);
    king->thighWoundCount = PC_HILL_THIGH(kept);
    king->rightArmWoundCount = PC_HILL_RIGHT_ARM(kept);
    if (!king->legsIntact) {
        king->pendingAction = FORCED_ACTION_LEG_CRIPPLE; /* down on their knees, as they ended */
    }
}
#endif

#ifdef TARGET_PC
/* The two rows of the select screen with the bosses: left and right go round a row, up and down cross to the other.
 * A step onto the other side's fighter goes one further along the row, or isn't taken across. Returns whether the
 * cursor moved. */
static int StepBossCursor(int side, int horizontal, int vertical)
{
    int slot = gSelectCharIndex[side];
    int other = gSelectCharIndex[1 - side];
    int row = slot < SELECT_ROW_SLOTS ? 0 : SELECT_ROW_SLOTS;
    int column = slot - row;

    if (vertical != 0) {
        slot = SELECT_ROW_SLOTS - row + column;
        if (slot == other) {
            return 0;
        }
    } else if (horizontal != 0) {
        do {
            column = (column + horizontal + SELECT_ROW_SLOTS) % SELECT_ROW_SLOTS;
            slot = row + column;
        } while (slot == other);
    } else {
        return 0;
    }
    gSelectCharIndex[side] = slot;
    return 1;
}

/* A boss is chosen with its own weapon: no card to pick, and none handed over. */
static void ConfirmBossWeapon(int side)
{
    struct MenuAnimState *anim = &gSelectAnimations[side];
    int characterId;
    int weaponId;
    int slot;

    if (SelectedBoss(side) == NULL ||
        (anim->flags & (MENU_ANIM_FLAG_CHAR_CONFIRMED | MENU_ANIM_FLAG_WEAPON_CONFIRMED)) !=
            MENU_ANIM_FLAG_CHAR_CONFIRMED) {
        return;
    }
    characterId = gSelectSlotToCharacter[gSelectCharIndex[side]];
    weaponId = gBossDefaultWeapons[characterId - FIRST_BOSS_ID];
    if (weaponId == WEAPON_ID_BOUT6_BOSS) {
        weaponId = WEAPON_ID_NAGINATA; /* Sazanka's has no card; the bout gives a boss its own anyway */
    }
    for (slot = SELECT_WEAPON_SLOT_COUNT; slot > 0 && gSelectSlotToWeapon[slot] != weaponId; slot--) {
    }
    anim->flags |= MENU_ANIM_FLAG_WEAPON_CONFIRMED;
    if (side == 0) {
        gSelectWeaponSlotP1 = slot;
    } else {
        anim->flags |= MENU_ANIM_FLAG_P2_WEAPON_CUE;
        gSelectWeaponSlotP2 = slot;
    }
}

/* A boss's right hand is part of its weapon's mesh: shown once it is chosen, an open hand before. */
static void HoldBossWeapon(int side)
{
    const BossSelectInfo *boss = SelectedBoss(side);
    struct SceneNode *hand;

    if (boss != NULL && (gSelectAnimations[side].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0 &&
        BossMeshLoaded(side, boss->weaponMesh)) {
        hand = &gSelectFighterParts[side][FIGHTER_NODE_RIGHT_HAND];
        hand->modelSlot = side + MODEL_SLOT_P1_FIGHTER;
        hand->meshIndex = boss->weaponMesh;
    }
}
#endif

/* The Japanese build's stage select moves on the horizontal input alone. */
#ifdef VERSION_JP
int UpdateCharacterSelectMenu(int p1Move, int p2Move, int p1Confirm, int p2Confirm)
#else
int UpdateCharacterSelectMenu(int p1Move, int p2Move, int p1Confirm, int p2Confirm, int p1Vertical, int p2Vertical)
#endif
{
    int menuValue;
    int result;
    int p1Dir;
    int p2Dir;
    int player;
    struct MenuAnimState *anim;
    int keyIndex;
    int advance;
    unsigned short p1Weapon;
    unsigned short p2Weapon;
    struct SceneNode *weaponNode;
    int shown;
    struct SceneNode *hand;
    struct SceneNode *shadowNode;
    int p1Value;
    int p1Chosen;
    int p2Value;
    int camFrame;
    VECTOR position;
    WorldVector rotation;

#ifdef TARGET_PC
    if (g_pcHill.on) {
        UpdateHillSelect(&p1Move, &p1Confirm, &p1Vertical);
    }
    ApplySelectCancel();
#endif
    /* Advance P1, optional P2, and host showcase animation scripts before phase input. */
    UpdateMenuAnimScript(MENU_ANIM_SLOT_P1, gSelectTwoPlayer);
    result = 0;
    if (gSelectTwoPlayer != 0) {
        UpdateMenuAnimScript(MENU_ANIM_SLOT_P2, gSelectTwoPlayer);
    }
    UpdateMenuAnimScript(MENU_ANIM_SLOT_HOST, gSelectTwoPlayer);
    if (gSelectTwoPlayer == 0) {
        p2Move = 0;
        p2Confirm = 0;
    }
    if (p1Move != 0) {
        p1Dir = p1Move < 0 ? -1 : 1;
    } else {
        p1Dir = 0;
    }
    if (p2Move != 0) {
        p2Dir = p2Move < 0 ? -1 : 1;
    } else {
        p2Dir = 0;
    }
    switch (gSelectPhase) {
    case SELECT_PHASE_CHARACTER:
        if ((unsigned int)(gSelectGameMode - SELECT_MODE_POV_VS) < 2) {
            if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_CHAR_CONFIRMED) == 0) {
                p2Dir = 0;
                gSelectCharIndex[1] = -1;
                p2Confirm = 0;
            } else {
                if (gSelectCharIndex[1] == -1) {
                    gSelectCharIndex[1] = 5;
                }
                if (gSelectCharIndex[0] == gSelectCharIndex[1]) {
                    do {
                        gSelectCharIndex[1]--;
                    } while (gSelectCharIndex[0] == gSelectCharIndex[1]);
                    ReloadSelectFighterModels(0, 1);
                    gSelectAnimations[MENU_ANIM_SLOT_P2].script = gSelectP2Script;
                    gSelectAnimations[MENU_ANIM_SLOT_P2].duration = 0;
                    gSelectAnimations[MENU_ANIM_SLOT_P2].timer = 0;
                    gSelectAnimations[MENU_ANIM_SLOT_P2].step = 0;
                    UpdateMenuAnimScript(MENU_ANIM_SLOT_P2, gSelectTwoPlayer);
                }
                p2Dir = p1Dir;
                p1Dir = 0;
                p2Confirm = p1Confirm;
                p1Confirm = 0;
            }
        }
        if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_CHAR_CONFIRMED) != 0) {
            p1Dir = 0;
            p1Confirm = 0;
        }
        if ((gSelectAnimations[MENU_ANIM_SLOT_P2].flags & MENU_ANIM_FLAG_CHAR_CONFIRMED) != 0) {
            p2Dir = 0;
            p2Confirm = 0;
        }
#ifdef TARGET_PC
        if (SELECT_HAS_BOSSES) {
            p1Dir = StepBossCursor(0, p1Dir, (gSelectAnimations[MENU_ANIM_SLOT_P1].flags &
                                              MENU_ANIM_FLAG_CHAR_CONFIRMED) == 0 ? p1Vertical : 0);
            p2Dir = StepBossCursor(1, p2Dir, (gSelectAnimations[MENU_ANIM_SLOT_P2].flags &
                                              MENU_ANIM_FLAG_CHAR_CONFIRMED) == 0 ? p2Vertical : 0);
        } else {
#endif
        if (gSelectGameMode == SELECT_MODE_VS_KATZE) {
            menuValue = SELECT_SLOT_KATZE;
        } else {
            menuValue = PLAYABLE_CHARACTER_COUNT - 1;
        }
        gSelectCharIndex[0] += p1Dir;
        if (gSelectCharIndex[0] < 0) {
            gSelectCharIndex[0] = menuValue;
        }
        if (gSelectCharIndex[0] > menuValue) {
            gSelectCharIndex[0] = 0;
        }
        if (p2Dir != 0) {
            gSelectCharIndex[1] += p2Dir;
            if (gSelectCharIndex[1] < 0) {
                gSelectCharIndex[1] = menuValue;
            }
            if (gSelectCharIndex[1] > menuValue) {
                gSelectCharIndex[1] = 0;
            }
        }
        if (gSelectTwoPlayer != 0) {
            if (gSelectCharIndex[0] == gSelectCharIndex[1]) {
                if (p1Dir != 0) {
                    gSelectCharIndex[0] += p1Dir;
                    if (gSelectCharIndex[0] < 0) {
                        gSelectCharIndex[0] = menuValue;
                    }
                    if (gSelectCharIndex[0] > menuValue) {
                        gSelectCharIndex[0] = 0;
                    }
                } else {
                    gSelectCharIndex[1] += p2Dir;
                    if (gSelectCharIndex[1] < 0) {
                        gSelectCharIndex[1] = menuValue;
                    }
                    if (gSelectCharIndex[1] > menuValue) {
                        gSelectCharIndex[1] = 0;
                    }
                }
            }
        }
#ifdef TARGET_PC
        }
#endif
        if (p1Dir != 0 || p2Dir != 0) {
            ReloadSelectFighterModels(p1Dir, p2Dir);
            if (p1Dir != 0) {
                gSelectAnimations[MENU_ANIM_SLOT_P1].script = gSelectP1Script;
                gSelectAnimations[MENU_ANIM_SLOT_P1].duration = 0;
                gSelectAnimations[MENU_ANIM_SLOT_P1].timer = 0;
                gSelectAnimations[MENU_ANIM_SLOT_P1].step = 0;
                /* Advance P1, optional P2, and host showcase animation scripts before phase input. */
    UpdateMenuAnimScript(MENU_ANIM_SLOT_P1, gSelectTwoPlayer);
            }
            if (p2Dir != 0) {
                gSelectAnimations[MENU_ANIM_SLOT_P2].script = gSelectP2Script;
                gSelectAnimations[MENU_ANIM_SLOT_P2].duration = 0;
                gSelectAnimations[MENU_ANIM_SLOT_P2].timer = 0;
                gSelectAnimations[MENU_ANIM_SLOT_P2].step = 0;
                UpdateMenuAnimScript(MENU_ANIM_SLOT_P2, gSelectTwoPlayer);
            }
            PlayCharacterSelectSound(SELECT_SOUND_CURSOR);
        }
        break;
    case SELECT_PHASE_WEAPON:
        if ((unsigned int)(gSelectGameMode - SELECT_MODE_POV_VS) < 2) {
            if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) == 0) {
                p2Confirm = 0;
                p2Dir = 0;
            } else {
                p2Confirm = p1Confirm;
                p2Dir = p1Dir;
                p1Confirm = 0;
                p1Dir = 0;
            }
        }
        if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) == 0 &&
            gSelectAnimations[MENU_ANIM_SLOT_HOST].step == SELECT_HOST_STEP_WAIT_P1_WEAPON) {
            if (gSelectGameMode == SELECT_MODE_SLASH) {
                gSelectWeaponSlotP1 = 0;
                gSelectAnimations[MENU_ANIM_SLOT_P1].flags |= MENU_ANIM_FLAG_WEAPON_CONFIRMED;
                PlayCharacterSelectSound(SELECT_SOUND_WEAPON_CONFIRM);
            } else {
                gSelectWeaponSlotP1 += p1Dir;
                if (gSelectWeaponSlotP1 < 0) {
                    gSelectWeaponSlotP1 = SELECT_WEAPON_SLOT_COUNT - 1;
                }
                if (gSelectWeaponSlotP1 >= SELECT_WEAPON_SLOT_COUNT) {
                    gSelectWeaponSlotP1 = 0;
                }
                if (p1Dir != 0) {
                    PlayCharacterSelectSound(SELECT_SOUND_WEAPON_CURSOR);
                }
            }
        } else {
            p1Confirm = 0;
        }
        if ((gSelectAnimations[MENU_ANIM_SLOT_P2].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) == 0 &&
            gSelectAnimations[MENU_ANIM_SLOT_HOST].step >= SELECT_HOST_STEP_WAIT_P1_WEAPON) {
            gSelectWeaponSlotP2 += p2Dir;
            if (gSelectWeaponSlotP2 < 0) {
                gSelectWeaponSlotP2 = SELECT_WEAPON_SLOT_COUNT - 1;
            }
            if (gSelectWeaponSlotP2 >= SELECT_WEAPON_SLOT_COUNT) {
                gSelectWeaponSlotP2 = 0;
            }
            if (p2Dir != 0) {
                PlayCharacterSelectSound(SELECT_SOUND_WEAPON_CURSOR);
            }
        } else {
            p2Confirm = 0;
        }
        if ((gSelectAnimations[MENU_ANIM_SLOT_P2].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0 &&
            gSelectAnimations[MENU_ANIM_SLOT_HOST].step == SELECT_HOST_STEP_WAIT_P2_WEAPON) {
            gSelectAnimations[MENU_ANIM_SLOT_P2].flags |= MENU_ANIM_FLAG_P2_WEAPON_CUE;
        }
        break;
    case SELECT_PHASE_CONFIRMED:
        break;
    case SELECT_PHASE_STAGE:
#ifndef VERSION_JP
        menuValue = p1Vertical;
#endif
        switch (gSelectStageSubState) {
        case SELECT_STAGE_NAVIGATE: {
            int horizontal;
            horizontal = p1Dir;
#ifdef VERSION_JP
            if ((gSelectGameMode == SELECT_MODE_VS || gSelectGameMode == SELECT_MODE_LINK_VS ||
                 gSelectGameMode == SELECT_MODE_VS_KATZE) && p1Dir == 0) {
                horizontal = p2Dir;
            }
            horizontal = horizontal != 0 ? (horizontal < 0 ? -1 : 1) : 0;
            gSelectStageIndex += horizontal;
            if (horizontal != 0) {
                PlayCharacterSelectSound(SELECT_SOUND_CURSOR);
            }
#else
            if ((gSelectGameMode == SELECT_MODE_VS || gSelectGameMode == SELECT_MODE_LINK_VS ||
                 gSelectGameMode == SELECT_MODE_VS_KATZE) && p1Dir == 0 && p1Vertical == 0) {
                menuValue = p2Vertical;
                horizontal = p2Dir;
            }
            menuValue = menuValue != 0 ? (menuValue < 0 ? -1 : 1) : 0;
            horizontal = horizontal != 0 ? (horizontal < 0 ? -1 : 1) : 0;
            gSelectStageIndex = StepStageSelectCursor(gSelectGameMode, gSelectStageIndex, horizontal, menuValue);
            if (menuValue != 0 || horizontal != 0) {
                PlayCharacterSelectSound(SELECT_SOUND_CURSOR);
            }
#endif
            menuValue = p1Confirm;
            if (gSelectGameMode == SELECT_MODE_VS || gSelectGameMode == SELECT_MODE_LINK_VS ||
                gSelectGameMode == SELECT_MODE_VS_KATZE) {
                menuValue |= p2Confirm;
            }
            if (menuValue != 0) {
                gSelectStageConfirmTimer = SELECT_STAGE_CONFIRM_FRAMES;
                gSelectStageSubState++;
                PlayCharacterSelectSound(SELECT_SOUND_CONFIRM);
            }
            break;
        }
        case SELECT_STAGE_CONFIRM_DELAY:
            gSelectStageConfirmTimer--;
            if (gSelectStageConfirmTimer <= 0) {
                result = 1;
                gSelectStageSubState = SELECT_STAGE_DONE;
            }
            break;
        }
        break;
    }
    player = 0;
    if (gSelectTwoPlayer >= 0) {
        do {
            int pressed;

            anim = &gSelectAnimations[player];
            if (player != 0) {
                pressed = p2Confirm;
                if (player != 1) {
                    pressed = 0;
                }
            } else {
                pressed = p1Confirm;
            }
            if (pressed != 0) {
                switch (anim->step) {
                case SELECT_PLAYER_STEP_WAIT_CHAR:
                    anim->flags |= MENU_ANIM_FLAG_CHAR_CONFIRMED;
                    PlayCharacterSelectSound(SELECT_SOUND_CONFIRM);
                    break;
                case SELECT_PLAYER_STEP_WAIT_WEAPON:
                    anim->flags |= MENU_ANIM_FLAG_WEAPON_CONFIRMED;
                    PlayCharacterSelectSound(SELECT_SOUND_WEAPON_CONFIRM);
                    break;
                }
            }
            menuValue = gSelectAnimations[MENU_ANIM_SLOT_HOST].step;
            if (menuValue == SELECT_HOST_STEP_HALT_2P || menuValue == SELECT_HOST_STEP_HALT_1P) {
                anim->flags |= MENU_ANIM_FLAG_HOST_DONE;
            }
        } while (gSelectTwoPlayer >= ++player);
    }
#ifdef TARGET_PC
    ConfirmBossWeapon(0);
    ConfirmBossWeapon(1);
    if (!SELECT_HAS_BOSSES)
#endif
    if (gSelectGameMode == SELECT_MODE_VS_KATZE) {
        if (gSelectCharIndex[0] == SELECT_SLOT_KATZE) {
            if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags &
                 (MENU_ANIM_FLAG_CHAR_CONFIRMED | MENU_ANIM_FLAG_WEAPON_CONFIRMED)) == MENU_ANIM_FLAG_CHAR_CONFIRMED) {
                anim = gSelectAnimations;
                anim->script = &gSelectP1Script[SELECT_P1_STEP_AFTER_WEAPON];
                anim->step = SELECT_P1_STEP_AFTER_WEAPON;
                anim->flags |= MENU_ANIM_FLAG_CHAR_CONFIRMED | MENU_ANIM_FLAG_WEAPON_CONFIRMED;
                anim->duration = MENU_ANIM_DURATION_HOLD;
                gSelectWeaponSlotP1 = SELECT_WEAPON_SLOT_KATZE;
            }
        }
        if (gSelectCharIndex[1] == SELECT_SLOT_KATZE) {
            if ((gSelectAnimations[MENU_ANIM_SLOT_P2].flags &
                 (MENU_ANIM_FLAG_CHAR_CONFIRMED | MENU_ANIM_FLAG_WEAPON_CONFIRMED)) == MENU_ANIM_FLAG_CHAR_CONFIRMED) {
                gSelectAnimations[MENU_ANIM_SLOT_P2].flags |=
                    MENU_ANIM_FLAG_CHAR_CONFIRMED | MENU_ANIM_FLAG_WEAPON_CONFIRMED;
                gSelectAnimations[MENU_ANIM_SLOT_P2].duration = MENU_ANIM_DURATION_HOLD;
                gSelectWeaponSlotP2 = SELECT_WEAPON_SLOT_KATZE;
            }
        }
    }
    if (gSelectTwoPlayer != 0) {
        if ((gSelectAnimations[MENU_ANIM_SLOT_HOST].flags & MENU_ANIM_HOST_CHARS_CONFIRMED) == 0 &&
            gSelectAnimations[MENU_ANIM_SLOT_P1].step >= SELECT_PLAYER_STEP_WAIT_WEAPON &&
#ifdef TARGET_PC
            (gSelectAnimations[MENU_ANIM_SLOT_P2].step == SELECT_PLAYER_STEP_WAIT_WEAPON ||
             (SELECT_HAS_BOSSES && gSelectAnimations[MENU_ANIM_SLOT_P2].step > SELECT_PLAYER_STEP_WAIT_WEAPON))) {
#else
            gSelectAnimations[MENU_ANIM_SLOT_P2].step == SELECT_PLAYER_STEP_WAIT_WEAPON) {
#endif
            gSelectAnimations[MENU_ANIM_SLOT_HOST].flags |= MENU_ANIM_HOST_CHARS_CONFIRMED;
            gSelectPhase = SELECT_PHASE_WEAPON;
#ifdef TARGET_PC
            if (SELECT_HAS_BOSSES) {
                TakeBossIconsAway();
            }
#endif
            if (gSelectWeaponSlotP1 == SELECT_WEAPON_SLOT_KATZE || gSelectWeaponSlotP2 == SELECT_WEAPON_SLOT_KATZE) {
                LoadTimGroup(gSelectKatzeTimGroup, 0);
            }
            if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0) {
                PlayCharacterSelectSound(SELECT_SOUND_WEAPON_CONFIRM);
            }
            if ((gSelectAnimations[MENU_ANIM_SLOT_P2].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0) {
                PlayCharacterSelectSound(SELECT_SOUND_WEAPON_CONFIRM);
            }
        }
        if (gSelectAnimations[MENU_ANIM_SLOT_P1].step == SELECT_P1_STEP_WAIT_HOST) {
            gSelectAnimations[MENU_ANIM_SLOT_HOST].flags |= MENU_ANIM_HOST_P1_WEAPON_DONE;
        }
        if ((gSelectAnimations[MENU_ANIM_SLOT_HOST].flags & MENU_ANIM_HOST_P2_WEAPON_DONE) == 0 &&
            gSelectAnimations[MENU_ANIM_SLOT_P1].step == SELECT_P1_STEP_WAIT_HOST &&
            gSelectAnimations[MENU_ANIM_SLOT_P2].step == SELECT_P2_STEP_WAIT_HOST) {
            gSelectAnimations[MENU_ANIM_SLOT_HOST].flags |= MENU_ANIM_HOST_P2_WEAPON_DONE;
            gSelectPhase = SELECT_PHASE_CONFIRMED;
        }
    } else {
        if ((gSelectAnimations[MENU_ANIM_SLOT_HOST].flags & MENU_ANIM_HOST_CHARS_CONFIRMED) == 0 &&
            gSelectAnimations[MENU_ANIM_SLOT_P1].step == SELECT_PLAYER_STEP_WAIT_WEAPON) {
            gSelectAnimations[MENU_ANIM_SLOT_HOST].flags |= MENU_ANIM_HOST_CHARS_CONFIRMED;
            gSelectPhase = SELECT_PHASE_WEAPON;
            if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0) {
                PlayCharacterSelectSound(SELECT_SOUND_WEAPON_CONFIRM);
            }
        }
        if (gSelectAnimations[MENU_ANIM_SLOT_P1].step == SELECT_P1_STEP_WAIT_HOST) {
            gSelectPhase = SELECT_PHASE_CONFIRMED;
            gSelectAnimations[MENU_ANIM_SLOT_HOST].flags |= MENU_ANIM_HOST_P1_WEAPON_DONE;
        }
    }
    if (gSelectCamSegment->length - 1 < gSelectCamSegmentFrame[0]) {
        gSelectCamSegmentFrame[0] = gSelectCamSegment->length - 1;
        if (gSelectCamPhase[0] == SELECT_CAM_2P_FADE_OUT || gSelectCamPhase[0] == SELECT_CAM_1P_FADE_OUT) {
            if (gSelectGameMode == SELECT_MODE_STORY || gSelectGameMode == SELECT_MODE_STORY_CHALLENGER ||
                gSelectGameMode == SELECT_MODE_SLASH) {
                result = 1;
            } else if (gSelectPhase != SELECT_PHASE_STAGE) {
                gSelectPhase = SELECT_PHASE_STAGE;
                if (gSelectStageIndex < 0) {
                    gSelectStageIndex = 0;
                }
                StartScreenFade(SCREEN_FADE_IN_FROM_WHITE_FAST);
            }
        }
    }
    camFrame = gSelectCamSegmentFrame[0];
    keyIndex = gSelectCamSegment->firstKey + camFrame;
    gCameraNode.localMatrix.t[0] = -gSelectCameraTrack[keyIndex].x;
    gCameraNode.localMatrix.t[1] = gSelectCameraTrack[keyIndex].y;
    gCameraNode.localMatrix.t[2] = -gSelectCameraTrack[keyIndex].z;
#ifdef TARGET_PC
    if (CharSelectLayoutMode() == CHAR_SELECT_LAYOUT_MODE2 && gSelectPhase != SELECT_PHASE_STAGE) {
        /* room for the two rows of icons: the figures seen from 1.3 times as far */
        gCameraNode.localMatrix.t[0] = gCameraNode.localMatrix.t[0] * 13 / 10;
        gCameraNode.localMatrix.t[1] = gCameraNode.localMatrix.t[1] * 13 / 10;
        gCameraNode.localMatrix.t[2] = gCameraNode.localMatrix.t[2] * 13 / 10;
    }
#endif
    gCameraNode.rotation.vx = gSelectCameraTrack[keyIndex].rotX;
    gCameraNode.rotation.vy = gSelectCameraTrack[keyIndex].rotY + ANGLE_HALF;
    gCameraNode.rotation.vz = gSelectCameraTrack[keyIndex].rotZ;
    gSelectCamSegmentFrame[0] = camFrame + 1;
    advance = 0;
    switch (gSelectCamPhase[0]) {
    case SELECT_CAM_CHAR_SELECT:
        if (gSelectAnimations[MENU_ANIM_SLOT_HOST].clipIndex == SELECT_CLIP_HOST_PRESENT_P1 &&
            gSelectAnimations[MENU_ANIM_SLOT_HOST].timer >= 25) {
            advance = 1;
        }
        if (gSelectAnimations[MENU_ANIM_SLOT_HOST].clipIndex == SELECT_CLIP_HOST_PRESENT_P2 &&
            gSelectAnimations[MENU_ANIM_SLOT_HOST].timer >= 5) {
            gSelectCamSegmentFrame[0] = 0;
            gSelectCamPhase[0] = SELECT_CAM_P2_WEAPON;
            gSelectCamSegment += 3;
            advance = 0;
        }
        break;
    case SELECT_CAM_P1_WEAPON:
        if (gSelectAnimations[MENU_ANIM_SLOT_P1].clipIndex == SELECT_CLIP_P1_TAKE_WEAPON) {
            if (gSelectTwoPlayer == 0 || gSelectCharIndex[1] == SELECT_SLOT_KATZE) {
                gSelectCamSegmentFrame[0] = 0;
                gSelectCamPhase[0] = SELECT_CAM_1P_OUTRO_WAIT;
                gSelectCamSegment++;
                advance = 0;
            } else {
                advance = 1;
            }
        }
        break;
    case SELECT_CAM_TO_P2_WEAPON:
        if (gSelectAnimations[MENU_ANIM_SLOT_HOST].clipIndex == SELECT_CLIP_HOST_PRESENT_P2 &&
            gSelectAnimations[MENU_ANIM_SLOT_HOST].timer >= 5) {
            advance = 1;
        }
        break;
    case SELECT_CAM_P2_WEAPON:
        if (gSelectAnimations[MENU_ANIM_SLOT_P2].clipIndex == SELECT_CLIP_P2_TAKE_WEAPON) {
            advance = 1;
        }
#ifdef TARGET_PC
        if (SelectedBoss(1) != NULL && gSelectAnimations[MENU_ANIM_SLOT_P2].step >= SELECT_P2_STEP_WAIT_HOST) {
            advance = 1; /* takes none */
        }
#endif
        break;
    case SELECT_CAM_2P_OUTRO_WAIT:
        if (gSelectAnimations[MENU_ANIM_SLOT_HOST].clipIndex == SELECT_CLIP_HOST_2P_OUTRO) {
            StartScreenFade(SCREEN_FADE_OUT_TO_WHITE_SLOW);
            advance = 1;
        }
        break;
    case SELECT_CAM_2P_FADE_OUT:
        if (gSelectPhase < SELECT_PHASE_STAGE) {
            UpdateAndDrawScreenFade();
        }
        break;
    case SELECT_CAM_1P_OUTRO_WAIT:
        if (gSelectAnimations[MENU_ANIM_SLOT_HOST].clipIndex == SELECT_CLIP_HOST_1P_OUTRO) {
            StartScreenFade(SCREEN_FADE_OUT_TO_WHITE_SLOW);
            advance = 1;
        }
        break;
    case SELECT_CAM_1P_FADE_OUT:
        if (gSelectPhase < SELECT_PHASE_STAGE) {
            UpdateAndDrawScreenFade();
        }
        if (gSelectCharIndex[1] == SELECT_SLOT_KATZE) {
            gSelectCamSegmentFrame[0] = gSelectCamSegment->length;
        }
        break;
    }
    if (advance != 0) {
        gSelectCamSegmentFrame[0] = 0;
        gSelectCamSegment++;
        gSelectCamPhase[0]++;
    }
    BuildNegatedNodeRotation(&gCameraNode);
    UpdateAspectCorrectedCameraMatrix();
    RebuildLightDirectionMatrix(&gLightSlots[LIGHT_SLOT_P1]);
    RebuildLightDirectionMatrix(&gLightSlots[LIGHT_SLOT_P2]);
    if (gSelectPhase < SELECT_PHASE_STAGE) {
#ifdef TARGET_PC
        HoldBossWeapon(0);
        HoldBossWeapon(1);
        if (SELECT_HAS_BOSSES || gSelectCharIndex[0] != SELECT_SLOT_KATZE) {
#else
        if (gSelectCharIndex[0] != SELECT_SLOT_KATZE) {
#endif
            UpdateAndEnqueueFighterPose(MENU_ANIM_SLOT_P1, FIGHTER_POSE_MODE_MENU_SHOWCASE, &position.vx,
                                        (PoseAngles *)&rotation, 0, 0);
        }
        if (gSelectTwoPlayer != 0) {
#ifdef TARGET_PC
            if (gSelectCharIndex[1] != -1 && (SELECT_HAS_BOSSES || gSelectCharIndex[1] != SELECT_SLOT_KATZE)) {
#else
            if (gSelectCharIndex[1] != -1 && gSelectCharIndex[1] != SELECT_SLOT_KATZE) {
#endif
                UpdateAndEnqueueFighterPose(MENU_ANIM_SLOT_P2, FIGHTER_POSE_MODE_MENU_SHOWCASE, &position.vx,
                                            (PoseAngles *)&rotation, 0, 0);
            }
        }
        UpdateAndEnqueueFighterPose(MENU_ANIM_SLOT_HOST, FIGHTER_POSE_MODE_MENU_SHOWCASE, &position.vx,
                                    (PoseAngles *)&rotation, 0, 0);
        EnqueueSelectAuxShadows();
        RebuildFighterClothIfDirty(0);
        if (gSelectTwoPlayer != 0) {
            RebuildFighterClothIfDirty(1);
        }
        ResetClothWindWithJitter();
        UpdateAllFighterCloth();
        UpdateAndDrawBillboardEffects();
        if (gSelectAnimations[MENU_ANIM_SLOT_HOST].clipIndex == SELECT_CLIP_HOST_HOLD_P1_WEAPON) {
            gSelectWeaponAttach[0] |= SELECT_WEAPON_FROM_HOST;
        }
        if (gSelectAnimations[MENU_ANIM_SLOT_HOST].clipIndex == SELECT_CLIP_HOST_HOLD_P2_WEAPON) {
            gSelectWeaponAttach[1] |= SELECT_WEAPON_FROM_HOST;
        }
        if (gSelectAnimations[MENU_ANIM_SLOT_P1].clipIndex == SELECT_CLIP_P1_TAKE_WEAPON &&
            gSelectAnimations[MENU_ANIM_SLOT_P1].timer == 0x13) {
            gSelectWeaponAttach[0] |= SELECT_WEAPON_IN_HAND;
        }
        if (gSelectAnimations[MENU_ANIM_SLOT_P2].clipIndex == SELECT_CLIP_P2_TAKE_WEAPON &&
            gSelectAnimations[MENU_ANIM_SLOT_P2].timer == 0x11) {
            gSelectWeaponAttach[1] |= SELECT_WEAPON_IN_HAND;
        }
        player = 0;
        p1Weapon = gSelectSlotToWeapon[gSelectWeaponSlotP1];
        gSelectWeaponNodes[0].meshIndex = p1Weapon;
        p2Weapon = gSelectSlotToWeapon[gSelectWeaponSlotP2];
        gSelectWeaponShadows[0].meshIndex = p1Weapon + SELECT_WEAPON_SLOT_COUNT;
        gSelectWeaponNodes[1].meshIndex = p2Weapon;
        gSelectWeaponShadows[1].meshIndex = p2Weapon + SELECT_WEAPON_SLOT_COUNT;
        do {
            shown = 1;
            weaponNode = &gSelectWeaponNodes[player];
            switch (gSelectWeaponAttach[player]) {
            default:
                shown = 0;
                break;
            case SELECT_WEAPON_FROM_HOST:
                weaponNode->rotation.vx = 0;
                weaponNode->rotation.vy = 0;
                weaponNode->rotation.vz = 0;
                weaponNode->localMatrix.t[0] = 0;
                weaponNode->localMatrix.t[1] = 0;
                weaponNode->localMatrix.t[2] = 0;
                weaponNode->parent = &gSelectAuxParts[FIGHTER_NODE_RIGHT_HAND];
                break;
            case SELECT_WEAPON_ATTACHED:
                if (player == 0) {
                    hand = &gSelectFighterParts[0][FIGHTER_NODE_RIGHT_HAND];
                    weaponNode->rotation.vx = 0x32;
                    weaponNode->rotation.vy = 0x2d;
                    weaponNode->rotation.vz = 0x858;
                    weaponNode->localMatrix.t[0] = -59;
                    weaponNode->localMatrix.t[1] = 0x8e;
                    weaponNode->localMatrix.t[2] = 0xc3;
                } else {
                    hand = &gSelectFighterParts[1][FIGHTER_NODE_RIGHT_HAND];
                    weaponNode->rotation.vx = -58;
                    weaponNode->rotation.vy = -61;
                    weaponNode->rotation.vz = 0x7c7;
                    weaponNode->localMatrix.t[0] = 7;
                    weaponNode->localMatrix.t[1] = 0x43;
                    weaponNode->localMatrix.t[2] = 0x149;
                }
                weaponNode->parent = hand;
                break;
            }
#ifdef TARGET_PC
            if (SelectedBoss(player) != NULL) {
                shown = 0;
            }
#endif
            if (shown != 0) {
                weaponNode->matrixState = SCENE_MATRIX_DIRTY;
                UpdateNodeWorldMatrix(weaponNode);
                shadowNode = &gSelectWeaponShadows[player];
                *gRenderQueueCursor++ = weaponNode;
                gSelectWeaponShadows[player].matrixState = SCENE_MATRIX_DIRTY;
                UpdateNodeWorldMatrix(shadowNode);
                *gRenderQueueCursor++ = shadowNode;
            }
            ++player;
        } while (player < 2);
    }
    if (result != 0) {
        return result;
    }
    if (gSelectShownPhase != gSelectPhase) {
        gSelectShownPhase = gSelectPhase;
    }
    switch (gSelectShownPhase) {
    case SELECT_PHASE_CHARACTER:
        p1Value = gSelectCharIndex[0];
        p1Chosen = gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_CHAR_CONFIRMED;
        if (p1Chosen != 0) {
            p1Value |= 0x10000;
        }
        p2Value = gSelectCharIndex[1];
        if ((gSelectAnimations[MENU_ANIM_SLOT_P2].flags & MENU_ANIM_FLAG_CHAR_CONFIRMED) != 0) {
            p2Value |= 0x10000;
        }
        if (gSelectTwoPlayer == 0) {
            p2Value = -1;
        }
        if ((unsigned int)(gSelectGameMode - SELECT_MODE_POV_VS) < 2) {
            if (p1Chosen == 0) {
                p2Value = 0xffff;
            } else {
                p2Value += 7;
            }
        }
        UpdateAndDrawSelectScreenUi(SELECT_UI_CHARACTER, p1Value, p2Value);
        break;
    case SELECT_PHASE_WEAPON:
        p1Value = gSelectSlotToWeapon[gSelectWeaponSlotP1];
        p2Value = gSelectSlotToWeapon[gSelectWeaponSlotP2];
        if (gSelectTwoPlayer == 0) {
            p2Value = -1;
        }
        if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0) {
            UpdateAndDrawWeaponConfirmStamp(0);
        }
        if (gSelectTwoPlayer != 0 &&
            (gSelectAnimations[MENU_ANIM_SLOT_P2].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) != 0) {
            UpdateAndDrawWeaponConfirmStamp(1);
        }
        UpdateAndDrawSelectScreenUi(SELECT_UI_WEAPON, p1Value, p2Value);
        break;
    case SELECT_PHASE_CONFIRMED:
        break;
    case SELECT_PHASE_STAGE:
        UpdateAndDrawScreenFade();
#ifdef TARGET_PC
        if (SELECT_HAS_BOSSES) {
            MoveImage16(960, 200, 64, 2, sUnderBossColours, 0); /* the arena names' colours, which a boss's cover */
            DrawSync(0);
        }
#endif
        gSelectStageIndex = UpdateAndDrawSelectScreenUi(
            SELECT_UI_STAGE, (gSelectGameMode << 8) | (unsigned char)gSelectStageIndex, gSelectStageSubState);
        break;
    }
    return result;
}

/* Interprets one tick of a select-screen showcase bytecode stream (flag waits,
 * character-indexed pose clips, loops, and pose holds) for the given fighter slot. */
void UpdateMenuAnimScript(int slot, int twoPlayer)
{
    struct MenuAnimState *anim;
    int running;
    int resetTimer;
    short cmd;
    int opcode;
    int value;

    anim = &gSelectAnimations[slot];
    anim->timer++;
    if (anim->duration > 0 && anim->duration != anim->timer) {
        return;
    }

    running = 1;
    resetTimer = 1;
    do {
        cmd = *anim->script;
        if (cmd & MENU_ANIM_OP_MASK) {
            opcode = (cmd >> 8) & 0x7f;
            cmd &= 0xff;
            switch (opcode) {
            case MENU_ANIM_OP_WAIT_FLAG_LOOP:
                if ((anim->flags >> cmd) & 1) {
                    anim->script++;
                    anim->step++;
                } else {
                    running = 0;
                }
                break;
            case MENU_ANIM_OP_WAIT_FLAG_HOLD:
                if ((anim->flags >> cmd) & 1) {
                    anim->script++;
                    anim->step++;
                } else {
                    running = 0;
                    resetTimer = 0;
                    anim->timer--;
                }
                break;
            case MENU_ANIM_OP_HALT:
                running = 0;
                resetTimer = 0;
                anim->timer--;
                break;
            case MENU_ANIM_OP_PLAY_CHAR_CLIP:
                value = GetFighterCharacterId(slot);
#ifdef TARGET_PC
                if (slot != MENU_ANIM_SLOT_HOST && SelectedBoss(slot) != NULL) {
                    value = SelectedBoss(slot)->clipSet;
                }
#endif
                if (value >= PLAYABLE_CHARACTER_COUNT * 2) {
                    anim->duration = MENU_ANIM_DURATION_HOLD;
                    anim->startFrame = 0;
                    anim->script++;
                    anim->step++;
                } else {
                    if (value >= PLAYABLE_CHARACTER_COUNT) {
                        value -= PLAYABLE_CHARACTER_COUNT;
                    }
                    cmd += value * 4;
                    anim->clipIndex = cmd;
                    anim->startFrame = gMenuAnimClips[cmd].startFrame;
                    anim->duration = gMenuAnimClips[cmd].duration;
                    running = 0;
                    anim->script++;
                    anim->step++;
                }
                break;
            case MENU_ANIM_OP_BRANCH_MODE:
                if (twoPlayer != 0) {
                    value = cmd & 0xf;
                } else {
                    value = (cmd >> 4) & 0xf;
                }
                if (value & 8) {
                    value |= -16;
                }
                anim->script += value + 1;
                anim->step += value + 1;
                break;
            case MENU_ANIM_OP_BRANCH_COND:
                value = 0;
                switch ((cmd >> 4) & 0xf) {
                case MENU_ANIM_COND_P1_WEAPON_UNCONFIRMED:
                    if ((gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_WEAPON_CONFIRMED) == 0) {
                        value = 1;
                    }
                    break;
                case MENU_ANIM_COND_P2_IS_KATZE:
                    if (gSelectCharIndex[1] == SELECT_SLOT_KATZE) {
                        value = 1;
                    }
                    break;
                }
                if (value != 0) {
                    value = cmd & 0xf;
                    anim->script += value + 1;
                    anim->step += value + 1;
                } else {
                    anim->script++;
                    anim->step++;
                }
                break;
            case MENU_ANIM_OP_JUMP:
                if (cmd & 0x80) {
                    cmd |= 0xff00;
                }
                anim->script += cmd + 1;
                anim->step += cmd + 1;
                break;
            case MENU_ANIM_OP_NOP:
                anim->script++;
                anim->step++;
                break;
            }
#ifdef TARGET_PC
        } else if ((cmd == SELECT_CLIP_P1_TAKE_WEAPON || cmd == SELECT_CLIP_P2_TAKE_WEAPON) &&
                   slot != MENU_ANIM_SLOT_HOST && SelectedBoss(slot) != NULL) {
            /* a boss has its own weapon already: no taking one */
            anim->script++;
            anim->step++;
            anim->duration = MENU_ANIM_DURATION_HOLD;
            running = 0;
#endif
        } else {
            anim->clipIndex = cmd;
            anim->startFrame = gMenuAnimClips[cmd].startFrame;
            running = 0;
            anim->duration = gMenuAnimClips[cmd].duration;
            anim->script++;
            anim->step++;
        }
    } while (running != 0);

    if (resetTimer != 0) {
        anim->timer = 0;
    }
}

#ifdef TARGET_PC
/* A side's fighter with the bosses or the opposite costumes to choose from: one the screen's cache doesn't hold is
 * read at once, the music playing on. */
static void LoadSelectFighter(int side)
{
    int characterId = gSelectSlotToCharacter[gSelectCharIndex[side]];
    const BossSelectInfo *boss = SelectedBoss(side);
    struct SceneNode *parts;
    int modelId;

    if (gSelectCharIndex[side] >= SELECT_ROW_SLOTS && boss == NULL) {
        return; /* Katze where the disc's own game hides him */
    }
    modelId = SelectFighterModelId(side, characterId, gSelectCostumeBank);
    gCharacterFilesAtOnce = 1;
    parts = gSelectFighterParts[side] = LoadSingleFighterSlot(side, modelId, WEAPON_ID_NONE, 0, 0, 0);
    gCharacterFilesAtOnce = 0;
    if (boss == NULL) {
        parts[FIGHTER_NODE_RIGHT_HAND].modelSlot = SELECT_HAND_MODEL_SLOT;
        parts[FIGHTER_NODE_LEFT_HAND].modelSlot = SELECT_HAND_MODEL_SLOT;
        parts[FIGHTER_NODE_RIGHT_HAND].meshIndex = characterId * 2;
        parts[FIGHTER_NODE_LEFT_HAND].meshIndex = characterId * 2 + 1;
        return;
    }
    parts[FIGHTER_NODE_LEFT_HAND].modelSlot = side + MODEL_SLOT_P1_FIGHTER;
    parts[FIGHTER_NODE_LEFT_HAND].meshIndex = BossMeshLoaded(side, boss->leftHand) ? boss->leftHand : SCENE_MESH_NONE;
    parts[FIGHTER_NODE_RIGHT_HAND].modelSlot = side + MODEL_SLOT_P1_FIGHTER;
    parts[FIGHTER_NODE_RIGHT_HAND].meshIndex =
        BossMeshLoaded(side, boss->rightHand) ? boss->rightHand : SCENE_MESH_NONE;
}

void ToggleSelectCostume(int side)
{
    int characterId;

    if (!PC_COSTUMES || gSelectPhase != SELECT_PHASE_CHARACTER) {
        return;
    }
    if (side == 0 && gSelectGameMode == SELECT_MODE_PRACTICE &&
        (gSelectAnimations[MENU_ANIM_SLOT_P1].flags & MENU_ANIM_FLAG_CHAR_CONFIRMED) != 0) {
        side = 1; /* the first pad chooses the other fighter too */
    }
    if ((side == 1 && gSelectTwoPlayer == 0) || (gSelectAnimations[side].flags & MENU_ANIM_FLAG_CHAR_CONFIRMED) != 0 ||
        (unsigned int)gSelectCharIndex[side] >= SELECT_ROW_SLOTS) {
        return;
    }
    characterId = gSelectSlotToCharacter[gSelectCharIndex[side]];
    sOtherCostume[side][characterId] ^= 1;
    sLastToggler[characterId] = side;
    DrawSync(0);
    FreeFighterClothSlot(side);
    ReloadSelectFighterModels(side == 0, side == 1);
    SetFighterClothDirty(side, 1);
    RebuildFighterClothIfDirty(side);
    UpdateAllFighterCloth();
    DrawSync(0);
    PlayCharacterSelectSound(SELECT_SOUND_CURSOR);
}
#endif

int ReloadSelectFighterModels(int reloadP1, int reloadP2)
{
    int handMesh;
    int modelId;
    struct SceneNode *parts;

#ifdef TARGET_PC
    if (PC_COSTUMES || PC_BOSSES) {
        DrawSync(0);
        if (reloadP1) {
            LoadSelectFighter(0);
        }
        if (reloadP2 && gSelectTwoPlayer && gSelectCharIndex[1] >= 0) {
            LoadSelectFighter(1);
        }
        return 0;
    }
#endif
    if (reloadP1 || (reloadP2 && gSelectTwoPlayer))
        DrawSync(0);

    if (reloadP1 && gSelectCharIndex[0] != SELECT_SLOT_KATZE) {
        modelId = gSelectSlotToCharacter[gSelectCharIndex[0]];
        modelId += gSelectCostumeBank * PLAYABLE_CHARACTER_COUNT;
        parts = gSelectFighterParts[0] = LoadSingleFighterSlot(0, modelId, WEAPON_ID_NONE, 0, 0, 0);
        parts[FIGHTER_NODE_RIGHT_HAND].modelSlot = SELECT_HAND_MODEL_SLOT;
        parts[FIGHTER_NODE_LEFT_HAND].modelSlot = SELECT_HAND_MODEL_SLOT;
        handMesh = (modelId % PLAYABLE_CHARACTER_COUNT) * 2;
        parts[FIGHTER_NODE_RIGHT_HAND].meshIndex = handMesh;
        parts[FIGHTER_NODE_LEFT_HAND].meshIndex = handMesh + 1;
    }

    if (reloadP2 && gSelectTwoPlayer && gSelectCharIndex[1] != SELECT_SLOT_KATZE) {
        modelId = gSelectSlotToCharacter[gSelectCharIndex[1]];
        modelId += gSelectCostumeBank * PLAYABLE_CHARACTER_COUNT;
        parts = gSelectFighterParts[1] = LoadSingleFighterSlot(1, modelId, WEAPON_ID_NONE, 0, 0, 0);
        parts[FIGHTER_NODE_RIGHT_HAND].modelSlot = SELECT_HAND_MODEL_SLOT;
        parts[FIGHTER_NODE_LEFT_HAND].modelSlot = SELECT_HAND_MODEL_SLOT;
        handMesh = (modelId % PLAYABLE_CHARACTER_COUNT) * 2;
        parts[FIGHTER_NODE_RIGHT_HAND].meshIndex = handMesh;
        parts[FIGHTER_NODE_LEFT_HAND].meshIndex = handMesh + 1;
    }
    /* Original: non-void return with no return statement preserves register allocation */
}

unsigned int *LoadSelectAuxModel(unsigned int *cursor)
{
    unsigned int *result;
    struct SceneNode *parts;
    struct SceneNode *shadows;
    int i;
    int status;

    result = LoadCharacterArchive(cursor, MENU_ANIM_SLOT_HOST, CHAR_ARCHIVE_SELECT_HOST, SELECT_HOST_MODEL_SLOT,
                                  SELECT_HOST_SHADOW_SLOT, &status);
    SetupFighterSkeletonAndModel(MENU_ANIM_SLOT_HOST, CHAR_ARCHIVE_SELECT_HOST, &gSelectAuxParts[1],
                                 SELECT_HOST_MODEL_SLOT);
    parts = gSelectAuxParts;
    shadows = gSelectAuxShadows;
    parts[1].parent = parts;
    parts->rotOrder = SCENE_ROT_ORDER_FAST;
    parts->parent = 0;
    InitFighterShadowParts(&parts[1], shadows, SELECT_HOST_SHADOW_SLOT);
    for (i = SELECT_AUX_PART_COUNT - 1; i >= 0; i--) {
        gSelectAuxParts[i].lightSlot = LIGHT_SLOT_P1;
    }
    return result;
}

struct SceneNode *GetSelectAuxModelParts(void)
{
    return gSelectAuxParts;
}

MATRIX **GetSelectAuxMatrixTable(void)
{
    return gSelectAuxMatrixTable;
}

void EnqueueSelectAuxShadows(void)
{
    struct SceneNode *node;

    node = gSelectAuxShadows;
    while (node->meshIndex != SCENE_MESH_NONE) {
        *gRenderQueueCursor++ = node;
        node++;
    }
}

/* The first 17 entries of gAnimToSkeletonJointMap again:
 * skeleton joint i takes pose joint gShowcaseBoneOrder[i - 1]. */
int gShowcaseBoneOrder[17] = { 8, 9, 14, 15, 16, 17, 10, 11, 12, 13, 1, 2, 3, 4, 5, 6, 7 };

void ApplyMenuShowcasePose(int slot, struct SceneNode *parts)
{
    int yaw, radius;
    int cosineProduct;
    int i;
    PoseAngles pose[18];
    SVECTOR jointAngles;
    PoseAngles *decodedPose;

    DecodePoseFrame(gSelectAnimations[slot].startFrame + gSelectAnimations[slot].timer, pose, POSE_DECODE_WORK);
    decodedPose = pose;
    switch (slot) {
    case MENU_ANIM_SLOT_P1:
        parts[0].rotation.vx = 0;
        parts[0].rotation.vy = 0;
        parts[0].rotation.vz = 0;
        parts[0].localMatrix.t[0] = 900;
        parts[0].localMatrix.t[1] = 0;
        parts[0].localMatrix.t[2] = 900;
        parts[0].matrixState = SCENE_MATRIX_DIRTY;
        break;
    case MENU_ANIM_SLOT_P2:
        parts[0].localMatrix.t[0] = -900;
        parts[0].rotation.vx = 0;
        parts[0].rotation.vy = 0;
        parts[0].rotation.vz = 0;
        parts[0].localMatrix.t[1] = 0;
        parts[0].localMatrix.t[2] = 900;
        parts[0].matrixState = SCENE_MATRIX_DIRTY;
        break;
    case MENU_ANIM_SLOT_HOST:
        parts[0].rotation.vx = 0;
        parts[0].rotation.vy = 0;
        parts[0].rotation.vz = 0;
        parts[0].localMatrix.t[0] = 0;
        parts[0].localMatrix.t[1] = 0;
        parts[0].localMatrix.t[2] = 0;
        parts[0].matrixState = SCENE_MATRIX_DIRTY;
        break;
    }
    /* pose[0] stores root (height, yaw, radius); pose[1..17] store joint angles. */
    yaw = decodedPose->y;
    radius = decodedPose->z;
    parts[1].rotation.vx = 0;
    parts[1].rotation.vy = 0;
    parts[1].rotation.vz = 0;
    parts[1].localMatrix.t[0] = (rsin(yaw) * radius) >> 12;
    parts[1].localMatrix.t[1] = -decodedPose->x;
    cosineProduct = rcos(yaw) * radius;
    parts[1].matrixState = SCENE_MATRIX_DIRTY;
    parts[1].localMatrix.t[2] = -(cosineProduct >> 12);
    for (i = 1; i < 18; ++i) {
        jointAngles.vx = decodedPose[gShowcaseBoneOrder[i - 1]].x;
        jointAngles.vy = -decodedPose[gShowcaseBoneOrder[i - 1]].y;
        jointAngles.vz = -decodedPose[gShowcaseBoneOrder[i - 1]].z;
#ifdef VERSION_JP
        BuildRotMatrixZYX(&jointAngles, &parts[i + 1].localMatrix);
#else
        BuildRotationMatrixFast(&jointAngles, &parts[i + 1].localMatrix);
#endif
        parts[i + 1].matrixState = SCENE_MATRIX_LOCAL_PRECOMPUTED;
    }
}

void FinalizeCharacterWeaponSelect(int *p1CharacterId, int *p2CharacterId, int *p1WeaponId, int *p2WeaponId)
{
    DrawSync(0);
    *p1CharacterId = gSelectSlotToCharacter[gSelectCharIndex[0]];
    *p2CharacterId = gSelectSlotToCharacter[gSelectCharIndex[1]];
    *p1WeaponId = gSelectSlotToWeapon[gSelectWeaponSlotP1];
    *p2WeaponId = gSelectSlotToWeapon[gSelectWeaponSlotP2];
    if (IsCharFogSlotActive(0) || IsCharFogSlotActive(1)) {
        InvalidateArenaGroup(ARENA_GROUP_P1_CHARACTER);
        InvalidateArenaGroup(ARENA_GROUP_P2_CHARACTER);
        ReloadSelectFighterModels(1, 1);
    }
    ClearCachedResources();
    SetFighterClothDirty(0, 1);
    SetFighterClothDirty(1, 1);
    SetRendererDaytime(GetDaytimeOption());
}

int GetSelectedStageIndex(void)
{
    int stageIndex;

    stageIndex = gSelectStageIndex;
    if (stageIndex < 0) {
        stageIndex = -1;
    }
    return stageIndex;
}

void SetDefaultSelectIndices(int characterId, int weaponId)
{
    int charSlot;
    int weaponSlot;

    for (charSlot = 0; charSlot < PLAYABLE_CHARACTER_COUNT; charSlot++) {
        if (gSelectSlotToCharacter[charSlot] == characterId) {
            break;
        }
    }
    if (charSlot == PLAYABLE_CHARACTER_COUNT) {
        TriggerDebugTrap();
    }
    gDefaultSelection[0][0] = charSlot;

    for (weaponSlot = 0; weaponSlot < SELECT_WEAPON_SLOT_COUNT; weaponSlot++) {
        if (gSelectSlotToWeapon[weaponSlot] == weaponId) {
            break;
        }
    }
    if (weaponSlot == SELECT_WEAPON_SLOT_COUNT) {
        TriggerDebugTrap();
    }
    gDefaultSelection[0][1] = weaponSlot;
}
