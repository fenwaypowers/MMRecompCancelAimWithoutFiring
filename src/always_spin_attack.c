#include "modding.h"
#include "global.h"
#include "recomputils.h"

// Requests starting or using the held item this frame.
extern s32 sPlayerUseHeldItem;
// Per-frame held-item button flag.
extern s32 sPlayerHeldItemButtonIsHeldDown;
// Input currently used by the player update.
extern Input* sPlayerControlInput;
// Button masks indexed by EquipSlot: B, C-left, C-down, C-right.
extern u16 sPlayerItemButtons[];

// Convert an inventory item ID to the player's item-action ID.
extern PlayerItemAction Player_ItemToItemAction(Player* this, ItemId item);
// Includes both actor lock-on and parallel targeting.
extern bool Player_IsZTargeting(Player* this);
// Switch upper-body actions and reset action progress and blending.
extern void Player_SetUpperAction(PlayState* play, Player* this, PlayerUpperActionFunc upperActionFunc);
// Item held, not readied.
extern s32 Player_UpperAction_6(Player* this, PlayState* play);
// Readying/charging a shot; releases it on button-up.
extern s32 Player_UpperAction_7(Player* this, PlayState* play);
// Equipped/post-shot state; can start another draw.
extern s32 Player_UpperAction_8(Player* this, PlayState* play);
// Finishes the shot-ending animation, then enters 6.
extern s32 Player_UpperAction_9(Player* this, PlayState* play); 
// Choose the idle animation appropriate to the player's current form/equipment.
extern PlayerAnimationHeader* Player_GetIdleAnim(Player* this);
// Deku upper-body animation used when ending aim.
extern PlayerAnimationHeader gPlayerAnim_pn_tamahakidf;
// Bow draw-ending animation.
extern PlayerAnimationHeader gPlayerAnim_link_bow_bow_shoot_end;

// Caller has checked first-person aiming and upper action 7 or 8.
static void Player_CancelFirstPersonShot(Player* this, PlayState* play) {
    Actor* projectile;
    bool isHookshot = Player_IsHoldingHookshot(this);
    bool isBow = (this->heldItemAction >= PLAYER_IA_BOW) && (this->heldItemAction <= PLAYER_IA_BOW_LIGHT);
    bool isBubble = (this->transformation == PLAYER_FORM_DEKU) && (this->heldItemAction == PLAYER_IA_DEKU_NUT);

    if (!CHECK_BTN_ALL(sPlayerControlInput->press.button, BTN_A) || (!isBow && !isHookshot && !isBubble)) {
        return;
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

        if (isBubble) {
            // Since the bubble is killed, magic never gets reset, so it needs to be reset manually
            Magic_Reset(play);
        }
    }

    // Return to a state not ready to fire
    this->unk_B28 = -ABS_ALT(this->unk_B28); // Mark the item unready by turning unk_B28 negative
    this->unk_ACC = 0; // Reset the upper-action timer
    this->stateFlags3 &= ~PLAYER_STATE3_40; // Clear the marker set when readying a shot
    sPlayerUseHeldItem = false;
    if (isHookshot) {
        Player_SetUpperAction(play, this, Player_UpperAction_6);
        PlayerAnimation_PlayLoop(play, &this->skelAnimeUpper, Player_GetIdleAnim(this));
    } else {
        Player_SetUpperAction(play, this, Player_UpperAction_9);
        PlayerAnimation_PlayOnce(play, &this->skelAnimeUpper,
                                 isBubble ? &gPlayerAnim_pn_tamahakidf : &gPlayerAnim_link_bow_bow_shoot_end);
    }
}

// Caller has checked first-person aiming and upper action 7.
static void Player_RestoreHeldShotButton(Player* this, PlayState* play) {
    if (sPlayerHeldItemButtonIsHeldDown) {
        return;
    }

    // A new item press can skip the game's held-button check. Match every
    // physically held button against the equipped item instead of assuming release.
    for (EquipSlot slot = EQUIP_SLOT_B; slot <= EQUIP_SLOT_C_RIGHT; slot++) {
        if (CHECK_BTN_ALL(sPlayerControlInput->cur.button, sPlayerItemButtons[slot])) {
            ItemId item = Player_GetItemOnButton(play, this, slot);

            if ((item < ITEM_FD) && (Player_ItemToItemAction(this, item) == this->heldItemAction)) {
                sPlayerHeldItemButtonIsHeldDown = true;
                return;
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
    if ((sPlayerControlInput == NULL) || (this->unk_AA5 != PLAYER_UNKAA5_3) || Player_IsZTargeting(this) ||
        ((this->upperActionFunc != Player_UpperAction_7) && (this->upperActionFunc != Player_UpperAction_8))) {
        return;
    }

    if (this->upperActionFunc == Player_UpperAction_7) {
        Player_RestoreHeldShotButton(this, play);
    }
    Player_CancelFirstPersonShot(this, play);
}
