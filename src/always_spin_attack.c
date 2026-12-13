#include "modding.h"
#include "global.h"
#include "recomputils.h"

extern s32 sPlayerUseHeldItem;
extern s32 sPlayerHeldItemButtonIsHeldDown;
extern Input* sPlayerControlInput;
extern u16 sPlayerItemButtons[4];
extern PlayerItemAction Player_ItemToItemAction(Player* this, ItemId item);
extern bool Player_IsZTargeting(Player* this);
extern void Player_SetUpperAction(PlayState* play, Player* this, PlayerUpperActionFunc upperActionFunc);
extern s32 Player_UpperAction_6(Player* this, PlayState* play);
extern s32 Player_UpperAction_7(Player* this, PlayState* play);
extern s32 Player_UpperAction_8(Player* this, PlayState* play);
extern s32 Player_UpperAction_9(Player* this, PlayState* play);
extern PlayerAnimationHeader* Player_GetIdleAnim(Player* this);
extern PlayerAnimationHeader gPlayerAnim_pn_tamahakidf;
extern PlayerAnimationHeader gPlayerAnim_link_bow_bow_shoot_end;

static bool Player_CancelFirstPersonShot(Player* this, PlayState* play) {
    Actor* projectile;
    bool isHookshot = Player_IsHoldingHookshot(this);
    bool isBow = (this->heldItemAction >= PLAYER_IA_BOW) && (this->heldItemAction <= PLAYER_IA_BOW_LIGHT);
    bool isBubble = (this->transformation == PLAYER_FORM_DEKU) && (this->heldItemAction == PLAYER_IA_DEKU_NUT);

    if ((sPlayerControlInput == NULL) || !CHECK_BTN_ALL(sPlayerControlInput->press.button, BTN_A) ||
        (this->unk_AA5 != PLAYER_UNKAA5_3) || Player_IsZTargeting(this) ||
        (!isBow && !isHookshot && !isBubble) ||
        ((this->upperActionFunc != Player_UpperAction_7) && (this->upperActionFunc != Player_UpperAction_8))) {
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

static void Player_RestoreHeldShotButton(Player* this, PlayState* play) {
    // Processing a new item press (such as toggling a non-transformation mask) skips the
    // game's held-button check. Recover it from the buttons still physically
    // down such that toggling the mask does not release the shot.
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
}

// Save entry arguments: a return hook must not depend on argument registers
// retaining their values. The original Player_UpdateItems does not recurse.
static Player* sUpdatingItemsPlayer;
static PlayState* sUpdatingItemsPlay;
static bool sUpdatingItemsStartedBubbleAim;
static EquipSlot sUpdatingItemsHeldItemButton;

RECOMP_HOOK("Player_UpdateItems") void hook_Player_UpdateItems(Player* this, PlayState* play) {
    sUpdatingItemsPlayer = this;
    sUpdatingItemsPlay = play;
    sUpdatingItemsHeldItemButton = this->heldItemButton;
    sUpdatingItemsStartedBubbleAim = (this->unk_AA5 == PLAYER_UNKAA5_3) &&
                                   (this->transformation == PLAYER_FORM_DEKU) &&
                                   (this->heldItemAction == PLAYER_IA_DEKU_NUT) &&
                                   (this->itemAction == this->heldItemAction) && !Player_IsZTargeting(this);
}

RECOMP_HOOK_RETURN("Player_UpdateItems") void hook_return_Player_UpdateItems(void) {
    Player* this = sUpdatingItemsPlayer;
    PlayState* play = sUpdatingItemsPlay;
    bool startedBubbleAim = sUpdatingItemsStartedBubbleAim;
    EquipSlot heldItemButton = sUpdatingItemsHeldItemButton;

    sUpdatingItemsPlayer = NULL;
    sUpdatingItemsPlay = NULL;
    sUpdatingItemsStartedBubbleAim = false;
    if ((this == NULL) || (play == NULL)) {
        return;
    }

    // A regular mask cannot be worn in Deku form, but Player_UseItem requests
    // a form change anyway. Ignore that request while aiming a bubble: restore
    // the aim and item state before either the firing or camera-exit checks run.
    if (startedBubbleAim && (this->unk_AA5 == PLAYER_UNKAA5_5) &&
        (this->itemAction >= PLAYER_IA_MASK_MIN) && (this->itemAction < PLAYER_IA_MASK_GIANT)) {
        this->unk_AA5 = PLAYER_UNKAA5_3;
        this->itemAction = this->heldItemAction;
        this->heldItemButton = heldItemButton;
    }

    // The caller invokes this->upperActionFunc only after Player_UpdateItems
    // returns. Change the state here, before either upper action can fire or draw.
    if (this->upperActionFunc == Player_UpperAction_7) {
        Player_RestoreHeldShotButton(this, play);
    }
    Player_CancelFirstPersonShot(this, play);
}
