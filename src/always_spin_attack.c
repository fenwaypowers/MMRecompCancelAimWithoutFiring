#include "modding.h"
#include "global.h"
#include "recomputils.h"
#include "recompconfig.h"

extern s32 sPlayerUseHeldItem;
extern s32 sPlayerHeldItemButtonIsHeldDown;

extern bool func_80831124(PlayState* play, Player* this);
extern bool func_80830B88(PlayState* play, Player* this);
extern bool func_80830F9C(PlayState* play);
extern s32 func_808306F8(Player* this, PlayState* play);
extern bool Player_IsZTargeting(Player* this);
extern void Player_SetUpperAction(PlayState* play, Player* this, s32 (*upperActionFunc)(Player*, PlayState*));
extern s32 Player_UpperAction_6(Player* this, PlayState* play);
extern s32 Player_UpperAction_9(Player* this, PlayState* play);

extern PlayerAnimationHeader gPlayerAnim_pn_tamahakidf;
extern PlayerAnimationHeader gPlayerAnim_link_bow_bow_shoot_next;
extern PlayerAnimationHeader gPlayerAnim_link_bow_bow_shoot_end;

RECOMP_PATCH s32 Player_UpperAction_8(Player* this, PlayState* play) {
    recomp_printf("Player_UpperAction_8 called\n");
    s32 animFinished = PlayerAnimation_Update(play, &this->skelAnimeUpper);

    if (Player_IsHoldingHookshot(this) && !func_80831124(play, this)) {
        return true;
    }

    if (!func_80830B88(play, this) &&
        ((((this->unk_B28 < 0) && sPlayerHeldItemButtonIsHeldDown) ||
          ((animFinished || (this->transformation != PLAYER_FORM_DEKU)) && sPlayerUseHeldItem)) ||
         func_80830F9C(play))) {

        this->unk_B28 = ABS_ALT(this->unk_B28);
        if (func_808306F8(this, play)) {
            if (Player_IsHoldingHookshot(this)) {
                this->unk_ACE = 1;
            } else {
                PlayerAnimation_PlayOnce(play, &this->skelAnimeUpper,
                                         (this->transformation == PLAYER_FORM_DEKU)
                                             ? &gPlayerAnim_pn_tamahakidf
                                             : &gPlayerAnim_link_bow_bow_shoot_next);
            }
        }
    } else {
        if (this->unk_ACC != 0) {
            this->unk_ACC--;
        }

        if ((Player_IsZTargeting(this)) || (this->unk_AA5 != PLAYER_UNKAA5_0) ||
            (this->stateFlags1 & PLAYER_STATE1_100000)) {
            if (this->unk_ACC == 0) {
                this->unk_ACC++;
            }
            return true;
        }

        if (Player_IsHoldingHookshot(this)) {
            Player_SetUpperAction(play, this, Player_UpperAction_6);
        } else {
            Player_SetUpperAction(play, this, Player_UpperAction_9);
            PlayerAnimation_PlayOnce(play, &this->skelAnimeUpper,
                                     (this->transformation == PLAYER_FORM_DEKU) ? &gPlayerAnim_pn_tamahakidf
                                                                                : &gPlayerAnim_link_bow_bow_shoot_end);
        }
        this->unk_ACC = 0;
    }

    return true;
}

// Entry hooks log calls while leaving the original functions' behavior intact.
RECOMP_HOOK("func_808306F8") void hook_func_808306F8(Player* this, PlayState* play) {
    recomp_printf("func_808306F8 called\n");
}

RECOMP_HOOK("func_80831124") void hook_func_80831124(PlayState* play, Player* this) {
    recomp_printf("func_80831124 called\n");
}

RECOMP_HOOK("func_80831194") void hook_func_80831194(PlayState* play, Player* this) {
    recomp_printf("func_80831194 called\n");
}

RECOMP_HOOK("Player_ProcessItemButtons") void hook_Player_ProcessItemButtons(Player* this, PlayState* play) {
    recomp_printf("Player_ProcessItemButtons called\n");
}

RECOMP_HOOK("Player_UpdateItems") void hook_Player_UpdateItems(Player* this, PlayState* play) {
    recomp_printf("Player_UpdateItems called\n");
}

RECOMP_HOOK("Player_InitBowOrDekuNutIA") void hook_Player_InitBowOrDekuNutIA(PlayState* play, Player* this) {
    recomp_printf("Player_InitBowOrDekuNutIA called\n");
}

RECOMP_HOOK("Player_InitHookshotIA") void hook_Player_InitHookshotIA(PlayState* play, Player* this) {
    recomp_printf("Player_InitHookshotIA called\n");
}

RECOMP_HOOK("func_8083868C") void hook_func_8083868C(PlayState* play, Player* this) {
    recomp_printf("func_8083868C called\n");
}

RECOMP_HOOK("Player_UpperAction_6") void hook_Player_UpperAction_6(Player* this, PlayState* play) {
    recomp_printf("Player_UpperAction_6 called\n");
}

RECOMP_HOOK("Player_UpperAction_7") void hook_Player_UpperAction_7(Player* this, PlayState* play) {
    recomp_printf("Player_UpperAction_7 called\n");
}
