# Kept compiler constructs

The original's code has constructs that plain C would not write. Each one below is in the source
because the original's bytes need it: written in its plain form, it compiles to different code. The
first list says what each is and why; the second keeps the few where the cause, or whether the
authors wrote it so, is not established.

52 constructs in 37 routines: 46 whose cause is established and 6 whose cause is not.

## What the original has, and why

The original's frame keeps room for a local that no instruction touches: the source declares the local and does not use it. (21)

- `src/cloth.c`, `SolveFighterClothLinks`: `unsigned char unused[8];`
  An 8-byte local is declared and unused to hold the original's 40-byte frame (without it the frame shrinks to 32 bytes and 8 stack offsets shift).
- `src/cloth.c`, `StepFighterClothModel`: `unsigned char unused[8];`
  An 8-byte local is declared and unused to hold the original 120-byte frame, and if (distStart >= radius) continue; is repeated at the end of both arms of the square-root branch because hoisting one check after the if/else swaps the hoisted constants 3 and -2 between $s5 and $s6 across all three builds.
- `src/cloth.c`, `StepStageClothModel`: `unsigned char unused[8];`
  An 8-byte local is declared and unused to hold the original 112-byte frame, and if (distStart >= radius) continue; is repeated at the end of both arms of the square-root branch because hoisting one check after the if/else swaps the hoisted constants -2 and 22 between $s4 and $s5 across all three builds.
- `src/effect.c`, `UpdateStage4LightGlow`: `unsigned char unused[16];`
  A 16-byte local, declared and unused.
- `src/fighter.c`, `CanClimbRecordedLedge`: `unsigned char unused[16];`
  A 16-byte aggregate local (unsigned char unused[16]) is declared and unused; without it, GCC 2.7.2 at -O2 shrinks the frame from 72 to 56 bytes and shifts all 20 stack offsets across SCUS, SLPM and SCES.
- `src/main_menu_ui.c`, `UpdateAndDrawMainMenu`: `DRAWENV env;`; `RECT window;`
  RECT window and DRAWENV env are declared and unused to hold the original's 152-byte frame, and the guard on analog and MAIN_MENU_ITEM_ANALOG compiles to nothing outside Japan where analog is always false.
- `src/model_table.c`, `DrawBillboardQuadNode`: `SVECTOR unused;`
  SVECTOR unused is declared and unused to hold Japan's 88-byte frame (without it the frame shrinks to 80 bytes and 20 stack offsets shift).
- `src/movie.c`, `CleanupMoviePlayback`: `RECT screen;`
  RECT screen is used by ClearImage in the USA and Europe builds and declared unused in Japan, where the original keeps a 32-byte frame with 8 untouched stack bytes; guarding the declaration under #ifndef VERSION_JP shrinks Japan's frame to 24 bytes and differs in 4 of 21 rows because GCC 2.7.2 at -O2 still allocates a stack slot for an unused aggregate local.
- `src/movie.c`, `RunMoviePlaybackLoop`: `unsigned char unused[8];`
  An 8-byte local (unsigned char unused[8]) is declared and unused in Japan's RunMoviePlaybackLoop; removing it shrinks the original 64-byte frame to 56 bytes and shifts stack offsets across SLPM because GCC 2.7.2 at -O2 reserves a stack slot for an unused aggregate local (the other 8 untouched bytes belong to the compiler's folded division by 2 in DecDCTout).
- `src/opening_demo.c`, `OpeningDemoScriptNoOp`: `unsigned char unused[8];`
  An 8-byte local, declared and unused.
- `src/ribbon_trail.c`, `InterpolateRibbonMidpoint`: `unsigned char unused[24];`
  A 24-byte local, declared and unused.
- `src/sound.c`, `RequestSoundBankLoad`: `unsigned char unused[16];`
  A 16-byte local is declared and unused to hold the original's 40-byte frame, and the weapon-pair lookup jumps to its load handler with goto foundPair because no structured form can place that block between SOUND_LOAD_LINK_LOBBY and SOUND_LOAD_SLASH_MODE while keeping the original's unfilled dialogue-branch delay slot.
- `src/splash.c`, `PlayBootSplashScreen`: `unsigned char unused[24];`
  A 24-byte local, declared and unused.
- `src/story_cutscene.c`, `ApplyCutsceneFighterPose`: `FighterPose pose;`
  FighterPose pose, a 108-byte local, declared and unused.
- `src/story_cutscene.c`, `InitStoryCutscene`: `unsigned char unused[48];`
  A 48-byte local, declared and unused.
- `src/story_slideshow.c`, `InitStorySlideshow`: `unsigned char unused[8];`
  An 8-byte local, declared and unused.
- `src/tim.c`, `LoadTimGroup`: `TextureInfo info;`
  TextureInfo info (32 bytes) is declared and unused to hold the original's 72-byte frame (without it the frame shrinks to 40 bytes and 10 stack offsets shift).
- `src/tim.c`, `LoadTimGroupWithOffset`: `TextureInfo info;`
  TextureInfo info (32 bytes) is declared and unused to hold the original's 80-byte frame (without it the frame shrinks to 48 bytes and 14 stack offsets shift).
- `src/tim.c`, `LoadTimGroupWithSeparateOffsets`: `TextureInfo info;`
  TextureInfo info (32 bytes) is declared and unused to hold the original's 88-byte frame (without it the frame shrinks to 56 bytes and 20 stack offsets shift).
- `src/weather.c`, `UpdateAndDrawSnow`: `unsigned char unused[384];`
  The 384-byte unused array holds the original's 472-byte stack frame (88 bytes without it, shifting 30 stack offsets), and gte_stszotz is the SDK GTE macro for reading screen Z depth rather than a compiler barrier.

Both arms of a test are the same statements: the compiler keeps one copy of them and the test before it. (1)

- `src/pad.c`, `PollControllers`: `if (analogMode) input.type[port] = PAD_TYPE_DIGITAL; else input.type[port] = PAD_TYPE_DIGITAL;`
  In the USA and Europe builds the original tests analogMode where both arms set input.type[port] to PAD_TYPE_DIGITAL, and the zero it gave analogMode is still loaded into a register that nothing reads; what told the arms apart is not known.

A loop that runs once whose body alone compiles differently; kept because the target bytes require the loop structure, without claiming whether the original source wrote the loop explicitly or expanded a macro. (2)

- `src/model_table.c`, `SetMeshTexturedPrimsSemiTrans`: `do {`
  A single-pass loop wraps the mesh walk because only a loop statement emits the loop-boundary marker that both sets the prologue schedule and raises the register-allocation weight of mesh above the constant minus one.
- `src/stage_moat.c`, `ConfigureSemiTransQuadPrims`: `do {`
  A single-pass loop wraps the mesh walk because only a loop statement emits the loop-boundary marker that both sets the prologue schedule and raises the register-allocation weight of the primitive-size table address above meshIndex.

A jump the original takes where every loop and conditional tried compiles differently. (14)

- `src/combat_event.c`, `SolveBallisticJumpVelocity`: `goto output;`
  The non-negative discriminant branch jumps over the trailing speed clamp with goto output so that three copies of the clamp stay separate through global register allocation, lowering the allocation weight of dx and dz below gravity before post-reload cross-jumping collapses them into the single clamp in the binary.
- `src/combat_hit.c`, `UpdateBladeLockInput`: `goto sidestep_left;`
  The goto sidestep_left is the original's own branch: it tests PADLup on the held buttons it already has and jumps straight into the sidestep, while the path that falls through loads the held buttons again and tests PADLup a second time.
- `src/lib/c2/sprintf.c`, `sprintf`: `goto do_dec;`; `goto do_hex;`; `goto do_upper_hex;`; `goto done;`; `goto next_mod;` (2 places); `goto reswitch;`
  The seven gotos (next_mod twice, reswitch, do_dec, do_upper_hex, do_hex, and done) are this formatter's jumps within and out of the conversion switch, and every structured form tried compiles differently.
- `src/movie.c`, `UploadMovieFrameSlices`: `goto next_slice;`
  The slice upload loop repeats with goto next_slice because the loop optimizer hoists the image buffer index shift out of any structured for, while or do-while loop, whereas the original computes that shift on every iteration.
- `src/point_light.c`, `UpdatePointLight`: `goto disable;`
  A target within the delta range but farther than POINT_LIGHT_MAX_RANGE_SQ jumps to the disable step with goto disable, where every structured form tried compiles differently on all three builds.
- `src/pose_stream.c`, `DecodePoseFrame`: `goto decode;`
  The keyframe seek path jumps over the cache-resume block into the delta loop with goto decode because no structured conditional places the seek block before a single shared resume block without either repeating a cache-slot test or duplicating copy loops that post-reload cross-jumping cannot merge.
- `src/sound.c`, `RequestSoundBankLoad`: `goto foundPair;`
  A 16-byte local is declared and unused to hold the original's 40-byte frame, and the weapon-pair lookup jumps to its load handler with goto foundPair because no structured form can place that block between SOUND_LOAD_LINK_LOBBY and SOUND_LOAD_SLASH_MODE while keeping the original's unfilled dialogue-branch delay slot.
- `src/stage_prop_hit.c`, `CheckWeaponStagePropHit`: `goto done;`
  The naginata miss path exits with blocked = 1 and goto done so that its jump targets the trailing return label rather than the epilogue, preventing post-reload cross-jumping from merging it with the sledgehammer early return.

A statement or declaration that leaves no instruction of its own but decides which registers hold the routine's values or the order of its instructions. (7)

- `src/cloth.c`, `StepFighterClothModel`: `if (distStart >= radius) continue;`
  An 8-byte local is declared and unused to hold the original 120-byte frame, and if (distStart >= radius) continue; is repeated at the end of both arms of the square-root branch because hoisting one check after the if/else swaps the hoisted constants 3 and -2 between $s5 and $s6 across all three builds.
- `src/cloth.c`, `StepStageClothModel`: `if (distStart >= radius) continue;`
  An 8-byte local is declared and unused to hold the original 112-byte frame, and if (distStart >= radius) continue; is repeated at the end of both arms of the square-root branch because hoisting one check after the if/else swaps the hoisted constants -2 and 22 between $s4 and $s5 across all three builds.
- `src/main_menu_ui.c`, `UpdateAndDrawMainMenu`: `if (!analog && gMainMenuIndex == MAIN_MENU_ITEM_ANALOG) {`
  RECT window and DRAWENV env are declared and unused to hold the original's 152-byte frame, and the guard on analog and MAIN_MENU_ITEM_ANALOG compiles to nothing outside Japan where analog is always false.
- `src/pad.c`, `PollControllers`: `if (analogMode)`
  In the USA and Europe builds the original tests analogMode where both arms set input.type[port] to PAD_TYPE_DIGITAL, and the zero it gave analogMode is still loaded into a register that nothing reads; what told the arms apart is not known.
- `src/weather.c`, `UpdateAndDrawRain`: `gte_stszotz(&scratch->depth);` (2 places)
  gte_stszotz is the SDK GTE macro for reading screen Z depth (its expansion contains an inline nop clobber for the hardware delay), not a compiler steering barrier.
- `src/weather.c`, `UpdateAndDrawSnow`: `gte_stszotz(&scratch->depth);`
  The 384-byte unused array holds the original's 472-byte stack frame (88 bytes without it, shifting 30 stack offsets), and gte_stszotz is the SDK GTE macro for reading screen Z depth rather than a compiler barrier.

A test or loop the compiler removes whose presence still shapes the code around it. (1)

- `src/combat_state.c`, `InitCombatState`: `if (gBattleCameraLocked != 0 && stageChanged) gBattleCameraLocked = 0;`
  The guard on gBattleCameraLocked and stageChanged can never pass and emits no instructions of its own, yet removing it (including storing the fighter midpoints directly into gCameraState.target or five other reorderings) differs by 11 to 15 rows (44 B) on SCUS, SLPM and SCES because its branches end the first CSE pass extended block before the heading address is formed; what the original tested here is not known.

## Kept with the cause not established

Each construct below is in the source because the original's bytes need it: every plainer form tried compiles differently, and why the compiler needs this one is not established. It stays as written until its cause is found. (6)

- `src/camera.c`, `ApproachCameraAngles` (inlined): `static inline void ApproachCameraAngles(SVECTOR *targetAngles, int divisor)`
  Written in place, the record's base stays in a register; that the authors wrote helpers is not established.
- `src/camera.c`, `ApproachCameraTarget` (inlined): `static inline void ApproachCameraTarget(VECTOR *focus)`
  Written in place, the record's base stays in a register; that the authors wrote helpers is not established.
- `src/camera.c`, `UpdateBattleCamera`: `if (mode == BATTLE_CAMERA_LIVE) { minPitch = CAMERA_MIN_PITCH; requiredPitch = CAMERA_MIN_PITCH; } else { minPitch = CAMERA_MIN_PITCH; requiredPitch = CAMERA_MI`
  Both arms of the test on mode set minPitch and requiredPitch to 0x80 because the reload pass inserts a stack load of spilled mode for the branch before post-reload scheduling hoists it and post-reload cross-jumping collapses the identical arms without removing the now-dead load, while the routine's accesses to gCameraState are reproduced only by the three static inline helpers ApproachCameraTarget, UpdateCameraDistance and ApproachCameraAngles whose use by the authors is not established.
- `src/camera.c`, `UpdateCameraDistance` (inlined): `static inline void UpdateCameraDistance(int targetDist, int mode, int bladeLockState)`
  Written in place, the record's base stays in a register; that the authors wrote helpers is not established.
- `src/fighter.c`, `UpdateFighterFrame`: `fighter->jumpVel.x - fighter->position.vx + fighter->position.vx`; `fighter->jumpVel.z - fighter->position.vz + fighter->position.vz`
  After SolveBallisticJumpVelocity the original reloads and stores jumpVel.x and jumpVel.z unchanged while keeping two untouched 8-byte compiler spill slots after the spilled input and opponent parameters; the combine pass produces both the unchanged store-back and those two slots when an expression over a memory load cancels back to the original field, though which memory operand the authors wrote is not established from the bytes.
