#include "modding.h"
#include "global.h"
#include "recomputils.h"
#include "recompconfig.h"

extern s32 sPlayerUseHeldItem;
extern s32 sPlayerHeldItemButtonIsHeldDown;
extern Input* sPlayerControlInput;
extern u16 sPlayerItemButtons[4];
extern PlayerItemAction Player_ItemToItemAction(Player* this, ItemId item);

extern bool func_80831124(PlayState* play, Player* this);
extern bool func_80830B88(PlayState* play, Player* this);
extern bool func_80830F9C(PlayState* play);
extern s32 func_808306F8(Player* this, PlayState* play);
extern bool Player_IsZTargeting(Player* this);
extern void Player_SetUpperAction(PlayState* play, Player* this, s32 (*upperActionFunc)(Player*, PlayState*));
extern s32 Player_UpperAction_6(Player* this, PlayState* play);
extern s32 Player_UpperAction_9(Player* this, PlayState* play);
extern PlayerAnimationHeader* Player_GetIdleAnim(Player* this);
extern s32 Player_CheckForIdleAnim(Player* this);
extern bool func_80831010(Player* this, PlayState* play);
extern bool func_80830FD4(PlayState* play);
extern bool func_80831194(PlayState* play, Player* this);
extern void Player_StopHorizontalMovement(Player* this);

extern PlayerAnimationHeader gPlayerAnim_pn_tamahakidf;
extern PlayerAnimationHeader gPlayerAnim_link_bow_bow_shoot_next;
extern PlayerAnimationHeader gPlayerAnim_link_bow_bow_shoot_end;
extern PlayerAnimationHeader gPlayerAnim_link_bow_side_walk;
extern PlayerAnimationHeader gPlayerAnim_link_hook_walk2ready;
extern PlayerAnimationHeader gPlayerAnim_link_bow_walk2ready;
extern PlayerAnimationHeader gPlayerAnim_link_hook_wait;
extern PlayerAnimationHeader gPlayerAnim_link_bow_bow_wait;
extern PlayerAnimationHeader gPlayerAnim_pn_tamahaki;

PlayerAnimationHeader* D_8085D5E4[] = {
    &gPlayerAnim_link_hook_walk2ready,
    &gPlayerAnim_link_bow_walk2ready,
    &gPlayerAnim_pn_tamahakidf,
};

PlayerAnimationHeader* D_8085D5F0[] = {
    &gPlayerAnim_link_hook_wait,
    &gPlayerAnim_link_bow_bow_wait,
    &gPlayerAnim_pn_tamahakidf,
};

u16 D_8085D5FC[] = {
    NA_SE_IT_BOW_FLICK,
    NA_SE_PL_DEKUNUTS_MISS_FIRE,
    NA_SE_NONE,
    NA_SE_NONE,
};

#define IDLE_ANIM_NONE 0

static bool Player_CancelFirstPersonShot(Player* this, PlayState* play) {
    Actor* projectile;
    bool isHookshot = Player_IsHoldingHookshot(this);
    bool isBow = (this->heldItemAction >= PLAYER_IA_BOW) && (this->heldItemAction <= PLAYER_IA_BOW_LIGHT);
    bool isBubble = (this->transformation == PLAYER_FORM_DEKU) && (this->heldItemAction == PLAYER_IA_DEKU_NUT);

    if ((sPlayerControlInput == NULL) || !CHECK_BTN_ALL(sPlayerControlInput->press.button, BTN_A) ||
        (this->unk_AA5 != PLAYER_UNKAA5_3) || Player_IsZTargeting(this) ||
        (!isBow && !isHookshot && !isBubble) || (this->upperActionFunc == Player_UpperAction_6) ||
        (this->upperActionFunc == Player_UpperAction_9)) {
        return false;
    }

    // Detaching a live projectile fires it. Kill arrows/bubbles before clearing
    // their links; keep the hookshot attached so it can be readied again later.
    projectile = this->heldActor;
    if (!isHookshot && (projectile != NULL) && (projectile->id == ACTOR_EN_ARROW) &&
        (projectile->parent == &this->actor)) {
        Actor_Kill(projectile);
        if (this->actor.child == projectile) {
            this->actor.child = NULL;
        }
        if (this->interactRangeActor == projectile) {
            this->interactRangeActor = NULL;
        }
        this->heldActor = NULL;
        projectile->parent = NULL;
        // Bubble magic cleanup normally runs in its update function, which
        // Actor_Kill prevents. Its destructor only resets magic for magic arrows.
        if (isBubble) {
            Magic_Reset(play);
        }
    }

    // Return to an unready state. Holding the old button must not ready another
    // shot; the next draw will require a fresh item-button press.
    this->unk_B28 = -ABS_ALT(this->unk_B28);
    this->unk_ACC = 0;
    this->stateFlags3 &= ~PLAYER_STATE3_40;
    sPlayerUseHeldItem = false;
    if (isHookshot) {
        Player_SetUpperAction(play, this, Player_UpperAction_6);
        PlayerAnimation_PlayLoop(play, &this->skelAnimeUpper, Player_GetIdleAnim(this));
    } else {
        Player_SetUpperAction(play, this, Player_UpperAction_9);
        PlayerAnimation_PlayOnce(play, &this->skelAnimeUpper,
                                 isBubble ? &gPlayerAnim_pn_tamahakidf : &gPlayerAnim_link_bow_bow_shoot_end);
    }

    recomp_printf("Canceled first-person shot: itemAction=%d, itemButtonHeld=%d\n",
                  this->heldItemAction, sPlayerHeldItemButtonIsHeldDown);
    return true;
}

RECOMP_PATCH s32 Player_UpperAction_8(Player* this, PlayState* play) {
    // recomp_printf("Player equipped item\n");
    if (Player_CancelFirstPersonShot(this, play)) {
        return true;
    }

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

// Diagnostic entry hooks for the first-person and third-person A-button paths.
// Player_Action_43 handles first-person aiming. In PLAYER_UNKAA5_3, a new
// A or R press is one of the conditions that calls func_80839ED0 to exit.
RECOMP_HOOK("Player_Action_43") void hook_Player_Action_43(Player* this, PlayState* play) {
    if ((sPlayerControlInput != NULL) && CHECK_BTN_ALL(sPlayerControlInput->press.button, BTN_A)) {
        recomp_printf("Player_Action_43: A pressed, aimingMode=%d, itemAction=%d, itemButtonHeld=%d, heldActor=%p\n",
                      this->unk_AA5, this->heldItemAction, sPlayerHeldItemButtonIsHeldDown, this->heldActor);
    }
}

// Shared first-person exit routine; this also runs for exit reasons other than A.
// Log before it clears the aiming mode and changes the player's action.
RECOMP_HOOK("func_80839ED0") void hook_func_80839ED0(Player* this, PlayState* play) {
    recomp_printf("func_80839ED0: exit requested, APressed=%d, aimingMode=%d, itemAction=%d, "
                  "itemButtonHeld=%d, heldActor=%p\n",
                  (sPlayerControlInput != NULL) && CHECK_BTN_ALL(sPlayerControlInput->press.button, BTN_A),
                  this->unk_AA5, this->heldItemAction, sPlayerHeldItemButtonIsHeldDown, this->heldActor);
    Player_CancelFirstPersonShot(this, play);
}

// Third-person A-button handler for rolling, backflips, and sidehops. Compare
// this trace with Player_Action_43 when testing A while Z-targeting.
RECOMP_HOOK("Player_ActionHandler_10") void hook_Player_ActionHandler_10(Player* this, PlayState* play) {
    if ((sPlayerControlInput != NULL) && CHECK_BTN_ALL(sPlayerControlInput->press.button, BTN_A)) {
        recomp_printf("Player_ActionHandler_10: A pressed, aimingMode=%d, itemAction=%d, itemButtonHeld=%d\n",
                      this->unk_AA5, this->heldItemAction, sPlayerHeldItemButtonIsHeldDown);
    }
}

RECOMP_HOOK("func_808306F8") void hook_func_808306F8(Player* this, PlayState* play) {
    // recomp_printf("func_808306F8 called\n");
}

RECOMP_HOOK("func_80831124") void hook_func_80831124(PlayState* play, Player* this) {
    // recomp_printf("func_80831124 called\n");
}

RECOMP_HOOK("func_80831194") void hook_func_80831194(PlayState* play, Player* this) {
    // recomp_printf("func_80831194 called\n");
}

RECOMP_HOOK("Player_ProcessItemButtons") void hook_Player_ProcessItemButtons(Player* this, PlayState* play) {
    // recomp_printf("Player_ProcessItemButtons called\n");
}

RECOMP_HOOK("Player_UpdateItems") void hook_Player_UpdateItems(Player* this, PlayState* play) {
    // recomp_printf("Player_UpdateItems called\n");
}

RECOMP_HOOK("Player_InitBowOrDekuNutIA") void hook_Player_InitBowOrDekuNutIA(PlayState* play, Player* this) {
    // recomp_printf("Player_InitBowOrDekuNutIA called\n");
}

RECOMP_HOOK("Player_InitHookshotIA") void hook_Player_InitHookshotIA(PlayState* play, Player* this) {
    // recomp_printf("Player_InitHookshotIA called\n");
}

RECOMP_HOOK("func_8083868C") void hook_func_8083868C(PlayState* play, Player* this) {
    // recomp_printf("func_8083868C called\n");
}

RECOMP_HOOK("Player_UpperAction_6") void hook_Player_UpperAction_6(Player* this, PlayState* play) {
    // recomp_printf("Player holding item\n");
}

RECOMP_PATCH s32 Player_UpperAction_7(Player* this, PlayState* play) {
    // recomp_printf("Player holding fireable item button down");
    s32 index;
    s32 temp;

    // Processing a new item press (such as toggling a wearable mask) skips the
    // game's held-button check. Recover it from the buttons still physically
    // down so that toggling the mask does not count as releasing the shot.
    if (!sPlayerHeldItemButtonIsHeldDown && (sPlayerControlInput != NULL) &&
        (this->unk_AA5 == PLAYER_UNKAA5_3) && !Player_IsZTargeting(this)) {
        EquipSlot slot;

        for (slot = EQUIP_SLOT_B; slot <= EQUIP_SLOT_C_RIGHT; slot++) {
            if (CHECK_BTN_ALL(sPlayerControlInput->cur.button, sPlayerItemButtons[slot])) {
                ItemId item = Player_GetItemOnButton(play, this, slot);

                if ((item < ITEM_FD) && (Player_ItemToItemAction(this, item) == this->heldItemAction)) {
                    sPlayerHeldItemButtonIsHeldDown = true;
                    recomp_printf("First-person shot: item button still held while using another item\n");
                    break;
                }
            }
        }
    }

    // Player_Action_43 updates the upper body before checking A to exit. Cancel
    // here so releasing the item on the same frame as A cannot fire first.
    if (Player_CancelFirstPersonShot(this, play)) {
        return true;
    }

    if (Player_IsHoldingHookshot(this)) {
        index = 0;
    } else {
        temp = (this->transformation != PLAYER_FORM_DEKU) ? 1 : 2;
        index = temp;
    }

    if (this->transformation != PLAYER_FORM_DEKU) {
        Math_ScaledStepToS(&this->upperLimbRot.z, 0x4B0, 0x190);
        this->unk_AA6_rotFlags |= UNKAA6_ROT_UPPER_Z;
    }

    if ((this->unk_ACE == 0) && (Player_CheckForIdleAnim(this) == IDLE_ANIM_NONE) &&
        (this->skelAnime.animation == &gPlayerAnim_link_bow_side_walk)) {
        PlayerAnimation_PlayOnce(play, &this->skelAnimeUpper, D_8085D5E4[index]);
        this->unk_ACE = -1;
    } else if (PlayerAnimation_Update(play, &this->skelAnimeUpper)) {
        PlayerAnimation_PlayLoop(play, &this->skelAnimeUpper, D_8085D5F0[index]);
        this->unk_ACE = 1;
    } else if (this->unk_ACE == 1) {
        this->unk_ACE = 2;
    }

    if (this->unk_ACC >= 0xB) {
        this->unk_ACC--;
    }

    func_80831010(this, play);
    if ((this->unk_ACE > 0) && ((this->unk_B28 < 0) || (!sPlayerHeldItemButtonIsHeldDown && !func_80830FD4(play)))) {
        Player_SetUpperAction(play, this, Player_UpperAction_8);
        if (this->unk_B28 >= 0) {
            if (index != 0) {
                if (!func_80831194(play, this)) {
                    Player_PlaySfx(this, D_8085D5FC[this->unk_B28 - 1]);
                }

                if (this->transformation == PLAYER_FORM_DEKU) {
                    PlayerAnimation_PlayOnceSetSpeed(play, &this->skelAnimeUpper, &gPlayerAnim_pn_tamahaki,
                                                     PLAYER_ANIM_ADJUSTED_SPEED);
                }
            } else if (this->actor.bgCheckFlags & BGCHECKFLAG_GROUND) {
                func_80831194(play, this);
            }
        }
        this->unk_ACC = 0xA;
        Player_StopHorizontalMovement(this);
    } else {
        this->stateFlags3 |= PLAYER_STATE3_40;
    }

    return 1;
}
